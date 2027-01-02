#include "platform/WindowDetection.h"

#include "platform/macos/PrivacyPage.h"
#include "platform/macos/WindowLevels.h"

#include <QDeadlineTimer>
#include <QOperatingSystemVersion>
#include <QString>

#import <AppKit/AppKit.h>
#import <ApplicationServices/ApplicationServices.h>

#include <chrono>
#include <unistd.h>

// 其他程序的一个界面元素，记下来以后不用再问。
@interface StasisElement : NSObject
@property (nonatomic) QRect frame;
// 滚动区域会裁掉里面的元素超出它的部分。
@property (nonatomic) BOOL clips;
// 外面一层的 AXUIElementRef。
@property (nonatomic) id parent;
@end

@implementation StasisElement
@end

// 查找界面元素。只在一个后台队列里使用，除了 stopped：它只在主线程读写，停止以后不再调用回调。
@interface StasisElementLookup : NSObject
@property (nonatomic) BOOL stopped;
- (QList<QRect>)framesAt:(QPoint)pos inProcess:(pid_t)pid;
@end

namespace {

// 程序超过这么久没有响应就放弃这一次查询，单位是秒。
constexpr float kMessagingTimeout = 0.25F;
// 往外找每一层最多用这么久。没找完的下次接着找，已经找到的不用再问。
constexpr std::chrono::milliseconds kWalkTime(100);

QRect frameOf(id position, id size)
{
    CGRect frame = CGRectZero;
    // 元素没有位置或大小时，得到的是另一种类型的值。
    if (!AXValueGetValue((__bridge AXValueRef)position, kAXValueTypeCGPoint, &frame.origin)
        || !AXValueGetValue((__bridge AXValueRef)size, kAXValueTypeCGSize, &frame.size))
        return {};
    return QRectF::fromCGRect(frame).toAlignedRect();
}

} // namespace

@implementation StasisElementLookup {
    // 键是 AXUIElementRef。
    NSMapTable<id, StasisElement *> *_known;
}

- (instancetype)init
{
    self = [super init];
    _known = [NSMapTable strongToStrongObjectsMapTable];
    return self;
}

// 程序没有响应或者元素已经不在时返回 nil。
- (StasisElement *)elementFor:(id)reference
{
    if (StasisElement *known = [_known objectForKey:reference])
        return known;
    // 一次问完，每多问一次都要等程序回答。
    NSArray *names = @[
        (__bridge id)kAXRoleAttribute,
        (__bridge id)kAXPositionAttribute,
        (__bridge id)kAXSizeAttribute,
        (__bridge id)kAXParentAttribute,
    ];
    CFArrayRef copied = nullptr;
    if (AXUIElementCopyMultipleAttributeValues((__bridge AXUIElementRef)reference, (__bridge CFArrayRef)names,
                                               AXCopyMultipleAttributeOptions(0), &copied)
        != kAXErrorSuccess)
        return nil;
    NSArray *values = CFBridgingRelease(copied);
    StasisElement *element = [[StasisElement alloc] init];
    element.clips = [values[0] isEqual:(__bridge id)kAXScrollAreaRole];
    element.frame = frameOf(values[1], values[2]);
    if (CFGetTypeID((__bridge CFTypeRef)values[3]) == AXUIElementGetTypeID())
        element.parent = values[3];
    [_known setObject:element forKey:reference];
    return element;
}

// 只问鼠标处最里层的元素，再沿着它往外找。不遍历窗口里的元素，所以元素再多，要问的次数也只和层数有关。
- (QList<QRect>)framesAt:(QPoint)pos inProcess:(pid_t)pid
{
    id application = CFBridgingRelease(AXUIElementCreateApplication(pid));
    AXUIElementRef hit = nullptr;
    if (AXUIElementCopyElementAtPosition((__bridge AXUIElementRef)application, float(pos.x()), float(pos.y()), &hit)
        != kAXErrorSuccess)
        return {};
    QList<QRect> frames;
    const QDeadlineTimer deadline(kWalkTime);
    for (id reference = CFBridgingRelease(hit); reference && !deadline.hasExpired();) {
        StasisElement *element = [self elementFor:reference];
        if (element.clips) {
            for (QRect &inner : frames)
                inner &= element.frame;
        }
        frames.append(element.frame);
        reference = element.parent;
    }
    return frames;
}

@end

namespace stasis::platform {

namespace {

class AccessibilityFinder : public ElementFinder {
public:
    ~AccessibilityFinder() override { m_lookup.stopped = YES; }

    void find(const ScreenWindow &window, const QPoint &pos, std::function<void(QList<QRect>)> done) override
    {
        StasisElementLookup *lookup = m_lookup;
        // block 不会复制引用指向的对象，要先复制到局部变量。
        const auto pid = pid_t(window.processId);
        const QPoint position = pos;
        dispatch_async(m_queue, ^{
            const QList<QRect> frames = [lookup framesAt:position inProcess:pid];
            dispatch_async(dispatch_get_main_queue(), ^{
                if (!lookup.stopped)
                    done(frames);
            });
        });
    }

private:
    StasisElementLookup *m_lookup = [[StasisElementLookup alloc] init];
    dispatch_queue_t m_queue =
        dispatch_queue_create("com.stasis.elements",
                              dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL_WITH_AUTORELEASE_POOL,
                                                                      QOS_CLASS_USER_INITIATED, 0));
};

// 程序坞和一些工具在上层放了铺满屏幕的透明窗口，它们不是用户看到的窗口。
bool coversDisplay(const CGRect &bounds)
{
    CGDirectDisplayID display = 0;
    uint32_t count = 0;
    CGGetDisplaysWithRect(bounds, 1, &display, &count);
    return count > 0 && CGRectContainsRect(bounds, CGDisplayBounds(display));
}

} // namespace

QList<ScreenWindow> visibleWindows()
{
    NSArray<NSDictionary *> *infos = CFBridgingRelease(CGWindowListCopyWindowInfo(
        kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
    QList<ScreenWindow> windows;
    for (NSDictionary *info in infos) {
        const pid_t pid = [info[(__bridge id)kCGWindowOwnerPID] intValue];
        const int layer = [info[(__bridge id)kCGWindowLayer] intValue];
        CGRect bounds = CGRectZero;
        CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)info[(__bridge id)kCGWindowBounds], &bounds);
        if (pid == getpid()) {
            if (layer == kPinnedLevel || layer == kCGNormalWindowLevel)
                windows.append({QRectF::fromCGRect(bounds).toAlignedRect()});
            continue;
        }
        // 鼠标指针也是窗口。有的程序在屏幕角落放着只有一个像素的窗口。
        if (layer < kCGNormalWindowLevel || layer >= CGWindowLevelForKey(kCGCursorWindowLevelKey) ||
            [info[(__bridge id)kCGWindowAlpha] doubleValue] == 0 || bounds.size.width <= 1 || bounds.size.height <= 1
            || (layer > kCGNormalWindowLevel && coversDisplay(bounds)))
            continue;
        windows.append({QRectF::fromCGRect(bounds).toAlignedRect(), pid});
    }
    return windows;
}

bool hasElementAccess()
{
    return AXIsProcessTrusted();
}

void requestElementAccess()
{
    AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef) @{(__bridge id)kAXTrustedCheckOptionPrompt : @YES});
    openPrivacyPage(QStringLiteral("Privacy_Accessibility"));
}

bool mustAddForElementAccess()
{
    return QOperatingSystemVersion::current() >= QOperatingSystemVersion(QOperatingSystemVersion::MacOS, 27, 3);
}

std::unique_ptr<ElementFinder> createElementFinder()
{
    AXUIElementRef systemWide = AXUIElementCreateSystemWide();
    // 对本程序的所有查询生效。
    AXUIElementSetMessagingTimeout(systemWide, kMessagingTimeout);
    CFRelease(systemWide);
    return std::make_unique<AccessibilityFinder>();
}

} // namespace stasis::platform
