#include "platform/ImageWriting.h"

#include <QImage>

#import <Foundation/Foundation.h>
#import <ImageIO/ImageIO.h>

namespace stasis::platform {

namespace {

// 截图里的文字仍然清楚，照片比 JPG 小一半以上。1 表示无损，系统写不了无损的 AVIF。
constexpr double kQuality = 0.8;
constexpr double kMetersPerInch = 0.0254;

} // namespace

bool writeAvif(const QImage &image, const QString &path)
{
    const auto url = (__bridge CFURLRef)[NSURL fileURLWithPath:path.toNSString()];
    const id created = CFBridgingRelease(CGImageDestinationCreateWithURL(url, CFSTR("public.avif"), 1, nullptr));
    // 文件夹不能写入时为空。
    if (!created)
        return false;
    const auto destination = (__bridge CGImageDestinationRef)created;
    const id cgImage = CFBridgingRelease(image.toCGImage());
    NSDictionary *properties = @{
        (id)kCGImageDestinationLossyCompressionQuality : @(kQuality),
        (id)kCGImagePropertyDPIWidth : @(image.dotsPerMeterX() * kMetersPerInch),
        (id)kCGImagePropertyDPIHeight : @(image.dotsPerMeterY() * kMetersPerInch),
    };
    CGImageDestinationAddImage(destination, (__bridge CGImageRef)cgImage, (__bridge CFDictionaryRef)properties);
    return CGImageDestinationFinalize(destination);
}

} // namespace stasis::platform
