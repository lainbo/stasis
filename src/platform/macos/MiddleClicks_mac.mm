#include "platform/MiddleClicks.h"

#import <AppKit/AppKit.h>

namespace stasis::platform {

namespace {

constexpr NSInteger kMiddleButton = 2;

class GlobalMonitor : public MiddleClickWatcher {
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

std::unique_ptr<MiddleClickWatcher> watchMiddleClicks(std::function<void(const QPoint &)> onPress)
{
    // 监听鼠标不需要额外的权限，只有监听按键才要。
    id monitor = [NSEvent
        addGlobalMonitorForEventsMatchingMask:NSEventMaskOtherMouseDown
                                      handler:^(NSEvent *event) {
                                          if (event.buttonNumber != kMiddleButton)
                                              return;
                                          // 回调里可能停止监听，先留一份。
                                          const auto call = onPress;
                                          // CGEvent 的原点在主屏幕左上角，和 Qt 一样。
                                          call(QPointF::fromCGPoint(CGEventGetLocation(event.CGEvent)).toPoint());
                                      }];
    return std::make_unique<GlobalMonitor>(monitor);
}

} // namespace stasis::platform
