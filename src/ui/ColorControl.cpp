#include "ui/ColorControl.h"

#include "ui/ColorPicker.h"
#include "ui/Colors.h"

#include <QAbstractButton>
#include <QConicalGradient>
#include <QHBoxLayout>
#include <QPainter>

namespace stasis::ui {

namespace {

constexpr int kSwatchSize = 24;
constexpr qreal kDotRadius = 8;

} // namespace

// 圆形色块按钮。自选颜色的按钮外圈画成色环，中间显示自选的颜色。
class ColorControl::Swatch : public QAbstractButton {
public:
    Swatch(const QColorTransform &toDisplay, const QColor &color, bool custom, QWidget *parent)
        : QAbstractButton(parent)
        , m_toDisplay(toDisplay)
        , m_color(color)
        , m_custom(custom)
    {
        setFixedSize(kSwatchSize, kSwatchSize);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
    }

    QColor color() const { return m_color; }
    void setColor(const QColor &color)
    {
        m_color = color;
        update();
    }

    void setSelected(bool selected)
    {
        m_selected = selected;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QPointF center = QRectF(rect()).center();

        if (underMouse()) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0, 0, 0, 20));
            painter.drawRoundedRect(rect(), 6, 6);
        }
        if (m_selected) {
            painter.setPen(QPen(QColor(0, 0, 0, 150), 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(center, kDotRadius + 2.5, kDotRadius + 2.5);
        }

        if (!m_custom) {
            painter.setPen(QPen(QColor(0, 0, 0, 40), 1));
            painter.setBrush(m_toDisplay.map(m_color));
            painter.drawEllipse(center, kDotRadius, kDotRadius);
            return;
        }
        QConicalGradient ring(center, 90);
        ring.setStops(hueGradientStops());
        painter.setPen(Qt::NoPen);
        painter.setBrush(ring);
        painter.drawEllipse(center, kDotRadius, kDotRadius);
        painter.setBrush(Qt::white);
        painter.drawEllipse(center, kDotRadius - 2.5, kDotRadius - 2.5);
        if (m_color.isValid()) {
            painter.setBrush(m_toDisplay.map(m_color));
            painter.drawEllipse(center, kDotRadius - 4, kDotRadius - 4);
        }
    }

private:
    QColorTransform m_toDisplay;
    QColor m_color;
    bool m_custom = false;
    bool m_selected = false;
};

ColorControl::ColorControl(const QColorTransform &toDisplay, QWidget *parent)
    : QWidget(parent)
    , m_toDisplay(toDisplay)
    , m_layout(new QHBoxLayout(this))
    , m_picker(new ColorPicker(toDisplay, this))
{
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(2);

    m_custom = new Swatch(toDisplay, QColor(), true, this);
    m_custom->setToolTip(tr("自定义颜色"));
    connect(m_custom, &QAbstractButton::clicked, this,
            [this] { m_picker->popup(m_color, QRect(m_custom->mapToGlobal(QPoint(0, 0)), m_custom->size())); });
    m_layout->addWidget(m_custom);

    connect(m_picker, &ColorPicker::colorPicked, this, &ColorControl::choose);
}

void ColorControl::setPresets(const QList<QColor> &colors)
{
    qDeleteAll(m_presets);
    m_presets.clear();
    for (const QColor &color : colors) {
        auto *swatch = new Swatch(m_toDisplay, color, false, this);
        swatch->setToolTip(color.name());
        connect(swatch, &QAbstractButton::clicked, this, [this, color] { choose(color); });
        m_layout->insertWidget(int(m_presets.size()), swatch);
        // 控件正显示时，新加的色块默认要等到事件循环才显示，外面的菜单算尺寸时会漏掉它们。
        swatch->show();
        m_presets.append(swatch);
    }
    // 立即更新布局，外面的菜单接着算尺寸时才是新的宽度。
    m_layout->activate();
}

void ColorControl::setColor(const QColor &color)
{
    m_color = color;
    bool listed = false;
    for (Swatch *preset : m_presets) {
        const bool selected = preset->color() == color;
        preset->setSelected(selected);
        listed |= selected;
    }
    m_custom->setSelected(!listed);
    m_custom->setColor(listed ? QColor() : color);
}

void ColorControl::choose(const QColor &color)
{
    if (color == m_color)
        return;
    setColor(color);
    emit colorChanged(color);
}

} // namespace stasis::ui
