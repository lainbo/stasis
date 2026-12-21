#include "platform/ScreenCapture.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QScreen>
#include <QUrl>
#include <QtGui/qscreen_platform.h>

#import <AppKit/AppKit.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

#include <memory>
#include <unistd.h>
#include <vector>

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

void finish(const Jobs &jobs, const Done &done)
{
    ScreenCaptureResult result;
    for (CaptureJob &job : *jobs) {
        if (job.image) {
            QImage image = toQImage(job.image, job.colorSpace, job.geometry);
            CGImageRelease(job.image);
            if (image.isNull())
                job.error = tr("无法转换截图的像素格式");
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

void captureDisplays(SCShareableContent *content, Jobs jobs, Done done)
{
    const pid_t pid = getpid();
    NSMutableArray<SCRunningApplication *> *ownApp = [NSMutableArray array];
    for (SCRunningApplication *app in content.applications) {
        if (app.processID == pid)
            [ownApp addObject:app];
    }

    dispatch_group_t group = dispatch_group_create();
    for (CaptureJob &job : *jobs) {
        SCDisplay *display = nil;
        for (SCDisplay *candidate in content.displays) {
            if (candidate.displayID == job.displayId)
                display = candidate;
        }
        if (!display) {
            job.error = tr("找不到要截取的显示器");
            continue;
        }

        SCContentFilter *filter = [[SCContentFilter alloc] initWithDisplay:display
                                                     excludingApplications:ownApp
                                                          exceptingWindows:@[]];
        SCStreamConfiguration *config = [[SCStreamConfiguration alloc] init];
        config.width = size_t(filter.contentRect.size.width * filter.pointPixelScale);
        config.height = size_t(filter.contentRect.size.height * filter.pointPixelScale);
        config.captureResolution = SCCaptureResolutionBest;
        config.showsCursor = NO;
        // 名称虽然只提单个窗口，但截取整块显示器时系统也会按它处理，默认的 YES 会去掉所有窗口的阴影。
        config.ignoreShadowsSingleWindow = NO;

        CaptureJob *target = &job;
        dispatch_group_enter(group);
        [SCScreenshotManager
            captureImageWithFilter:filter
                     configuration:config
                 completionHandler:^(CGImageRef image, NSError *error) {
                     if (image)
                         target->image = CGImageRetain(image);
                     else
                         target->error =
                             tr("截取显示器画面失败：%1").arg(QString::fromNSString(error.localizedDescription));
                     dispatch_group_leave(group);
                 }];
    }

    // block 只复制按值捕获的 C++ 对象，所以 jobs 和 done 按值传进这个函数，
    // 由 block 各自持有一份，所有截图回调结束前不会被释放。
    dispatch_group_notify(group, dispatch_get_main_queue(), ^{ finish(jobs, done); });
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
        NSScreen *nsScreen = screen->nativeInterface<QNativeInterface::QCocoaScreen>()->nativeScreen();
        jobs->push_back({
            .geometry = screen->geometry(),
            .displayId = [nsScreen.deviceDescription[@"NSScreenNumber"] unsignedIntValue],
            .colorSpace = nsScreen.colorSpace,
        });
    }

    [SCShareableContent
        getShareableContentExcludingDesktopWindows:YES
                               onScreenWindowsOnly:YES
                                 completionHandler:^(SCShareableContent *content, NSError *error) {
                                     if (content) {
                                         captureDisplays(content, jobs, done);
                                         return;
                                     }
                                     dispatch_async(dispatch_get_main_queue(), ^{
                                         done({.error = tr("无法读取可截取的显示器：%1")
                                                            .arg(QString::fromNSString(error.localizedDescription))});
                                     });
                                 }];
}

} // namespace stasis::platform
