#include "recording/RecordingFormat.h"

#include <QHash>

#include <algorithm>
#include <cmath>

namespace stasis::recording {

namespace {

struct FormatSpec {
    int framesPerSecond;
    // 按屏幕的逻辑像素录，不用 Retina 屏幕的全部像素。
    bool usesLogicalPixels;
    // 画面一边最多多少像素，和一共最多多少像素。
    int maxSide;
    int maxPixels;
};

const FormatSpec &specOf(Format format)
{
    static const QHash<Format, FormatSpec> specs{
        // H.264 5.1 级每秒 30 帧时的上限，手机和聊天软件都能播放。
        {Format::Mp4, {30, false, 4096, 3840 * 2160}},
        // 再大时 AV1 编码跟不上屏幕。
        {Format::WebM, {30, false, 4096, 2560 * 1440}},
        // GIF 压缩得很差，每帧的时间只能是 1/100 秒的整数倍。
        {Format::Gif, {12, true, 4096, 1024 * 1024}},
    };
    return *specs.constFind(format);
}

} // namespace

int framesPerSecond(Format format)
{
    return specOf(format).framesPerSecond;
}

FrameArea frameArea(const QRect &area, qreal scale, Format format)
{
    const FormatSpec &spec = specOf(format);
    const qreal wanted = spec.usesLogicalPixels ? 1 : scale;
    const qreal limit = std::min(qreal(spec.maxSide) / std::max(area.width(), area.height()),
                                 std::sqrt(qreal(spec.maxPixels) / (qreal(area.width()) * area.height())));
    const qreal used = std::min(wanted, limit);
    // 加上一点，避免 768 算成 767.9999 以后少掉 2 个像素。
    const auto toEven = [used](int length) { return std::max(int(length * used + 0.001) / 2 * 2, 2); };
    const QSize size(toEven(area.width()), toEven(area.height()));
    return {QRectF(area.topLeft(), QSizeF(size) / used), size};
}

} // namespace stasis::recording
