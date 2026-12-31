#pragma once

#include <QColor>

class QPainter;
class QPalette;
class QRectF;

namespace stasis::ui {

// 两种画法共用的数值：设置、拼图和剪辑窗口由 Style.cpp 画，截图界面里的面板由 Panel.cpp 的样式表画。
// 名字里有 Panel 的只用在面板上，有 Window 的只用在窗口上，含义相同的放在一起。

// 底色。
inline constexpr QColor kLightBackground(246, 246, 248);
inline constexpr QColor kDarkWindowBackground(30, 30, 32);
inline constexpr QColor kDarkPanelBackground(40, 40, 42);
// 底色上面再放一层内容的地方：窗口里的底板，面板里的输入框。深色外观下底板比窗口亮，输入框比面板暗。
inline constexpr QColor kLightField(255, 255, 255);
inline constexpr QColor kDarkWindowField(44, 44, 47);
inline constexpr QColor kDarkPanelField(26, 26, 28);
inline constexpr QColor kLightWindowText(29, 29, 31);
inline constexpr QColor kLightPanelText(0, 0, 0);
inline constexpr QColor kDarkWindowText(245, 245, 247);
inline constexpr QColor kDarkPanelText(255, 255, 255);

// 下面是用文字的颜色画别的东西时的不透明度。
// 鼠标停留和按下时盖上的一层。窗口里的按钮平时就有底色，盖得比面板里的淡。
inline constexpr qreal kWindowHoverOpacity = 0.05;
inline constexpr qreal kPanelHoverOpacity = 0.08;
inline constexpr qreal kWindowPressedOpacity = 0.1;
inline constexpr qreal kPanelPressedOpacity = 0.16;
// 停用时的文字。
inline constexpr qreal kWindowDisabledOpacity = 0.35;
inline constexpr qreal kPanelDisabledOpacity = 0.25;
// 分隔线。
inline constexpr qreal kWindowLineOpacity = 0.07;
inline constexpr qreal kPanelLineOpacity = 0.12;
// 浮在画面上的面板和提示四周的边框。
inline constexpr qreal kPanelBorderOpacity = 0.18;
// 进度条和滑杆的底槽。
inline constexpr qreal kWindowGrooveOpacity = 0.12;
inline constexpr qreal kPanelGrooveOpacity = 0.1;
// 滚动条。
inline constexpr qreal kWindowScrollBarOpacity = 0.2;
inline constexpr qreal kPanelScrollBarOpacity = 0.25;

// 圆角。
inline constexpr qreal kWindowControlRadius = 7;
inline constexpr qreal kPanelButtonRadius = 6;
inline constexpr qreal kPanelFieldRadius = 5;
inline constexpr qreal kPanelRadius = 8;

// 换成 Stasis 自己的配色和控件，两个系统上样子一样。没有自己画的控件仍然由系统的样式画。程序启动时调用一次。
//
// 配色放在 QPalette 里：Window 是窗口，AlternateBase 是侧栏，Base 是底板，Light 是底槽里的滑块，
// PlaceholderText 是次要的文字，Accent 是强调色。Highlight 是输入框里选中的文字和菜单里选中的一项的底色，
// 和 Accent 一样。
void installStyle();

// 按钮、输入框和底槽的底色。半透明，放在窗口和底板上都看得清。
QColor controlColor(const QPalette &palette);
// 分隔线，和底板的边框。
QColor lineColor(const QPalette &palette);

// 放一组内容的圆角底板。
void drawCard(QPainter *painter, const QRectF &area, const QPalette &palette);
// 滑块下面的一层软阴影。
void drawShadow(QPainter *painter, const QRectF &area, qreal radius);
// 用键盘移到控件上时，沿着 area 里侧画的框。
void drawFocus(QPainter *painter, const QRectF &area, qreal radius, const QPalette &palette);

} // namespace stasis::ui
