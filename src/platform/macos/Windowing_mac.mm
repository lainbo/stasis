#include "platform/Windowing.h"

#include <QWidget>

#import <AppKit/AppKit.h>

namespace stasis::platform {

namespace {

constexpr NSWindowLevel kOverlayLevel = NSScreenSaverWindowLevel;

NSRunningApplication *previousApp = nil;

// winId() 会立即创建原生窗口。Qt 只在创建窗口和修改窗口标志时设置层级，所以之后改的值会保留。
NSWindow *nativeWindow(QWidget *window)
{
    return ((__bridge NSView *)reinterpret_cast<void *>(window->winId())).window;
}

} // namespace

void prepareOverlayWindow(QWidget *window)
{
    NSWindow *nsWindow = nativeWindow(window);
    nsWindow.level = kOverlayLevel;
    nsWindow.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
        | NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorStationary
        | NSWindowCollectionBehaviorIgnoresCycle;
    nsWindow.animationBehavior = NSWindowAnimationBehaviorNone;
    // 接收鼠标的窗口默认值也是 NO，但明确设置过，系统才把整个窗口范围内的点击都交给它。
    // 否则鼠标顶到屏幕最上沿时，点击会穿过 Qt 的窗口，落到下面的菜单栏上。
    nsWindow.ignoresMouseEvents = window->windowFlags().testFlag(Qt::WindowTransparentForInput);
}

void preparePopupWindow(QWidget *popup)
{
    // Qt 给弹出窗口的层级和覆盖窗口相同。同层级的窗口被点击时，系统可能把它提到最前面，
    // 覆盖窗口就会盖住还开着的弹出窗口，远程控制软件发出的点击就会这样。
    nativeWindow(popup).level = kOverlayLevel + 1;
}

void refreshCursor()
{
    [NSCursor.currentCursor set];
}

void activateApp()
{
    NSRunningApplication *frontmost = NSWorkspace.sharedWorkspace.frontmostApplication;
    if (![frontmost isEqual:NSRunningApplication.currentApplication])
        previousApp = frontmost;
    // [NSApp activate] 只是请求，用户正在使用别的应用时系统会拒绝，截图界面就收不到按键。
    // activateIgnoringOtherApps:YES 不论其他应用状态都会激活。
    [NSApp activateIgnoringOtherApps:YES];
}

void restorePreviousApp()
{
    if (!previousApp)
        return;
    [previousApp activateWithOptions:0];
    previousApp = nil;
}

} // namespace stasis::platform
