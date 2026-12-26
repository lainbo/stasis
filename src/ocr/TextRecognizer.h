#pragma once

#include <QList>
#include <QRect>
#include <QString>

class QImage;

namespace stasis::ocr {

// 图片里的一段文字。同一行里隔得远的文字是不同的段。位置的单位都是图片的像素。
struct Segment {
    QRect box;
    QString text;
    // text 里每个字符的中心到 box 左边的距离。
    QList<int> centers;
    // 识别模型对每个字符的平均把握，从 0 到 1。照片里被当成文字的图案，把握通常很低。
    float confidence = 0;

    // 从第 from 个到第 to 个字符的范围，不包括第 to 个。
    QRect rangeBox(qsizetype from, qsizetype to) const;
};

// 识别图片里的文字，不联网。两个函数都可能需要几秒，不要在主线程调用。内存不够等原因识别不了时抛出异常。

// 返回每段文字的位置和内容，没有固定的顺序。
QList<Segment> recognizeSegments(const QImage &image);

// 同一行的文字用空格隔开，行按从上到下的顺序，没有文字时返回空字符串。
QString recognizeText(const QImage &image);

} // namespace stasis::ocr
