#pragma once

#include <QWidget>

class QButtonGroup;
class QColorTransform;
class QHBoxLayout;
class QLabel;
class QSlider;

namespace stasis {

namespace ui {
class ColorControl;
class NumberField;
} // namespace ui

class ToolState;

// 标注工具的二级菜单：当前工具的样式、粗细、圆角、颜色，或者聚光灯的遮罩。
// 改动写回 ToolState，作用于选中的标注和之后画的标注。
// 选中工具后显示在工具栏下面，按当前工具的样式选项换按钮。
class PropertyBar : public QWidget {
    Q_OBJECT

public:
    // toDisplay 把 sRGB 颜色换算到所在显示器的色彩空间。
    PropertyBar(ToolState *tools, const QColorTransform &toDisplay, QWidget *parent);

    // 让当前工具的滑杆接收方向键。只在选中了工具时调用。
    void focusSlider();

private:
    void rebuildVariants();
    void syncWithStyle();
    void syncWithDimming();

    ToolState *m_tools = nullptr;
    QHBoxLayout *m_variantLayout = nullptr;
    QButtonGroup *m_variantButtons = nullptr;
    QWidget *m_variantSeparator = nullptr;
    QWidget *m_modes = nullptr;
    QButtonGroup *m_modeButtons = nullptr;
    QLabel *m_brushLabel = nullptr;
    QSlider *m_width = nullptr;
    QLabel *m_widthLabel = nullptr;
    // 圆角的名称和输入框，只在工具能调圆角时显示。
    QWidget *m_cornerRadiusGroup = nullptr;
    ui::NumberField *m_cornerRadius = nullptr;
    QWidget *m_colorSeparator = nullptr;
    ui::ColorControl *m_color = nullptr;
    QWidget *m_blockGroup = nullptr;
    QSlider *m_blockSize = nullptr;
    QLabel *m_blockLabel = nullptr;
    // 遮罩的名称、滑块和数值，只在选中聚光灯工具时显示。
    QWidget *m_dimmingGroup = nullptr;
    QSlider *m_dimming = nullptr;
    QLabel *m_dimmingLabel = nullptr;
};

} // namespace stasis
