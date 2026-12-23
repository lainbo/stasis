#include "platform/ScreenCapture.h"

#include "platform/macos/WindowLevels.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QScreen>
#include <QUrl>
#include <QtGui/qscreen_platform.h>

#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <VideoToolbox/VideoToolbox.h>

#include <memory>
#include <unistd.h>
#include <vector>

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
    NSColorSpace *colorSpace = nil;
    CGImageRef image = nullptr;
    QString error;
};

using Jobs = std::shared_ptr<std::vector<CaptureJob>>;
using Done = std::function<void(ScreenCaptureResult)>;

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::platform", text);
}

QString captureProblem(NSError *error)
{
    return tr("没能截到屏幕画面，请再截一次。系统给出的原因：%1")
        .arg(QString::fromNSString(error.localizedDescription));
}

// 把截图转换到显示器自己的色彩空间。Qt 绘制窗口时按显示器的色彩空间解释像素，
// 这样冻结画面和真实屏幕完全一致，导出的图片也带着同样的色彩配置。
QImage toQImage(CGImageRef cgImage, NSColorSpace *colorSpace, const QRect &geometry)
{
    const auto width = CGImageGetWidth(cgImage);
    const auto height = CGImageGetHeight(cgImage);
    CGColorSpaceRef cgColorSpace = colorSpace.CGColorSpace;

    QImage image(int(width), int(height), QImage::Format_ARGB32_Premultiplied);
    CGContextRef context =
        CGBitmapContextCreate(image.bits(), width, height, 8, size_t(image.bytesPerLine()), cgColorSpace,
                              CGBitmapInfo(kCGImageAlphaPremultipliedFirst) | kCGBitmapByteOrder32Little);
    if (!context)
        return {};
    CGContextDrawImage(context, CGRectMake(0, 0, width, height), cgImage);
    CGContextRelease(context);

    // 截屏画面不透明，按不透明格式处理，绘制时可以直接复制像素。
    image.reinterpretAsFormat(QImage::Format_RGB32);
    image.setDevicePixelRatio(qreal(width) / geometry.width());
    if (CFDataRef icc = CGColorSpaceCopyICCData(cgColorSpace)) {
        image.setColorSpace(QColorSpace::fromIccProfile(QByteArray::fromCFData(icc)));
        CFRelease(icc);
    }
    return image;
}

void finish(const Jobs &jobs, const QList<ScreenWindow> &windows, const Done &done)
{
    ScreenCaptureResult result;
    result.windows = windows;
    for (CaptureJob &job : *jobs) {
        if (job.image) {
            QImage image = toQImage(job.image, job.colorSpace, job.geometry);
            CGImageRelease(job.image);
            if (image.isNull())
                job.error = tr("没能读出屏幕画面，请再截一次。");
            else
                result.frames.append({job.geometry, std::move(image)});
        }
        if (result.error.isEmpty())
            result.error = job.error;
    }
    if (!result.error.isEmpty())
        result.frames.clear();
    done(std::move(result));
}

NSScreen *nativeScreen(QScreen *screen)
{
    return screen->nativeInterface<QNativeInterface::QCocoaScreen>()->nativeScreen();
}

CGDirectDisplayID displayIdOf(NSScreen *screen)
{
    return [screen.deviceDescription[@"NSScreenNumber"] unsignedIntValue];
}

// 本程序的贴图。
NSArray<SCWindow *> *pinnedWindows(SCShareableContent *content)
{
    NSMutableArray<SCWindow *> *pinned = [NSMutableArray array];
    for (SCWindow *window in content.windows) {
        if (window.owningApplication.processID == getpid() && window.windowLayer == kPinnedLevel)
            [pinned addObject:window];
    }
    return pinned;
}

// 截取一块显示器上的内容，本程序的窗口里只截取 ownWindows。找不到这块显示器时返回 nil。
SCContentFilter *displayFilter(SCShareableContent *content, CGDirectDisplayID displayId,
                               NSArray<SCWindow *> *ownWindows)
{
    const pid_t pid = getpid();
    NSMutableArray<SCRunningApplication *> *ownApp = [NSMutableArray array];
    for (SCRunningApplication *app in content.applications) {
        if (app.processID == pid)
            [ownApp addObject:app];
    }
    for (SCDisplay *display in content.displays) {
        if (display.displayID == displayId)
            return [[SCContentFilter alloc] initWithDisplay:display
                                      excludingApplications:ownApp
                                           exceptingWindows:ownWindows];
    }
    return nil;
}

void captureDisplays(SCShareableContent *content, Jobs jobs, Done done)
{
    const QList<ScreenWindow> windows = visibleWindows();
    NSArray<SCWindow *> *pinned = pinnedWindows(content);
    dispatch_group_t group = dispatch_group_create();
    for (CaptureJob &job : *jobs) {
        SCContentFilter *filter = displayFilter(content, job.displayId, pinned);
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
                                      if (image)
                                          target->image = CGImageRetain(image);
                                      else
                                          target->error = captureProblem(error);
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

void captureScreens(const QList<QScreen *> &screens, std::function<void(ScreenCaptureResult)> done)
{
    auto jobs = std::make_shared<std::vector<CaptureJob>>();
    for (QScreen *screen : screens) {
        NSScreen *nsScreen = nativeScreen(screen);
        jobs->push_back({
            .geometry = screen->geometry(),
            .displayId = displayIdOf(nsScreen),
            .colorSpace = nsScreen.colorSpace,
        });
    }

    [SCShareableContent getShareableContentExcludingDesktopWindows:YES
                                               onScreenWindowsOnly:YES
                                                 completionHandler:^(SCShareableContent *content, NSError *error) {
                                                     if (content) {
                                                         captureDisplays(content, jobs, done);
                                                         return;
                                                     }
                                                     dispatch_async(dispatch_get_main_queue(),
                                                                    ^{ done({.error = captureProblem(error)}); });
                                                 }];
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
                                         if (SCContentFilter *filter = displayFilter(content, displayId, @[]))
                                             startStream(receiver, filter, source);
                                         else
                                             receiver.errorHandler(tr("这块屏幕找不到了").toNSString());
                                     });
                                 }];
    return std::make_unique<DisplayStream>(receiver);
}

} // namespace stasis::platform
