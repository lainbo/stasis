#pragma once

#include <QList>
#include <QRect>
#include <QString>

class QImage;

namespace stasis::ocr {

struct QrCode {
    // 在图片里的范围，单位是图片的像素。
    QRect area;
    // 内容不是文字时为空。
    QString text;
};

// 找出 image 里的二维码，不联网。可以在任何线程调用。
QList<QrCode> findQrCodes(const QImage &image);

} // namespace stasis::ocr
