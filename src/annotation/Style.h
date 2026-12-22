#pragma once

#include <QColor>

namespace stasis::annotation {

// 粗细的范围，单位是逻辑像素。
inline constexpr int kMinWidth = 1;
inline constexpr int kMaxWidth = 30;
inline constexpr int kMaxBrushWidth = 96;
// 普通马赛克的块边长，单位是逻辑像素。
inline constexpr int kMinBlockSize = 16;
inline constexpr int kMaxBlockSize = 64;
// 圆角半径的上限，单位是逻辑像素。
inline constexpr int kMaxCornerRadius = 999;
// 聚光灯四周遮罩的深浅，从 0 到这个值。0 是没有遮罩，最大是全黑。
inline constexpr int kMaxDimming = 100;

// 标注的样式。颜色和粗细各种标注通用；variant 是每种标注自己的样式序号，比如箭头的等宽和渐细。
struct Style {
    // 按 sRGB 理解，绘制时换算到目标的色彩空间。
    QColor color;
    int width = 0;
    int variant = 0;
    // 矩形的圆角半径。超过短边的一半时按一半画。
    int cornerRadius = 0;
    int blockSize = 32;

    bool operator==(const Style &) const = default;
};

} // namespace stasis::annotation
