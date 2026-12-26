#include "platform/ScreenCapture.h"

#include "platform/Translation.h"
#include "platform/macos/BackgroundCursor.h"
#include "platform/macos/ScreenContent.h"

#include <QColorSpace>
#include <QCursor>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QScreen>
#include <QUrl>

#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <VideoToolbox/VideoToolbox.h>

#include <algorithm>
#include <memory>
#include <vector>

#include <unistd.h>

// 接收连续截取的画面。stopped 只在主线程读写，停止以后不再调用回调。
@interface StasisStreamReceiver : NSObject <SCStreamOutput, SCStreamDelegate>
@property (nonatomic) BOOL stopped;
@property (nonatomic) SCStream *stream;
@property (nonatomic, copy) void (^frameHandler)(CGImageRef image);
@property (nonatomic, copy) void (^errorHandler)(NSString *reason);
@end

@implementation StasisStreamReceiver

- (void)stream:(SCStream *)stream didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer ofType:(SCStreamOutputType)type
{
    // 画面没有变化时系统也会通知，这时没有图片。
    CVPixelBufferRef pixels = CMSampleBufferGetImageBuffer(sampleBuffer);
    if (!pixels)
        return;
    CGImageRef image = nullptr;
    VTCreateCGImageFromCVPixelBuffer(pixels, nullptr, &image);
    if (!image)
        return;
    self.frameHandler(image);
    CGImageRelease(image);
}

- (void)stream:(SCStream *)stream didStopWithError:(NSError *)error
{
    self.errorHandler(error.localizedDescription);
}

@end

namespace stasis::platform {

namespace {

struct CaptureJob {
    QRect geometry;
    CGDirectDisplayID displayId = 0;
    qreal scale = 1;
    NSColorSpace *colorSpace = nil;
    // 鼠标周围的一块在显示器里的位置，单位是逻辑像素。鼠标离这块屏幕很远时为空。
    QRect pointerArea;
    QImage image;
    // pointerArea 里的指针，背景透明。没有显示指针时为空。
    CGImageRef pointer = nullptr;
    QString error;
};

using Jobs = std::shared_ptr<std::vector<CaptureJob>>;
using Done = std::function<void(ScreenCaptureResult)>;
// 每块显示器的截取条件，用显示器的编号查找。
using Filters = NSDictionary<NSNumber *, SCContentFilter *>;

// 上一次查询到的截取条件。查询一次要十几毫秒，屏幕和本程序的窗口都没有变化时接着用。只在主线程读写。
Filters *lastFilters = nil;
// 那时屏幕上本程序的窗口。条件里只保留了其中的贴图和普通窗口；一个窗口也没有时，系统给的程序列表里
// 没有本程序，条件里也就没有排除它。
NSSet<NSNumber *> *lastOwnWindows = nil;

NSSet<NSNumber *> *ownWindowsOnScreen()
{
    NSArray<NSDictionary *> *infos = CFBridgingRelease(CGWindowListCopyWindowInfo(
        kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
    NSMutableSet<NSNumber *> *windows = [NSMutableSet set];
    for (NSDictionary *info in infos) {
        if ([info[(__bridge id)kCGWindowOwnerPID] intValue] == getpid())
            [windows addObject:info[(__bridge id)kCGWindowNumber]];
    }
    return windows;
}

bool canReuseFilters(const std::vector<CaptureJob> &jobs)
{
    return std::ranges::all_of(jobs,
                               [](const CaptureJob &job) {
                                   SCContentFilter *filter = lastFilters[@(job.displayId)];
                                   return filter && filter.pointPixelScale == job.scale
                                       && CGRectEqualToRect(filter.includedDisplays.firstObject.frame,
                                                            CGDisplayBounds(job.displayId));
                               })
        && [ownWindowsOnScreen() isEqualToSet:lastOwnWindows];
}

// 查询现在的截取条件，记下来给以后用。done 在后台调用，查询失败时 filters 为 nil。
void queryFilters(void (^done)(Filters *filters, NSError *error))
{
    [SCShareableContent getShareableContentExcludingDesktopWindows:YES
                                               onScreenWindowsOnly:YES
                                                 completionHandler:^(SCShareableContent *content, NSError *error) {
                                                     if (!content) {
                                                         done(nil, error);
                                                         return;
                                                     }
                                                     NSMutableDictionary<NSNumber *, SCContentFilter *> *filters =
                                                         [NSMutableDictionary dictionary];
                                                     for (SCDisplay *display in content.displays)
                                                         filters[@(display.displayID)] =
                                                             displayFilter(content, display.displayID, true);
                                                     NSMutableSet<NSNumber *> *ownWindows = [NSMutableSet set];
                                                     for (SCWindow *window in content.windows) {
                                                         if (window.owningApplication.processID == getpid())
                                                             [ownWindows addObject:@(window.windowID)];
                                                     }
                                                     dispatch_async(dispatch_get_main_queue(), ^{
                                                         lastFilters = filters;
                                                         lastOwnWindows = ownWindows;
                                                     });
                                                     done(filters, nil);
                                                 }];
}

QString captureProblem(NSError *error)
{
    return tr("没能截到屏幕画面，请再截一次。系统给出的原因：%1")
        .arg(QString::fromNSString(error.localizedDescription));
}

// 把 cgImage 画满 image，颜色转换到 colorSpace。
bool draw(CGImageRef cgImage, QImage &image, CGColorSpaceRef colorSpace)
{
    const auto width = size_t(image.width());
    const auto height = size_t(image.height());
    CGContextRef context =
        CGBitmapContextCreate(image.bits(), width, height, 8, size_t(image.bytesPerLine()), colorSpace,
                              CGBitmapInfo(kCGImageAlphaPremultipliedFirst) | kCGBitmapByteOrder32Little);
    if (!context)
        return false;
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), cgImage);
    CGContextRelease(context);
    return true;
}

QColorSpace toQColorSpace(CGColorSpaceRef colorSpace)
{
    CFDataRef icc = CGColorSpaceCopyICCData(colorSpace);
    if (!icc)
        return {};
    const QByteArray data = QByteArray::fromCFData(icc);
    CFRelease(icc);
    return QColorSpace::fromIccProfile(data);
}

// 把截图转换到显示器自己的色彩空间。Qt 绘制窗口时按显示器的色彩空间解释像素，
// 这样冻结画面和真实屏幕完全一致，导出的图片也带着同样的色彩配置。
QImage toQImage(CGImageRef cgImage, NSColorSpace *colorSpace, const QRect &geometry)
{
    const auto width = CGImageGetWidth(cgImage);
    const auto height = CGImageGetHeight(cgImage);
    CGColorSpaceRef cgColorSpace = colorSpace.CGColorSpace;

    QImage image(int(width), int(height), QImage::Format_ARGB32_Premultiplied);
    if (!draw(cgImage, image, cgColorSpace))
        return {};

    // 截屏画面不透明，按不透明格式处理，绘制时可以直接复制像素。
    image.reinterpretAsFormat(QImage::Format_RGB32);
    image.setDevicePixelRatio(qreal(width) / geometry.width());
    image.setColorSpace(toQColorSpace(cgColorSpace));
    return image;
}

// screen 里 job.pointerArea 这一块，画上指针。
ImagePatch withPointer(const CaptureJob &job, const QImage &screen)
{
    const qreal scale = screen.devicePixelRatio();
    const QRect area =
        QRectF(QPointF(job.pointerArea.topLeft()) * scale, QSizeF(job.pointerArea.size()) * scale).toRect();
    ImagePatch patch{screen.copy(area), area.topLeft()};
    draw(job.pointer, patch.image, job.colorSpace.CGColorSpace);
    return patch;
}

void finish(const Jobs &jobs, const QList<ScreenWindow> &windows, const Done &done)
{
    ScreenCaptureResult result;
    result.windows = windows;
    for (const CaptureJob &job : *jobs) {
        if (!job.image.isNull())
            result.frames.append({job.geometry, job.image, job.pointer ? withPointer(job, job.image) : ImagePatch()});
        CGImageRelease(job.pointer);
        if (result.error.isEmpty())
            result.error = job.error;
    }
    if (!result.error.isEmpty()) {
        result.frames.clear();
        // 再截一次时重新查询。
        lastFilters = nil;
    }
    done(std::move(result));
}

void captureDisplays(Filters *filters, Jobs jobs, Done done)
{
    const QList<ScreenWindow> windows = visibleWindows();
    dispatch_group_t group = dispatch_group_create();
    for (CaptureJob &job : *jobs) {
        SCContentFilter *filter = filters[@(job.displayId)];
        if (!filter) {
            job.error = tr("有一块屏幕找不到了，可能刚断开连接。请再截一次。");
            continue;
        }

        SCStreamConfiguration *config = [[SCStreamConfiguration alloc] init];
        config.width = size_t(filter.contentRect.size.width * filter.pointPixelScale);
        config.height = size_t(filter.contentRect.size.height * filter.pointPixelScale);
        config.captureResolution = SCCaptureResolutionBest;
        config.showsCursor = NO;
        // 名称虽然只提单个窗口，但截取整块显示器时系统也会按它处理，默认的 YES 会去掉所有窗口的阴影。
        config.ignoreShadowsSingleWindow = NO;

        CaptureJob *target = &job;
        dispatch_group_enter(group);
        [SCScreenshotManager captureImageWithFilter:filter
                                      configuration:config
                                  completionHandler:^(CGImageRef image, NSError *error) {
                                      // 指针的图晚到十毫秒左右，正好在这段时间里转换画面。
                                      if (image) {
                                          target->image = toQImage(image, target->colorSpace, target->geometry);
                                          if (target->image.isNull())
                                              target->error = tr("没能读出屏幕画面，请再截一次。");
                                      } else {
                                          target->error = captureProblem(error);
                                      }
                                      dispatch_group_leave(group);
                                  }];
        if (job.pointerArea.isEmpty())
            continue;
        // 单独截一张只有指针的图，一个窗口也不包含，背景就是透明的。
        SCContentFilter *pointerFilter = [[SCContentFilter alloc] initWithDisplay:filter.includedDisplays.firstObject
                                                                 includingWindows:@[]];
        SCStreamConfiguration *pointerConfig = [[SCStreamConfiguration alloc] init];
        pointerConfig.sourceRect = job.pointerArea.toCGRect();
        pointerConfig.width = size_t(job.pointerArea.width() * filter.pointPixelScale);
        pointerConfig.height = size_t(job.pointerArea.height() * filter.pointPixelScale);
        pointerConfig.captureResolution = SCCaptureResolutionBest;
        pointerConfig.showsCursor = YES;
        dispatch_group_enter(group);
        [SCScreenshotManager captureImageWithFilter:pointerFilter
                                      configuration:pointerConfig
                                  completionHandler:^(CGImageRef image, NSError *) {
                                      // 指针被别的程序藏起来时会失败，这时没有指针可以显示。
                                      target->pointer = CGImageRetain(image);
                                      dispatch_group_leave(group);
                                  }];
    }

    // block 只复制按值捕获的 C++ 对象，所以 jobs 和 done 按值传进这个函数，
    // 由 block 各自持有一份，所有截图回调结束前不会被释放。
    dispatch_group_notify(group, dispatch_get_main_queue(), ^{ finish(jobs, windows, done); });
}

class DisplayStream : public ScreenStream {
public:
    explicit DisplayStream(StasisStreamReceiver *receiver)
        : m_receiver(receiver)
    {
    }

    ~DisplayStream() override
    {
        m_receiver.stopped = YES;
        [m_receiver.stream stopCaptureWithCompletionHandler:nil];
        m_receiver.stream = nil;
    }

private:
    StasisStreamReceiver *m_receiver;
};

// source 是要截取的范围在 filter 的显示器里的位置，单位是逻辑像素。
void startStream(StasisStreamReceiver *receiver, SCContentFilter *filter, CGRect source)
{
    SCStreamConfiguration *config = [[SCStreamConfiguration alloc] init];
    config.sourceRect = source;
    config.width = size_t(source.size.width * filter.pointPixelScale);
    config.height = size_t(source.size.height * filter.pointPixelScale);
    config.captureResolution = SCCaptureResolutionBest;
    config.pixelFormat = kCVPixelFormatType_32BGRA;
    config.showsCursor = NO;
    // 截得越密，相邻两帧重叠得越多，滚得快时也接得上。
    config.minimumFrameInterval = CMTimeMake(1, 60);

    SCStream *stream = [[SCStream alloc] initWithFilter:filter configuration:config delegate:receiver];
    receiver.stream = stream;
    NSError *error = nil;
    // 转换像素格式在后台完成，不占用主线程。
    dispatch_queue_t queue = dispatch_queue_create("com.stasis.stream", DISPATCH_QUEUE_SERIAL);
    if (![stream addStreamOutput:receiver type:SCStreamOutputTypeScreen sampleHandlerQueue:queue error:&error]) {
        receiver.errorHandler(error.localizedDescription);
        return;
    }
    [stream startCaptureWithCompletionHandler:^(NSError *startError) {
        if (startError)
            receiver.errorHandler(startError.localizedDescription);
    }];
}

} // namespace

bool hasScreenCaptureAccess()
{
    return CGPreflightScreenCaptureAccess();
}

void requestScreenCaptureAccess()
{
    // 第一次调用时系统会把本程序加进权限列表，之后用户才能在系统设置里看到它。
    CGRequestScreenCaptureAccess();
    QDesktopServices::openUrl(
        QUrl(QStringLiteral("x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture")));
}

QRect placeOnDesktop(const ScreenFrame &frame)
{
    return frame.geometry;
}

bool canJoin(const ScreenFrame &, const ScreenFrame &)
{
    return true;
}

void prepareScreenCapture()
{
    queryFilters(^(Filters *filters, NSError *) {
        // 程序里第一次创建 SCStream 时，系统要准备音频和摄像头，花几十毫秒。这里只创建，不截取。
        if (SCContentFilter *filter = filters.allValues.firstObject)
            (void)[[SCStream alloc] initWithFilter:filter
                                     configuration:[[SCStreamConfiguration alloc] init]
                                          delegate:nil];
    });
}

QColorSpace screenColorSpace(QScreen *screen)
{
    const QColorSpace colorSpace = toQColorSpace(nativeScreen(screen).colorSpace.CGColorSpace);
    // Qt 不能把颜色转换到某些显示器校准软件生成的色彩配置。
    return colorSpace.isValidTarget() ? colorSpace : QColorSpace::SRgb;
}

void captureScreens(const QList<QScreen *> &screens, std::function<void(ScreenCaptureResult)> done)
{
    // 打字时指针会藏起来，鼠标动了才出现，先让它显示出来才能截到。没有先隐藏过时，取消隐藏不起作用。
    allowCursorInBackground();
    [NSCursor setHiddenUntilMouseMoves:YES];
    [NSCursor setHiddenUntilMouseMoves:NO];
    const QRect pointerArea(QCursor::pos() - QPoint(kPointerReach, kPointerReach),
                            QSize(kPointerReach, kPointerReach) * 2);
    auto jobs = std::make_shared<std::vector<CaptureJob>>();
    for (QScreen *screen : screens) {
        NSScreen *nsScreen = nativeScreen(screen);
        const QRect geometry = screen->geometry();
        jobs->push_back({
            .geometry = geometry,
            .displayId = displayIdOf(nsScreen),
            .scale = nsScreen.backingScaleFactor,
            .colorSpace = nsScreen.colorSpace,
            .pointerArea = (pointerArea & geometry).translated(-geometry.topLeft()),
        });
    }

    if (canReuseFilters(*jobs)) {
        captureDisplays(lastFilters, jobs, done);
        return;
    }
    queryFilters(^(Filters *filters, NSError *error) {
        if (filters)
            captureDisplays(filters, jobs, done);
        else
            dispatch_async(dispatch_get_main_queue(), ^{ done({.error = captureProblem(error)}); });
    });
}

std::unique_ptr<ScreenStream> startScreenStream(const QRect &area, std::function<void(const QImage &)> onFrame,
                                                std::function<void(const QString &)> onError)
{
    QScreen *screen = QGuiApplication::screenAt(area.center());
    NSScreen *nsScreen = nativeScreen(screen);
    NSColorSpace *colorSpace = nsScreen.colorSpace;
    const CGDirectDisplayID displayId = displayIdOf(nsScreen);
    // block 不会复制引用指向的对象，要先复制到局部变量。
    const QRect geometry = area;
    const CGRect source = area.translated(-screen->geometry().topLeft()).toCGRect();

    StasisStreamReceiver *receiver = [[StasisStreamReceiver alloc] init];
    __weak StasisStreamReceiver *weakReceiver = receiver;
    receiver.frameHandler = ^(CGImageRef cgImage) {
        const QImage image = toQImage(cgImage, colorSpace, geometry);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (StasisStreamReceiver *current = weakReceiver; current && !current.stopped)
                onFrame(image);
        });
    };
    receiver.errorHandler = ^(NSString *reason) {
        const QString text = tr("截取中断了，已经拼好的部分还能保存。原因：%1").arg(QString::fromNSString(reason));
        dispatch_async(dispatch_get_main_queue(), ^{
            if (StasisStreamReceiver *current = weakReceiver; current && !current.stopped)
                onError(text);
        });
    };

    [SCShareableContent
        getShareableContentExcludingDesktopWindows:YES
                               onScreenWindowsOnly:YES
                                 completionHandler:^(SCShareableContent *content, NSError *error) {
                                     if (!content) {
                                         receiver.errorHandler(error.localizedDescription);
                                         return;
                                     }
                                     dispatch_async(dispatch_get_main_queue(), ^{
                                         if (receiver.stopped)
                                             return;
                                         if (SCContentFilter *filter = displayFilter(content, displayId, false))
                                             startStream(receiver, filter, source);
                                         else
                                             receiver.errorHandler(tr("这块屏幕找不到了").toNSString());
                                     });
                                 }];
    return std::make_unique<DisplayStream>(receiver);
}

} // namespace stasis::platform
