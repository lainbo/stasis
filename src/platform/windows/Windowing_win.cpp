#include "platform/Windowing.h"

#include "platform/windows/WindowMarks.h"

#include <QCursor>
#include <QEvent>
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

// 给没有边框的 window 加上系统的阴影。
void addShadow(HWND window)
{
    // 系统按边框画阴影，所以让边框占一个像素，它在窗口的内容底下，看不到。
    // Qt 改窗口标志时会去掉这个边框，先关再开，系统才会重新画阴影。
    for (const DWMNCRENDERINGPOLICY policy : {DWMNCRP_DISABLED, DWMNCRP_ENABLED})
        DwmSetWindowAttribute(window, DWMWA_NCRENDERING_POLICY, &policy, sizeof(policy));
    const MARGINS bottom{0, 0, 0, 1};
    DwmExtendFrameIntoClientArea(window, &bottom);
    // 有边框线时，系统会在整个窗口底下垫一层白色，图片里透明的地方就看不到下面的内容。
    const COLORREF noBorder = DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(window, DWMWA_BORDER_COLOR, &noBorder, sizeof(noBorder));
    // 圆角会切掉图片的四个角。
    const DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
}

bool isNormal(HWND window)
{
    DWORD cloaked = 0;
    // 别的虚拟桌面上的窗口和挂起的应用商店程序仍然算可见，但是看不到。
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    return IsWindowVisible(window) && !IsIconic(window) && !cloaked && !isOwn(window)
        && !(GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE));
}

// 保存对话框是系统的窗口，Qt 不提供它，所以等窗口显示时再把它放到最上层。
class ShownDialogRaiser : public DialogRaiser {
public:
    ~ShownDialogRaiser() override { UnhookWinEvent(m_hook); }

private:
    static void CALLBACK onShow(HWINEVENTHOOK, DWORD, HWND window, LONG object, LONG, DWORD, DWORD)
    {
        // 对话框里的控件显示时也会通知。
        if (object == OBJID_WINDOW && GetAncestor(window, GA_ROOT) == window)
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    HWINEVENTHOOK m_hook = SetWinEventHook(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW, nullptr, &ShownDialogRaiser::onShow,
                                           GetCurrentProcessId(), 0, WINEVENT_OUTOFCONTEXT);
};

// 让标题栏的颜色和 window 的侧栏一样，切换浅色和深色时跟着变。
class TitleBarColor : public QObject {
public:
    explicit TitleBarColor(QWidget *window)
        : QObject(window)
    {
        apply(window);
    }

    bool eventFilter(QObject *window, QEvent *event) override
    {
        if (event->type() == QEvent::PaletteChange)
            apply(static_cast<QWidget *>(window));
        return false;
    }

private:
    static void apply(const QWidget *window)
    {
        const QColor color = window->palette().color(QPalette::AlternateBase);
        const COLORREF caption = RGB(color.red(), color.green(), color.blue());
        DwmSetWindowAttribute(nativeWindow(window), DWMWA_CAPTION_COLOR, &caption, sizeof(caption));
    }
};

} // namespace

void prepareOverlayWindow(QWidget *window)
{
    // 窗口一显示就会到前台，所以要在那之前记下。
    rememberFrontWindow();
    prepareFloating(nativeWindow(window));
}

void setWindowTop(QWidget *window, qreal top)
{
    const int y = qRound(top);
    if (window->y() != y)
        window->move(window->x(), y);
}

void prepareRecordingControl(QWidget *window)
{
    prepareFloating(nativeWindow(window), WS_EX_NOACTIVATE);
}

void preparePinnedWindow(QWidget *window)
{
    // 接下来可能要让它接收键盘输入，先记下现在的窗口。能不能接收由窗口标志决定，Qt 已经设置好。
    rememberFrontWindow();
    prepareFloating(nativeWindow(window));
    SetPropW(nativeWindow(window), kPinnedProperty, HANDLE(1));
    // 历史截图也用这个函数，它的阴影由 prepareGlassWindow() 决定。标注时窗口设了形状，阴影却按整个窗口画，
    // 会在工具栏旁边透明的地方围出一个空框。
    const Qt::WindowFlags flags = window->windowFlags();
    if (flags.testFlag(Qt::FramelessWindowHint) && !flags.testFlag(Qt::NoDropShadowWindowHint)
        && window->mask().isEmpty())
        addShadow(nativeWindow(window));
    // Qt 改窗口标志时会重设半透明的样式，系统随之丢掉窗口的内容，重画之前鼠标会穿过它。
    window->repaint();
}

void releaseKeyboard(QWidget *window)
{
    // 用户可能已经换到别的程序。
    if (GetForegroundWindow() == nativeWindow(window))
        restorePreviousApp();
}

void releaseMouse(QWidget *window)
{
    const HWND handle = nativeWindow(window);
    const LONG_PTR style = GetWindowLongPtrW(handle, GWL_EXSTYLE);
    // 有 WS_EX_LAYERED 时，WS_EX_TRANSPARENT 才会把鼠标交给下面的窗口。
    SetWindowLongPtrW(handle, GWL_EXSTYLE, style | WS_EX_LAYERED | WS_EX_TRANSPARENT);
    if (style & WS_EX_LAYERED)
        return;
    // 系统从这时起才保存窗口画出的内容，所以设好不透明度以后要重新画一次。
    SetLayeredWindowAttributes(handle, 0, 255, LWA_ALPHA);
    window->repaint();
}

std::unique_ptr<DialogRaiser> raiseDialogs()
{
    return std::make_unique<ShownDialogRaiser>();
}

void preparePopupWindow(QWidget *popup)
{
    SetWindowPos(nativeWindow(popup), HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

// 阴影的窗口和提示是同一种，Qt 已经让它显示在最上层。
void prepareShadowWindow(QWidget *, QWidget *)
{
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

int blendTitleBar(QWidget *window)
{
    window->installEventFilter(new TitleBarColor(window));
    return 0;
}

void showInFront(QWidget *window)
{
    previousWindow = nullptr;
    SetPropW(nativeWindow(window), kNormalProperty, HANDLE(1));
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
