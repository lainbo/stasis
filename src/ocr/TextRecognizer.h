#pragma once

#include <QString>

class QImage;

namespace stasis::ocr {

// 识别图片里的文字，不联网。同一行的文字用空格隔开，行按从上到下的顺序，没有文字时返回空字符串。
// 可能需要几秒，不要在主线程调用。
QString recognizeText(const QImage &image);

} // namespace stasis::ocr
