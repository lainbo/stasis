#include "platform/ScreenRefresh.h"

#include <QtMath>

#include <utility>

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>

@interface StasisRefreshReceiver : NSObject
- (instancetype)initWithHandler:(std::function<void(int)>)onRefresh;
- (void)stop;
@end

@implementation StasisRefreshReceiver {
    std::function<void(int)> _onRefresh;
    CADisplayLink *_link;
}

- (instancetype)initWithHandler:(std::function<void(int)>)onRefresh
{
    self = [super init];
    _onRefresh = std::move(onRefresh);
    // 正在用的屏幕拔掉以后不再通知，要换一块，否则动画会一直停在那里。
    [NSNotificationCenter.defaultCenter addObserver:self
                                           selector:@selector(watchFastestScreen)
                                               name:NSApplicationDidChangeScreenParametersNotification
                                             object:nil];
    [self watchFastestScreen];
    return self;
}

- (void)watchFastestScreen
{
    NSScreen *fastest = nil;
    for (NSScreen *screen in NSScreen.screens) {
        if (screen.maximumFramesPerSecond > fastest.maximumFramesPerSecond)
            fastest = screen;
    }
    [_link invalidate];
    _link = [fastest displayLinkWithTarget:self selector:@selector(refresh:)];
    [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)refresh:(CADisplayLink *)link
{
    // 回调里可能停止监听，先留一份。
    const auto call = _onRefresh;
    call(qCeil(link.duration * 1000));
}

- (void)stop
{
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [_link invalidate];
}

@end

namespace stasis::platform {

namespace {

class DisplayLink : public ScreenRefreshWatcher {
public:
    explicit DisplayLink(std::function<void(int)> onRefresh)
        : m_receiver([[StasisRefreshReceiver alloc] initWithHandler:std::move(onRefresh)])
    {
    }
    ~DisplayLink() override { [m_receiver stop]; }

private:
    StasisRefreshReceiver *m_receiver;
};

} // namespace

std::unique_ptr<ScreenRefreshWatcher> watchScreenRefresh(std::function<void(int)> onRefresh)
{
    return std::make_unique<DisplayLink>(std::move(onRefresh));
}

} // namespace stasis::platform
