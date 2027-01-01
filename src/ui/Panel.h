#pragma once

#include <QColor>
#include <QSize>

class QMenu;
class QRect;
class QToolButton;
class QWidget;

namespace stasis::ui {

// 浮在画面上的界面（工具栏、二级菜单、提示、菜单）都是同一种面板，新写的从这里的函数开始，外观才一致：
// 底板用 applyPanelStyle()，菜单用 applyPanelMenuStyle()，阴影用 ui/PanelShadow.h，颜色和圆角取 panelColors()
// 和 panelShape()，设置里的下拉框用 settings::ComboBox。绕开它们的写法 scripts/lint.py 和端到端测试会报错。

enum class PanelTheme;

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
    // 四周的边框。有阴影的面板用淡一些的。
    qreal borderOpacity;
    qreal shadowedBorderOpacity;
    // 滑杆的底槽。
    qreal grooveOpacity;
};
PanelShape panelShape();
// theme 样式的。
PanelShape panelShape(PanelTheme theme);

// 截图界面里浮在画面上的面板（工具栏、二级菜单、选色面板、提示）的统一外观：圆角背景，
// 以及面板里文字、工具按钮、输入框和滑杆的样式。换外观时跟着变。
void applyPanelStyle(QWidget *panel);

// 同上，不画底色和边框，它们由 widget 自己决定。
void applyPanelControlStyle(QWidget *widget);

// 把 menu 画成一块浮岛样式的面板：四周有阴影，指着的一项是强调色的，勾选的一项是淡淡的强调色。
// followsTheme 为 true 时，经典样式里仍由系统的样式画；设置窗口不随样式变，那里的菜单传 false。
void applyPanelMenuStyle(QMenu *menu, bool followsTheme = true);

// menu 是面板上的按钮的下拉菜单，创建时它的父控件就是那个按钮。浮岛样式里把它放在按钮所在的面板下面，
// 下面放不下时放在上面。
void placeMenuBelowPanel(QMenu *menu);

// widget 是不是用了 applyPanelStyle() 的面板。
bool isPanel(const QWidget *widget);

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
