#pragma once

class QToolButton;
class QWidget;

namespace stasis::ui {

// 截图界面里浮在画面上的面板（工具栏、二级菜单、选色面板）的统一外观：浅色圆角背景，
// 以及面板里文字、工具按钮、输入框和滑杆的样式。不随系统的深色外观变化。
void applyPanelStyle(QWidget *panel);

// 面板里的图标按钮。按钮不接收键盘焦点，截图窗口的快捷键始终可用。
QToolButton *createPanelButton(QWidget *parent);

// 面板里分隔两组控件的竖线。
QWidget *createPanelSeparator(QWidget *parent);

} // namespace stasis::ui
