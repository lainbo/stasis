#include "ui/ColorPicker.h"

#include "platform/Windowing.h"
#include "ui/Colors.h"
#include "ui/Panel.h"

#include <QColorTransform>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace stasis::ui {

namespace {

constexpr qreal kMarkerRadius = 6;
constexpr QSize kFieldSize(200, 120);
constexpr int kHueBarHeight = 12;
constexpr int kPopupGap = 6;

int withMarkerMargin(int length)
{
    return length + int(kMarkerRadius) * 2;
}

} // namespace

// 选色面板里的渐变区域：显示渐变和当前位置的标记，按下或拖动鼠标时报告位置，横纵坐标都在 0 到 1 之间。
// 四周留出标记的半径，标记移到边上也能完整显示。
class ColorPicker::GradientArea : public QWidget {
public:
    using Draw = std::function<void(QPainter &painter, const QRectF &rect)>;

    GradientArea(const QColorTransform &toDisplay, Draw draw, QWidget *parent)
        : QWidget(parent)
        , m_toDisplay(toDisplay)
        , m_draw(std::move(draw))
    {
    }

    std::function<void(const QPointF &position)> moved;

    void setMarker(const QPointF &position, const QColor &color)
    {
        m_marker = position;
        m_markerColor = color;
        update();
    }

    // 渐变的内容变了，下次绘制时重新生成。
    void redraw()
    {
        m_image = {};
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const QRectF area = gradientRect();
        if (m_image.isNull()) {
            const qreal dpr = devicePixelRatioF();
            m_image = QImage((area.size() * dpr).toSize(), QImage::Format_RGB32);
            m_image.setDevicePixelRatio(dpr);
            QPainter painter(&m_image);
            m_draw(painter, QRectF(QPointF(), area.size()));
            painter.end();
            // 渐变按 sRGB 画出，再换算到显示器的色彩空间，和标注的颜色一致。
            m_image.applyColorTransform(m_toDisplay);
        }

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(area, 4, 4);
        painter.setClipPath(clip);
        painter.drawImage(area.topLeft(), m_image);
        painter.setClipping(false);

        const QPointF center(area.x() + m_marker.x() * area.width(), area.y() + m_marker.y() * area.height());
        painter.setPen(QPen(Qt::white, 2));
        painter.setBrush(m_toDisplay.map(m_markerColor));
        painter.drawEllipse(center, kMarkerRadius - 1, kMarkerRadius - 1);
        painter.setPen(QPen(QColor(0, 0, 0, 80), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, kMarkerRadius, kMarkerRadius);
    }

    void mousePressEvent(QMouseEvent *event) override { report(event->position()); }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons() & Qt::LeftButton)
            report(event->position());
    }

private:
    QRectF gradientRect() const
    {
        return QRectF(rect()).adjusted(kMarkerRadius, kMarkerRadius, -kMarkerRadius, -kMarkerRadius);
    }

    void report(const QPointF &pos)
    {
        const QRectF area = gradientRect();
        moved(QPointF(std::clamp((pos.x() - area.x()) / area.width(), 0.0, 1.0),
                      std::clamp((pos.y() - area.y()) / area.height(), 0.0, 1.0)));
    }

    QColorTransform m_toDisplay;
    Draw m_draw;
    QImage m_image;
    QPointF m_marker;
    QColor m_markerColor;
};

ColorPicker::ColorPicker(const QColorTransform &toDisplay, QWidget *parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint)
{
    // 半透明的顶层窗口不画样式表背景，面板的外观放在里面的子控件上，窗口本身只留出圆角外的透明区域。
    setAttribute(Qt::WA_TranslucentBackground);
    auto *panel = new QWidget(this);
    applyPanelStyle(panel);
    auto *windowLayout = new QVBoxLayout(this);
    windowLayout->setContentsMargins(0, 0, 0, 0);
    windowLayout->addWidget(panel);

    // 横向是饱和度，纵向是明度。
    m_field = new GradientArea(
        toDisplay,
        [this](QPainter &painter, const QRectF &rect) {
            painter.fillRect(rect, QColor::fromHsvF(m_hue, 1, 1));
            QLinearGradient white(rect.topLeft(), rect.topRight());
            white.setColorAt(0, Qt::white);
            white.setColorAt(1, QColor(255, 255, 255, 0));
            painter.fillRect(rect, white);
            QLinearGradient black(rect.topLeft(), rect.bottomLeft());
            black.setColorAt(0, QColor(0, 0, 0, 0));
            black.setColorAt(1, Qt::black);
            painter.fillRect(rect, black);
        },
        panel);
    m_field->setFixedSize(withMarkerMargin(kFieldSize.width()), withMarkerMargin(kFieldSize.height()));
    m_field->moved = [this](const QPointF &position) {
        setHsv(m_hue, float(position.x()), float(1 - position.y()));
        emit colorPicked(color());
    };

    m_hueBar = new GradientArea(
        toDisplay,
        [](QPainter &painter, const QRectF &rect) {
            QLinearGradient hues(rect.topLeft(), rect.topRight());
            hues.setStops(hueGradientStops());
            painter.fillRect(rect, hues);
        },
        panel);
    m_hueBar->setFixedSize(withMarkerMargin(kFieldSize.width()), withMarkerMargin(kHueBarHeight));
    m_hueBar->moved = [this](const QPointF &position) {
        setHsv(float(position.x()), m_saturation, m_value);
        emit colorPicked(color());
    };

    m_input = new QLineEdit(panel);
    m_input->setPlaceholderText(tr("HEX 或 RGB，回车确认"));
    m_input->setToolTip(tr("输入 #d84a2e 或 216, 74, 46 这样的颜色值，按回车确认"));
    connect(m_input, &QLineEdit::returnPressed, this, &ColorPicker::applyInput);
    connect(m_input, &QLineEdit::textEdited, this, [this] { setInputValid(true); });

    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(2);
    layout->addWidget(m_field);
    layout->addWidget(m_hueBar);
    auto *inputRow = new QHBoxLayout;
    inputRow->setContentsMargins(int(kMarkerRadius), 4, int(kMarkerRadius), int(kMarkerRadius));
    inputRow->addWidget(m_input);
    layout->addLayout(inputRow);
}

void ColorPicker::popup(const QColor &color, const QRect &anchor)
{
    setColor(color);
    adjustSize();

    const QRect area = parentWidget()->screen()->geometry();
    const int x = std::clamp(anchor.x() + (anchor.width() - width()) / 2, area.x(),
                             area.x() + area.width() - width());
    int y = anchor.y() + anchor.height() + kPopupGap;
    if (y + height() > area.y() + area.height())
        y = anchor.y() - kPopupGap - height();
    move(x, y);
    platform::preparePopupWindow(this);
    show();
    m_input->setFocus();
    m_input->selectAll();
}

QColor ColorPicker::color() const
{
    // 统一成 8 位 RGB，和输入的、保存的颜色可以直接比较。
    return QColor::fromRgb(QColor::fromHsvF(m_hue, m_saturation, m_value).rgb());
}

void ColorPicker::setColor(const QColor &color)
{
    float hue = 0;
    float saturation = 0;
    float value = 0;
    color.getHsvF(&hue, &saturation, &value);
    // 黑、白、灰没有色相（为 -1），色相条保持原来的位置。
    setHsv(hue < 0 ? m_hue : hue, saturation, value);
    m_input->setText(color.name());
}

void ColorPicker::setHsv(float hue, float saturation, float value)
{
    if (hue != m_hue) {
        m_hue = hue;
        m_field->redraw();
    }
    m_saturation = saturation;
    m_value = value;

    const QColor current = color();
    m_field->setMarker(QPointF(saturation, 1 - value), current);
    m_hueBar->setMarker(QPointF(hue, 0.5), QColor::fromHsvF(hue, 1, 1));
    m_input->setText(current.name());
    setInputValid(true);
}

void ColorPicker::applyInput()
{
    const auto parsed = parseColor(m_input->text());
    if (!parsed) {
        setInputValid(false);
        return;
    }
    setColor(*parsed);
    emit colorPicked(*parsed);
    hide();
}

void ColorPicker::setInputValid(bool valid)
{
    if (m_input->property("invalid").toBool() != valid)
        return;
    m_input->setProperty("invalid", !valid);
    // 样式表里的属性选择器要重新应用样式才生效。
    m_input->style()->unpolish(m_input);
    m_input->style()->polish(m_input);
}

} // namespace stasis::ui
