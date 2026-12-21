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
}

class ToolState;

// 标注工具的二级菜单：当前工具的样式、粗细和颜色。改动写回 ToolState，作用于选中的标注和之后画的标注。
// 选中工具后显示在工具栏下面，按当前工具的样式选项换按钮。
class PropertyBar : public QWidget {
    Q_OBJECT

public:
    // toDisplay 把 sRGB 颜色换算到所在显示器的色彩空间。
    PropertyBar(ToolState *tools, const QColorTransform &toDisplay, QWidget *parent);

private:
    void rebuildVariants();
    void syncWithStyle();

    ToolState *m_tools = nullptr;
    QHBoxLayout *m_variantLayout = nullptr;
    QButtonGroup *m_variantButtons = nullptr;
    QWidget *m_variantSeparator = nullptr;
    QSlider *m_width = nullptr;
    QLabel *m_widthLabel = nullptr;
    ui::ColorControl *m_color = nullptr;
};

} // namespace stasis
