#pragma once

#include <QColor>

namespace stasis::annotation {

// 粗细的范围，单位是逻辑像素。
inline constexpr int kMinWidth = 1;
inline constexpr int kMaxWidth = 30;

// 标注的样式。颜色和粗细各种标注通用；variant 是每种标注自己的样式序号，比如箭头的等宽和渐细。
struct Style {
    // 按 sRGB 理解，绘制时换算到目标的色彩空间。
    QColor color;
    int width = 0;
    int variant = 0;

    bool operator==(const Style &) const = default;
};

} // namespace stasis::annotation
