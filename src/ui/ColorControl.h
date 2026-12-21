#pragma once

#include <QColor>
#include <QColorTransform>
#include <QList>
#include <QWidget>

class QHBoxLayout;

namespace stasis::ui {

class ColorPicker;

// 选颜色的控件：一排常用色，加一个打开选色面板的按钮。前面没有列出的颜色显示在这个按钮中间。
class ColorControl : public QWidget {
    Q_OBJECT

public:
    // toDisplay 把 sRGB 颜色换算到显示器的色彩空间，见 fromSRgb()。
    ColorControl(const QColorTransform &toDisplay, QWidget *parent);

    // 按顺序列出的常用色。改了以后要再调用 setColor()，标出的选中色块才会更新。
    void setPresets(const QList<QColor> &colors);
    // 不发出 colorChanged。
    void setColor(const QColor &color);

signals:
    // 用户选了另一种颜色。
    void colorChanged(const QColor &color);

private:
    class Swatch;

    void choose(const QColor &color);

    QColorTransform m_toDisplay;
    QHBoxLayout *m_layout = nullptr;
    QColor m_color;
    QList<Swatch *> m_presets;
    Swatch *m_custom = nullptr;
    ColorPicker *m_picker = nullptr;
};

} // namespace stasis::ui
