#include "platform/Windowing.h"

#include "platform/macos/WindowLevels.h"

#include <QPoint>
#include <QWidget>

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

// CoreGraphics 里没有公开的函数，很多程序用它在后台显示自己的指针。
extern "C" int CGSMainConnectionID();
extern "C" CGError CGSSetConnectionProperty(int connection, int target, CFStringRef key, CFTypeRef value);

// 本程序不在前台时，AppKit 不换鼠标指针。它在鼠标移进 view、在里面移动，或者 Qt 换了指针时，把 Qt 的指针交给系统。
@interface StasisCursorKeeper : NSObject
- (instancetype)initWithView:(NSView *)view;
@end

@implementation StasisCursorKeeper {
    __weak NSView *_view;
}

- (instancetype)initWithView:(NSView *)view
{
    self = [super init];
    _view = view;
    // cursor 是 Qt 的 QNSView 的属性。
    [view addObserver:self forKeyPath:@"cursor" options:0 context:nil];
    const NSTrackingAreaOptions options =
        NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect;
    [view addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:options owner:self userInfo:nil]];
    return self;
}

- (void)showCursor
{
    // 工具栏旁边透明的地方属于下面的程序，由它决定指针。
    if ([NSWindow windowNumberAtPoint:NSEvent.mouseLocation belowWindowWithWindowNumber:0] == _view.window.windowNumber)
        [static_cast<NSCursor *>([_view valueForKey:@"cursor"]) set];
}

- (void)mouseEntered:(NSEvent *)event
{
    [self showCursor];
}

- (void)mouseMoved:(NSEvent *)event
{
    [self showCursor];
}

- (void)mouseExited:(NSEvent *)event
{
}

- (void)observeValueForKeyPath:(NSString *)keyPath
                      ofObject:(id)object
                        change:(NSDictionary *)change
                       context:(void *)context
{
    [self showCursor];
}

@end

namespace stasis::platform {

namespace {

constexpr NSWindowLevel kOverlayLevel = NSScreenSaverWindowLevel;

NSRunningApplication *previousApp = nil;

// winId() 会立即创建原生窗口。Qt 只在创建窗口和修改窗口标志时设置层级，所以之后改的值会保留。
NSWindow *nativeWindow(QWidget *window)
{
    return ((__bridge NSView *)reinterpret_cast<void *>(window->winId())).window;
}

// 点击这个窗口时，不把本程序切到前台。只对 Qt::Tool 窗口有效。
void preventActivation(NSWindow *nsWindow)
{
    // Qt::Tool 窗口默认在本程序不在前台时隐藏。
    nsWindow.hidesOnDeactivate = NO;
    nsWindow.styleMask |= NSWindowStyleMaskNonactivatingPanel;
    // 窗口创建以后才加上 NonactivatingPanel 时，系统不会更新“点击时不激活程序”的标记，只能用这个没有公开的方法设置。
    const SEL setter = NSSelectorFromString(@"_setPreventsActivation:");
    if ([nsWindow respondsToSelector:setter])
        reinterpret_cast<void (*)(id, SEL, BOOL)>([nsWindow methodForSelector:setter])(nsWindow, setter, YES);
}

// 窗口自己处理拖动，不让系统同时缩放它。本程序不在前台时，鼠标在它上面也显示它自己的指针。
void prepareDragging(NSWindow *nsWindow)
{
    nsWindow.styleMask &= ~NSWindowStyleMaskResizable;

    static const char kCursorKeeper = 0;
    NSView *view = nsWindow.contentView;
    if (objc_getAssociatedObject(view, &kCursorKeeper))
        return;
    CGSSetConnectionProperty(CGSMainConnectionID(), CGSMainConnectionID(), CFSTR("SetsCursorInBackground"),
                             kCFBooleanTrue);
    objc_setAssociatedObject(view, &kCursorKeeper, [[StasisCursorKeeper alloc] initWithView:view],
                             OBJC_ASSOCIATION_RETAIN);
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

void prepareRecordingBar(QWidget *window)
{
    prepareOverlayWindow(window);
    preventActivation(nativeWindow(window));
}

void prepareRecordingEdge(QWidget *window)
{
    prepareRecordingBar(window);
    prepareDragging(nativeWindow(window));
}

void preparePinnedWindow(QWidget *window)
{
    NSWindow *nsWindow = nativeWindow(window);
    nsWindow.level = kPinnedLevel;
    nsWindow.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
        | NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorIgnoresCycle;
    nsWindow.animationBehavior = NSWindowAnimationBehaviorNone;
    preventActivation(nsWindow);
    prepareDragging(nsWindow);
}

void releaseKeyboard(QWidget *window)
{
    [nativeWindow(window) resignKeyWindow];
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

void moveCursor(const QPoint &pos)
{
    CGWarpMouseCursorPosition(pos.toCGPoint());
    // 否则之后的 0.25 秒里，移动真实的鼠标没有反应。
    CGAssociateMouseAndMouseCursorPosition(true);
}

QPointF positionOn(const QPointF &pos, const QScreen *)
{
    return pos;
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
    if (previousApp) {
        [previousApp activateWithOptions:0];
        previousApp = nil;
        return;
    }
    // 截图前本程序就在前台，说明设置窗口开着。覆盖窗口关闭后，系统不会自动让它接收按键。
    for (NSWindow *window in NSApp.orderedWindows) {
        if (window.visible && window.level == NSNormalWindowLevel && window.canBecomeKeyWindow) {
            [window makeKeyWindow];
            return;
        }
    }
}

void showInFront(QWidget *window)
{
    previousApp = nil;
    [NSApp activateIgnoringOtherApps:YES];
    window->show();
    window->raise();
    window->activateWindow();
}

void leaveFront()
{
    // Stasis 没有自己的菜单栏，它在前台时，菜单栏仍然属于上一个程序。
    [NSWorkspace.sharedWorkspace.menuBarOwningApplication activateWithOptions:0];
}

} // namespace stasis::platform
