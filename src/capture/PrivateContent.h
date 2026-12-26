#pragma once

#include <QList>
#include <QRect>

class QImage;
class QRegularExpression;

namespace stasis {

// 图片里的文字和隐私信息，单位是图片的像素。
struct PrivateContent {
    // 每行文字的范围，同一行里隔得远的文字分开算。
    QList<QRect> lines;
    // lines 里确定是文字的，见 findTextLines()。
    QList<QRect> certainLines;
    // 手机号、邮箱、证件号、二维码等隐私信息的范围。
    QList<QRect> secrets;
};

// 找出 image 里的文字和隐私信息，不联网。符合 ownPatterns 的文字也算隐私信息。可能需要几秒，不要在主线程调用。
PrivateContent findPrivateContent(const QImage &image, const QList<QRegularExpression> &ownPatterns);

// image 里每行文字的范围，单位是图片的像素。照片里的图案有时会被认成一两个字，不算在内。
// 内存不够时当作没有文字。可能需要几秒，不要在主线程调用。
QList<QRect> findTextLines(const QImage &image);

} // namespace stasis
