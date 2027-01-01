#include "ui/ColorSwatch.h"

#include "ui/Colors.h"
#include "ui/Panel.h"
#include "ui/Style.h"

#include <QConicalGradient>
#include <QPainter>

namespace stasis::ui {

namespace {

constexpr int kSwatchSize = 24;
constexpr qreal kDotRadius = 8;
constexpr int kCheckerCell = 4;

} // namespace

ColorSwatch::ColorSwatch(const QColorTransform &toDisplay, const QColor &color, bool custom, QWidget *parent)
    : QAbstractButton(parent)
    , m_toDisplay(toDisplay)
    , m_color(color)
    , m_custom(custom)
{
    setFixedSize(kSwatchSize, kSwatchSize);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover);
}

void ColorSwatch::setColor(const QColor &color)
{
    m_color = color;
    update();
}

void ColorSwatch::setSelected(bool selected)
{
    m_selected = selected;
    update();
}

void ColorSwatch::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QPointF center = QRectF(rect()).center();
    const PanelColors colors = panelColors();

    if (underMouse()) {
        painter.setPen(Qt::NoPen);
        const qreal radius = panelInnerRadius(this);
        painter.setBrush(withOpacity(colors.text, panelShape().hoverOpacity));
        painter.drawRoundedRect(rect(), radius, radius);
    }
    if (m_selected) {
        painter.setPen(QPen(withOpacity(colors.text, 0.588), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, kDotRadius + 2.5, kDotRadius + 2.5);
    }

    if (!m_custom) {
        painter.setPen(QPen(withOpacity(colors.text, 0.157), 1));
        painter.setBrush(m_color.alpha() == 0 ? checkerboard(kCheckerCell) : QBrush(m_toDisplay.map(m_color)));
        painter.drawEllipse(center, kDotRadius, kDotRadius);
        return;
    }
    QConicalGradient ring(center, 90);
    ring.setStops(hueGradientStops());
    painter.setPen(Qt::NoPen);
    painter.setBrush(ring);
    painter.drawEllipse(center, kDotRadius, kDotRadius);
    painter.setBrush(colors.field);
    painter.drawEllipse(center, kDotRadius - 2.5, kDotRadius - 2.5);
    if (m_color.isValid()) {
        painter.setBrush(m_toDisplay.map(m_color));
        painter.drawEllipse(center, kDotRadius - 4, kDotRadius - 4);
    }
}

} // namespace stasis::ui
