#pragma once

#include <QAbstractButton>
#include <QColor>
#include <QColorTransform>

namespace stasis::ui {

// 圆形色块按钮。自选颜色的按钮外圈画成色环，中间显示自选的颜色。
class ColorSwatch : public QAbstractButton {
public:
    // toDisplay 把 sRGB 颜色换算到显示器的色彩空间，见 fromSRgb()。
    ColorSwatch(const QColorTransform &toDisplay, const QColor &color, bool custom, QWidget *parent);

    QColor color() const { return m_color; }
    void setColor(const QColor &color);
    void setSelected(bool selected);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColorTransform m_toDisplay;
    QColor m_color;
    bool m_custom = false;
    bool m_selected = false;
};

} // namespace stasis::ui
