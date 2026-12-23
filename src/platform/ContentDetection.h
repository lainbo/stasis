#pragma once

#include <QList>
#include <QRect>
#include <QString>

class QImage;

namespace stasis::platform {

// 一段文字里从第 from 个字符开始的 length 个字符。
struct TextRange {
    qsizetype from;
    qsizetype length;
};

struct QrCode {
    // 在图片里的范围，单位是图片的像素。
    QRect area;
    // 读不出文字时为空。
    QString text;
};

// 下面两个函数可以在任何线程调用。

// 找出 text 里的电话号码和地址。
QList<TextRange> findContacts(const QString &text);

// 找出 image 里的二维码。
QList<QrCode> findQrCodes(const QImage &image);

} // namespace stasis::platform
