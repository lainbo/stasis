#include "platform/Windowing.h"

#include "platform/macos/BackgroundCursor.h"
#include "platform/macos/WindowLevels.h"

#include <QCursor>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPoint>
#include <QPointer>
#include <QWidget>
#include <QWindow>

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include <cmath>

// 本程序不在前台时，AppKit 不换鼠标指针，Qt 也忽略鼠标的移动。它把鼠标的移动转给 Qt 的窗口，再把窗口的指针交给系统。
@interface StasisCursorKeeper : NSObject
- (instancetype)initWithWindow:(QWidget *)window view:(NSView *)view;
@end

@implementation StasisCursorKeeper {
    QPointer<QWidget> _window;
    __weak NSView *_view;
}

- (instancetype)initWithWindow:(QWidget *)window view:(NSView *)view
{
    self = [super init];
    _window = window;
    _view = view;
    // cursor 是 Qt 的 QNSView 的属性。
    [view addObserver:self forKeyPath:@"cursor" options:0 context:nil];
    const NSTrackingAreaOptions options =
        NSTrackingMouseEnteredAndExited | NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect;
    [view addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect options:options owner:self userInfo:nil]];
    return self;
}

// 工具栏旁边透明的地方属于下面的程序，由它决定指针。
- (BOOL)isUnderMouse
{
    return
        [NSWindow windowNumberAtPoint:NSEvent.mouseLocation belowWindowWithWindowNumber:0] == _view.window.windowNumber;
}

- (void)showCursor
{
    if (![self isUnderMouse])
        return;
    NSCursor *cursor = [_view valueForKey:@"cursor"];
    stasis::platform::changeCursorInBackground([cursor] { [cursor set]; });
}

- (void)followMouse
{
    if (!NSApp.active && _window) {
        QWindow *window = _window->windowHandle();
        if ([self isUnderMouse]) {
            const QPointF global = QCursor::pos();
            const QPointF pos = window->mapFromGlobal(global);
            // 先移进窗口，Qt 才会换成工具栏这类子控件的指针。
            if (!_window->underMouse()) {
                QEnterEvent enter(pos, pos, global);
                QCoreApplication::sendEvent(window, &enter);
            }
            QMouseEvent move(QEvent::MouseMove, pos, global, Qt::NoButton, Qt::NoButton,
                             QGuiApplication::keyboardModifiers());
            QCoreApplication::sendEvent(window, &move);
        } else if (_window->underMouse()) {
            QEvent leave(QEvent::Leave);
            QCoreApplication::sendEvent(window, &leave);
        }
    }
    [self showCursor];
}

- (void)mouseEntered:(NSEvent *)event
{
    [self followMouse];
}

- (void)mouseMoved:(NSEvent *)event
{
    [self followMouse];
}

- (void)mouseExited:(NSEvent *)event
{
    [self followMouse];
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
void prepareDragging(QWidget *window)
{
    NSWindow *nsWindow = nativeWindow(window);
    nsWindow.styleMask &= ~NSWindowStyleMaskResizable;

    static const char kCursorKeeper = 0;
    NSView *view = nsWindow.contentView;
    if (objc_getAssociatedObject(view, &kCursorKeeper))
        return;
    objc_setAssociatedObject(view, &kCursorKeeper, [[StasisCursorKeeper alloc] initWithWindow:window view:view],
                             OBJC_ASSOCIATION_RETAIN);
}

// 保存对话框和提示框是系统的窗口，Qt 不提供它们，而且显示时才定下层级，所以等它们开始接收按键时再改。
class ModalRaiser : public DialogRaiser {
public:
    ModalRaiser()
        : m_observer([NSNotificationCenter.defaultCenter addObserverForName:NSWindowDidBecomeKeyNotification
                                                                     object:nil
                                                                      queue:nil
                                                                 usingBlock:^(NSNotification *notification) {
                                                                     NSWindow *window = notification.object;
                                                                     if (window == NSApp.modalWindow)
                                                                         window.level = kOverlayLevel + 1;
                                                                 }])
    {
    }
    ~ModalRaiser() override { [NSNotificationCenter.defaultCenter removeObserver:m_observer]; }

private:
    id<NSObject> m_observer;
};

// 按住 window 顶上高 height 的空白处可以拖动它。控件不处理的点击才会传到窗口。
class TitleBarDragger : public QObject {
public:
    TitleBarDragger(QWidget *window, int height)
        : QObject(window)
        , m_height(height)
    {
    }

    bool eventFilter(QObject *window, QEvent *event) override
    {
        if (event->type() != QEvent::MouseButtonPress)
            return false;
        const auto *press = static_cast<QMouseEvent *>(event);
        if (press->button() == Qt::LeftButton && press->position().y() < m_height)
            static_cast<QWidget *>(window)->windowHandle()->startSystemMove();
        return false;
    }

private:
    int m_height;
};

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

void setWindowTop(QWidget *window, qreal top)
{
    NSWindow *nsWindow = nativeWindow(window);
    const CGFloat primaryHeight = NSScreen.screens.firstObject.frame.size.height;
    const NSRect frame = nsWindow.frame;
    const CGFloat scale = nsWindow.backingScaleFactor > 0 ? nsWindow.backingScaleFactor : 1.0;
    const CGFloat targetY = std::round((primaryHeight - top - frame.size.height) * scale) / scale;
    if (std::abs(frame.origin.y - targetY) < 0.01)
        return;
    [nsWindow setFrameOrigin:NSMakePoint(frame.origin.x, targetY)];
}

void prepareRecordingControl(QWidget *window)
{
    prepareOverlayWindow(window);
    preventActivation(nativeWindow(window));
    prepareDragging(window);
}

void preparePinnedWindow(QWidget *window)
{
    NSWindow *nsWindow = nativeWindow(window);
    nsWindow.level = kPinnedLevel;
    nsWindow.collectionBehavior = NSWindowCollectionBehaviorCanJoinAllSpaces
        | NSWindowCollectionBehaviorFullScreenAuxiliary | NSWindowCollectionBehaviorIgnoresCycle;
    nsWindow.animationBehavior = NSWindowAnimationBehaviorNone;
    preventActivation(nsWindow);
    prepareDragging(window);
}

void releaseKeyboard(QWidget *window)
{
    [nativeWindow(window) resignKeyWindow];
}

void releaseMouse(QWidget *window)
{
    nativeWindow(window).ignoresMouseEvents = YES;
}

void preparePopupWindow(QWidget *popup)
{
    // Qt 给弹出窗口的层级和覆盖窗口相同。同层级的窗口被点击时，系统可能把它提到最前面，
    // 覆盖窗口就会盖住还开着的弹出窗口，远程控制软件发出的点击就会这样。
    nativeWindow(popup).level = kOverlayLevel + 1;
}

void prepareShadowWindow(QWidget *shadow, QWidget *owner)
{
    NSWindow *ownerWindow = nativeWindow(owner);
    NSWindow *shadowWindow = nativeWindow(shadow);
    shadowWindow.level = ownerWindow.level;
    shadowWindow.collectionBehavior = ownerWindow.collectionBehavior;
    shadowWindow.animationBehavior = NSWindowAnimationBehaviorNone;
}

std::unique_ptr<DialogRaiser> raiseDialogs()
{
    return std::make_unique<ModalRaiser>();
}

void refreshCursor()
{
    changeCursorInBackground([] { [NSCursor.currentCursor set]; });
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

int blendTitleBar(QWidget *window)
{
    window->setWindowFlags(window->windowFlags() | Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint);
    window->setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
    NSWindow *native = nativeWindow(window);
    native.titleVisibility = NSWindowTitleHidden;
    // 有工具栏的窗口，三个按钮离窗口的边远一些，和下面的菜单对得齐。
    native.toolbar = [NSToolbar new];
    native.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
    // 三个按钮的上下留一样多。
    NSButton *close = [native standardWindowButton:NSWindowCloseButton];
    const NSRect area = [close convertRect:close.bounds toView:nil];
    const int height = qRound(2 * (native.frame.size.height - NSMidY(area)));
    window->installEventFilter(new TitleBarDragger(window, height));
    return height;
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
