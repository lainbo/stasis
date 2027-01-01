#pragma once

#include <QColor>
#include <QSize>

class QRect;
class QToolButton;
class QWidget;

namespace stasis::ui {

// 面板的颜色，浅色和深色外观各有一套。
struct PanelColors {
    QColor background;
    // 输入框的底色。
    QColor field;
    // 文字的颜色。边框和鼠标停留时的底色也用它，只是更透明。
    QColor text;
};

// 现在的外观和样式用的颜色。
PanelColors panelColors();
// 深色外观下图标的颜色。
QColor panelIconColor();

// 面板的圆角和间距，和用文字的颜色画别的东西时的不透明度。随样式变。
struct PanelShape {
    qreal radius;
    // 按钮的圆角。
    qreal buttonRadius;
    // 面板的边到按钮的距离，也是按钮的边到图标的距离。
    int padding;
    // 工具栏上相邻两个按钮的距离。
    int spacing;
    // 鼠标停留和按下时盖上的一层。
    qreal hoverOpacity;
    qreal pressedOpacity;
    // 分隔线。
    qreal lineOpacity;
    // 四周的边框。
    qreal borderOpacity;
    // 滑杆的底槽。
    qreal grooveOpacity;
};
PanelShape panelShape();

// 截图界面里浮在画面上的面板（工具栏、二级菜单、选色面板、提示）的统一外观：圆角背景，
// 以及面板里文字、工具按钮、输入框和滑杆的样式。换外观时跟着变。
void applyPanelStyle(QWidget *panel);

// 同上，不画底色和边框，它们由 widget 自己决定。
void applyPanelControlStyle(QWidget *widget);

// widget 所在的面板，不在面板里时是 widget 自己。
const QWidget *enclosingPanel(const QWidget *widget);

// 面板里的 widget 鼠标停留时，底色的圆角。浮岛样式里按它离面板的边有多远来算，和面板的圆角同心。
qreal panelInnerRadius(const QWidget *widget);

// area 会不会挡住 window 里显示着的面板。area 是屏幕上的位置。
bool coversPanel(const QRect &area, const QWidget *window);

// 面板里图标的大小。
inline constexpr QSize kPanelIconSize(20, 20);

// 面板里的图标按钮。按钮不接收键盘焦点，截图窗口的快捷键始终可用。
// stasisPrimary 属性为真的是主要按钮，带着文字，只在浮岛样式里用。
QToolButton *createPanelButton(QWidget *parent);

// 把 panel 标成放选项的面板：浮岛样式里，选中的一项是淡淡的强调色，不像工具栏上选中的工具那样醒目。
void markOptionsPanel(QWidget *panel);

// 面板里分隔两组控件的竖线。
QWidget *createPanelSeparator(QWidget *parent);

// 面板里放一段内容的底板，底色和输入框一样。
QWidget *createPanelField(QWidget *parent);

} // namespace stasis::ui
