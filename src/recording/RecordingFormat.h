#pragma once

#include <QRect>
#include <QRectF>
#include <QSize>

namespace stasis::recording {

enum class Format {
    // H.264 视频和 AAC 声音，聊天软件里能直接播放。
    Mp4,
    // AV1 视频和 Opus 声音，清晰度相同时文件最小，要用浏览器或播放器打开。
    WebM,
    // 没有声音的动图。
    Gif,
};

struct FrameArea {
    // 实际录制的范围，单位是逻辑像素。
    QRectF area;
    // 画面的大小，单位是像素。
    QSize size;
};

int framesPerSecond(Format format);

// 录制 area 时画面有多大。scale 是屏幕的缩放比例。超过编码器能处理的大小时等比缩小。
// 画面的宽和高都是偶数，右边和下边因此可能少录一点，这样不用拉伸画面。
FrameArea frameArea(const QRect &area, qreal scale, Format format);

} // namespace stasis::recording
