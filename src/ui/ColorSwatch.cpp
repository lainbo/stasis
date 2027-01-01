#include "ui/ColorSwatch.h"

#include "ui/Appearance.h"
#include "ui/Colors.h"
#include "ui/Panel.h"
#include "ui/Style.h"

#include <QColorSpace>
#include <QConicalGradient>
#include <QPainter>

#include <algorithm>

namespace stasis::ui {

namespace {

constexpr int kSwatchSize = 24;
constexpr qreal kDotRadius = 8;
constexpr int kCheckerCell = 4;
// 色块和面板的底色对比度低于它时，圈用灰色。WCAG 要求表示状态的图形至少是 3：白色在白色面板上是 1，
// 黑色在深色面板上是 1.5，看不清；其余的常用色最低是橙色在白色面板上的 3.04。
constexpr qreal kMinRingContrast = 3;

// 两个颜色的对比度，按 WCAG 的公式算，从 1（一样）到 21（黑和白）。
qreal contrastRatio(const QColor &a, const QColor &b)
{
    const QColorTransform toLinear = QColorSpace(QColorSpace::SRgb).transformationToColorSpace(QColorSpace::SRgbLinear);
    const auto luminance = [&](const QColor &color) {
        const QColor linear = toLinear.map(color);
        return 0.2126 * linear.redF() + 0.7152 * linear.greenF() + 0.0722 * linear.blueF();
    };
    const auto [darker, lighter] = std::minmax({luminance(a), luminance(b)});
    return (lighter + 0.05) / (darker + 0.05);
}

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
        // 拼图窗口里也有色块，它不在面板里，不跟着面板的样式变。
        const bool ownColor = !m_custom && panelTheme() == PanelTheme::Island && enclosingPanel(this) != this
            && contrastRatio(m_color, colors.background) >= kMinRingContrast;
        // 用自己的颜色时，圈和圆点之间空出 2，露出面板的底色。
        const qreal radius = kDotRadius + (ownColor ? 2.75 : 2.5);
        painter.setPen(QPen(ownColor ? m_toDisplay.map(m_color) : withOpacity(colors.text, 0.588), 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, radius, radius);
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
