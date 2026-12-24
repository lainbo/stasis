#include "platform/Windowing.h"

#include "platform/windows/WindowMarks.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <QWidget>
#include <QtMath>

#include <dwmapi.h>
#include <windows.h>

#include <utility>

namespace stasis::platform {

namespace {

// 截图或弹出对话框之前用户正在使用的窗口，可能是本程序的设置窗口。
HWND previousWindow = nullptr;

HWND nativeWindow(const QWidget *window)
{
    return reinterpret_cast<HWND>(window->winId());
}

bool isOwn(HWND window)
{
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    return processId == GetCurrentProcessId();
}

void rememberFrontWindow()
{
    const HWND front = GetForegroundWindow();
    // 截图窗口、工具栏和贴图都在最上层，回去时要找的是它们下面的。
    if (front && !(isOwn(front) && GetWindowLongPtrW(front, GWL_EXSTYLE) & WS_EX_TOPMOST))
        previousWindow = front;
}

// 不出现在任务栏和 Alt+Tab 里，显示和关闭时没有动画。
void prepareFloating(HWND window, LONG_PTR extraStyle = 0)
{
    SetWindowLongPtrW(window, GWL_EXSTYLE, GetWindowLongPtrW(window, GWL_EXSTYLE) | WS_EX_TOOLWINDOW | extraStyle);
    const BOOL noTransitions = TRUE;
    DwmSetWindowAttribute(window, DWMWA_TRANSITIONS_FORCEDISABLED, &noTransitions, sizeof(noTransitions));
}

bool isNormal(HWND window)
{
    DWORD cloaked = 0;
    // 别的虚拟桌面上的窗口和挂起的应用商店程序仍然算可见，但是看不到。
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return IsWindowVisible(window) && !IsIconic(window) && !cloaked && !isOwn(window)
        && !(GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE));
}

} // namespace

void prepareOverlayWindow(QWidget *window)
{
    // 窗口一显示就会到前台，所以要在那之前记下。
    rememberFrontWindow();
    prepareFloating(nativeWindow(window));
}

void prepareRecordingBar(QWidget *window)
{
    prepareFloating(nativeWindow(window), WS_EX_NOACTIVATE);
}

void prepareRecordingEdge(QWidget *window)
{
    prepareRecordingBar(window);
}

void preparePinnedWindow(QWidget *window)
{
    // 接下来可能要让它接收键盘输入，先记下现在的窗口。能不能接收由窗口标志决定，Qt 已经设置好。
    rememberFrontWindow();
    prepareFloating(nativeWindow(window));
    SetPropW(nativeWindow(window), kPinnedProperty, HANDLE(1));
    // Qt 改窗口标志时会重设半透明的样式，系统随之丢掉窗口的内容，重画之前鼠标会穿过它。
    window->repaint();
}

void releaseKeyboard(QWidget *window)
{
    // 用户可能已经换到别的程序。
    if (GetForegroundWindow() == nativeWindow(window))
        restorePreviousApp();
}

void preparePopupWindow(QWidget *popup)
{
    SetWindowPos(nativeWindow(popup), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// Windows 不会自己换掉程序的鼠标指针。
void refreshCursor()
{
}

void moveCursor(const QPoint &pos)
{
    QCursor::setPos(pos);
}

QPointF positionOn(const QPointF &pos, const QScreen *screen)
{
    const QScreen *from = QGuiApplication::screenAt({qFloor(pos.x()), qFloor(pos.y())});
    if (!from || from == screen)
        return pos;
    const QPointF start = from->geometry().topLeft();
    const QPointF pixel = start + (pos - start) * from->devicePixelRatio();
    const QPointF target = screen->geometry().topLeft();
    return target + (pixel - target) / screen->devicePixelRatio();
}

void activateApp()
{
    rememberFrontWindow();
    if (isOwn(GetForegroundWindow()))
        return;
    // Windows 上到前台的是窗口。先让一个看不见的窗口到前台，接下来显示的对话框才不会被挡在别的窗口后面。
    static const HWND hidden = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"STATIC", nullptr, WS_POPUP, 0, 0, 0,
                                               0, nullptr, nullptr, nullptr, nullptr);
    // 只有最近收到输入的程序才能这样做，所以先发送一次不移动的鼠标输入。
    INPUT input{.type = INPUT_MOUSE, .mi = {}};
    SendInput(1, &input, sizeof(input));
    SetForegroundWindow(hidden);
}

void restorePreviousApp()
{
    if (const HWND window = std::exchange(previousWindow, nullptr))
        SetForegroundWindow(window);
}

void showInFront(QWidget *window)
{
    previousWindow = nullptr;
    window->setWindowState(window->windowState() & ~Qt::WindowMinimized);
    window->show();
    window->raise();
    window->activateWindow();
}

void leaveFront()
{
    // 从最上层往下，第一个普通窗口就是用户上一个使用的。
    for (HWND window = GetTopWindow(nullptr); window; window = GetWindow(window, GW_HWNDNEXT)) {
        if (isNormal(window)) {
            SetForegroundWindow(window);
            return;
        }
    }
}

} // namespace stasis::platform
