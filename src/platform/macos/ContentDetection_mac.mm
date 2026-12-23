#include "platform/ContentDetection.h"

#include <QImage>

#import <Foundation/Foundation.h>
#import <Vision/Vision.h>

#include <algorithm>

namespace stasis::platform {

namespace {

// 图片太大时，Vision 会漏掉小的二维码，所以分成几块识别。这是每一块的边长，单位是像素。
constexpr int kPartSize = 2400;
// 相邻两块重叠一半，切口上的二维码在其中一块里是完整的。
constexpr int kPartOverlap = kPartSize / 2;

// 一个方向上的一段。
struct Part {
    int start;
    int end;
    // 二维码的中心在这个范围里时归这一段，重叠的部分才不会找到两次。
    int from;
    int to;
};

QList<Part> splitLength(int length)
{
    QList<Part> parts;
    for (int start = 0, end = 0; end < length; start += kPartSize - kPartOverlap) {
        end = std::min(start + kPartSize, length);
        parts.append(
            {start, end, start > 0 ? start + kPartOverlap / 2 : 0, end < length ? end - kPartOverlap / 2 : length});
    }
    return parts;
}

QList<QrCode> findQrCodesInPart(const QImage &part)
{
    VNDetectBarcodesRequest *request = [[VNDetectBarcodesRequest alloc] init];
    request.symbologies = @[ VNBarcodeSymbologyQR ];
    const CGImageRef image = part.toCGImage();
    [[[VNImageRequestHandler alloc] initWithCGImage:image options:@{}] performRequests:@[ request ] error:nil];
    CGImageRelease(image);

    QList<QrCode> codes;
    for (VNBarcodeObservation *code in request.results) {
        // 位置是占图片宽和高的比例，从左下角算起。
        const CGRect box = code.boundingBox;
        const QRectF area(CGRectGetMinX(box) * part.width(), (1 - CGRectGetMaxY(box)) * part.height(),
                          box.size.width * part.width(), box.size.height * part.height());
        codes.append({area.toAlignedRect(), QString::fromNSString(code.payloadStringValue)});
    }
    return codes;
}

} // namespace

QList<TextRange> findContacts(const QString &text)
{
    QList<TextRange> contacts;
    @autoreleasepool {
        NSString *string = text.toNSString();
        NSDataDetector *detector =
            [NSDataDetector dataDetectorWithTypes:NSTextCheckingTypePhoneNumber | NSTextCheckingTypeAddress error:nil];
        for (NSTextCheckingResult *match in [detector matchesInString:string
                                                              options:0
                                                                range:NSMakeRange(0, string.length)])
            contacts.append({qsizetype(match.range.location), qsizetype(match.range.length)});
    }
    return contacts;
}

QList<QrCode> findQrCodes(const QImage &image)
{
    QList<QrCode> codes;
    for (const Part &row : splitLength(image.height())) {
        for (const Part &column : splitLength(image.width())) {
            @autoreleasepool {
                const QRect part(column.start, row.start, column.end - column.start, row.end - row.start);
                for (QrCode &code : findQrCodesInPart(image.copy(part))) {
                    code.area.translate(part.topLeft());
                    const QPoint center = code.area.center();
                    if (center.x() >= column.from && center.x() < column.to && center.y() >= row.from
                        && center.y() < row.to)
                        codes.append(code);
                }
            }
        }
    }
    return codes;
}

} // namespace stasis::platform
