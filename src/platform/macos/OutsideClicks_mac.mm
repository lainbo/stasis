#include "platform/OutsideClicks.h"

#include <QHash>

#include <utility>

#import <AppKit/AppKit.h>

namespace stasis::platform {

namespace {

// 按下右键以后，最多等这么久菜单弹出来，单位是秒。
constexpr NSTimeInterval kMenuTimeout = 0.5;

// 打开一个菜单又马上关闭。系统同一时间只允许一个菜单，其他程序的菜单会因此关闭。
// 菜单的层级比截图窗口低，被盖住看不见。
void flashMenu()
{
    NSMenu *menu = [[NSMenu alloc] init];
    [menu addItemWithTitle:@"" action:nil keyEquivalent:@""];
    NSTimer *close = [NSTimer timerWithTimeInterval:0.01
                                            repeats:NO
                                              block:^(NSTimer *) { [menu cancelTrackingWithoutAnimation]; }];
    // 菜单打开时只运行这个模式的定时器。
    [NSRunLoop.mainRunLoop addTimer:close forMode:NSEventTrackingRunLoopMode];
    [menu popUpMenuPositioningItem:nil atLocation:NSEvent.mouseLocation inView:nil];
}

class GlobalMonitor : public OutsideClickWatcher {
public:
    explicit GlobalMonitor(id monitor)
        : m_monitor(monitor)
    {
    }

    ~GlobalMonitor() override { [NSEvent removeMonitor:m_monitor]; }

private:
    id m_monitor;
};

} // namespace

std::unique_ptr<OutsideClickWatcher> watchOutsideClicks(std::function<void(Qt::MouseButton, const QPoint &)> onPress,
                                                        const QRect &)
{
    // 监听鼠标不需要额外的权限，只有监听按键才要。拦下点击要让用户允许本程序控制整台 Mac，所以只旁观。
    id monitor = [NSEvent
        addGlobalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown
        | NSEventMaskOtherMouseDown
                                      handler:^(NSEvent *event) {
                                          static const QHash<NSInteger, Qt::MouseButton> buttons{
                                              {0, Qt::LeftButton},
                                              {1, Qt::RightButton},
                                              {2, Qt::MiddleButton},
                                          };
                                          const auto button = buttons.constFind(event.buttonNumber);
                                          if (button == buttons.cend())
                                              return;
                                          // 回调里可能停止监听，先留一份。
                                          const auto call = onPress;
                                          // CGEvent 的原点在主屏幕左上角，和 Qt 一样。
                                          call(*button,
                                               QPointF::fromCGPoint(CGEventGetLocation(event.CGEvent)).toPoint());
                                      }];
    return std::make_unique<GlobalMonitor>(monitor);
}

void closeOutsideMenus()
{
    NSDistributedNotificationCenter *center = NSDistributedNotificationCenter.defaultCenter;
    __block bool isOwnMenu = true;
    __block id observer = nil;
    const auto stop = ^{
        if (observer)
            [center removeObserver:observer];
        observer = nil;
    };
    // 任何程序打开菜单时，系统都发送这个通知。第一个通知来自下面的 flashMenu()。
    observer = [center addObserverForName:@"com.apple.HIToolbox.beginMenuTrackingNotification"
                                   object:nil
                                    queue:nil
                               usingBlock:^(NSNotification *) {
                                   if (std::exchange(isOwnMenu, false))
                                       return;
                                   stop();
                                   flashMenu();
                               }];
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(kMenuTimeout * NSEC_PER_SEC)), dispatch_get_main_queue(),
                   stop);
    // 菜单可能已经打开了。
    dispatch_async(dispatch_get_main_queue(), ^{ flashMenu(); });
}

} // namespace stasis::platform
