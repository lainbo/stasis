#pragma once

class QWidget;

namespace stasis::platform {

// 让截图覆盖窗口盖住菜单栏、程序坞和全屏应用，并在每个桌面空间都能显示。
// 带有 Qt::WindowTransparentForInput 的窗口不接收鼠标，点击和滚动交给下面的程序。要在窗口显示之前调用。
void prepareOverlayWindow(QWidget *window);

// 让菜单、选色面板这类弹出窗口始终显示在覆盖窗口上层。
// Qt 可能在每次弹出时重建原生窗口，所以每次显示之前都要调用。
void preparePopupWindow(QWidget *popup);

// 让系统重新显示本程序现在的鼠标指针。鼠标移动得很快时（比如左右晃动），macOS 会把指针换成箭头，
// 而且不通知程序，所以每次移动鼠标都要调用。
void refreshCursor();

// 把本程序切到前台，让覆盖窗口接收键盘输入，并记下之前在前台的程序。
void activateApp();

// 把前台交还给 activateApp() 之前的程序，方便用户直接粘贴截图。
void restorePreviousApp();

} // namespace stasis::platform
