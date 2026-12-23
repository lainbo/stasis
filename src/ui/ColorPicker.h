#pragma once

#include <QColor>
#include <QColorTransform>
#include <QList>
#include <QWidget>

class QHBoxLayout;
class QLineEdit;

namespace stasis::ui {

class ColorSwatch;

// 弹出式选色面板：在饱和度、明度区域和色相条里点选，或者输入 HEX、RGB 后按回车，也可以点最近用过的颜色。
// 点面板外面或按 Esc 关闭。
class ColorPicker : public QWidget {
    Q_OBJECT

public:
    // toDisplay 把 sRGB 颜色换算到显示器的色彩空间，见 fromSRgb()。
    ColorPicker(const QColorTransform &toDisplay, QWidget *parent);

    // 从 color 开始选色，面板显示在 anchor（全局坐标）下方，下方放不下时显示在上方。
    void popup(const QColor &color, const QRect &anchor);

signals:
    // 在渐变区域里按下或拖动时连续发出；在输入框里按回车、点最近用过的颜色时发出一次。
    void colorPicked(const QColor &color);
    void closed();

protected:
    void hideEvent(QHideEvent *event) override;

private:
    class GradientArea;

    QColor color() const;
    void setColor(const QColor &color);
    void setHsv(float hue, float saturation, float value);
    void applyInput();
    // 选定 color 并关闭面板。
    void choose(const QColor &color);
    void listRecentColors();
    void setInputValid(bool valid);

    QColorTransform m_toDisplay;
    GradientArea *m_field = nullptr;
    GradientArea *m_hueBar = nullptr;
    QLineEdit *m_input = nullptr;
    // 最近用过的颜色，连同标题。没有用过时隐藏。
    QWidget *m_recent = nullptr;
    QHBoxLayout *m_recentRow = nullptr;
    QList<ColorSwatch *> m_recentSwatches;
    float m_hue = 0;
    float m_saturation = 0;
    float m_value = 0;
};

} // namespace stasis::ui
