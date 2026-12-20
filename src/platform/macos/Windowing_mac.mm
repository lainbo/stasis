#include "platform/Windowing.h"

#include <QWidget>

#import <AppKit/AppKit.h>

namespace stasis::platform {

namespace {

NSRunningApplication *previousApp = nil;

} // namespace

void prepareOverlayWindow(QWidget *window)
{
    // winId() 会立即创建原生窗口。Qt 只在创建窗口和修改窗口标志时设置层级，所以之后改的值会保留。
    NSView *view = (__bridge NSView *)reinterpret_cast<void *>(window->winId());
    NSWindow *nsWindow = view.window;
    nsWindow.level = NSScreenSaverWindowLevel;
    nsWindow.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
                                | NSWindowCollectionBehaviorFullScreenAuxiliary
                                | NSWindowCollectionBehaviorStationary
                                | NSWindowCollectionBehaviorIgnoresCycle;
    nsWindow.animationBehavior = NSWindowAnimationBehaviorNone;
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
