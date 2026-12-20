#pragma once

class QWidget;

namespace stasis::platform {

// 让截图覆盖窗口盖住菜单栏、程序坞和全屏应用，并在每个桌面空间都能显示。
// 要在窗口显示之前调用。
void prepareOverlayWindow(QWidget *window);

// 把本程序切到前台，让覆盖窗口接收键盘输入，并记下之前在前台的程序。
void activateApp();

// 把前台交还给 activateApp() 之前的程序，方便用户直接粘贴截图。
void restorePreviousApp();

} // namespace stasis::platform
