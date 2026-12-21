#include "ui/ColorControl.h"

#include "ui/ColorPicker.h"
#include "ui/Colors.h"

#include <QAbstractButton>
#include <QColorTransform>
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
    , m_picker(new ColorPicker(toDisplay, this))
{
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    // 第一个留给默认颜色，由 setDefaultColor() 设置。
    for (const QColor &preset : QList<QColor>{QColor()} + kPresetColors) {
        auto *swatch = new Swatch(toDisplay, preset, false, this);
        swatch->setToolTip(preset.name());
        connect(swatch, &QAbstractButton::clicked, this, [this, swatch] { choose(swatch->color()); });
        layout->addWidget(swatch);
        m_presets.append(swatch);
    }

    m_custom = new Swatch(toDisplay, QColor(), true, this);
    m_custom->setToolTip(tr("自定义颜色"));
    connect(m_custom, &QAbstractButton::clicked, this,
            [this] { m_picker->popup(m_color, QRect(m_custom->mapToGlobal(QPoint(0, 0)), m_custom->size())); });
    layout->addWidget(m_custom);

    connect(m_picker, &ColorPicker::colorPicked, this, &ColorControl::choose);
}

void ColorControl::setDefaultColor(const QColor &color)
{
    m_presets.first()->setColor(color);
    m_presets.first()->setToolTip(color.name());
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
