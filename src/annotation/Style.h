#pragma once

#include <QColor>
#include <QString>

namespace stasis::annotation {

// 粗细的范围，单位是逻辑像素。
inline constexpr int kMinWidth = 1;
inline constexpr int kMaxWidth = 30;
inline constexpr int kMaxBrushWidth = 96;
// 文字和序号的字号的范围，单位是逻辑像素。
inline constexpr int kMinFontSize = 10;
inline constexpr int kMaxFontSize = 96;
// 文字描边露在字外面的宽度，单位是逻辑像素。
inline constexpr int kMinOutlineWidth = 1;
inline constexpr int kMaxOutlineWidth = 10;
// 普通马赛克的块边长，单位是逻辑像素。
inline constexpr int kMinBlockSize = 16;
inline constexpr int kMaxBlockSize = 64;
// 圆角半径的上限，单位是逻辑像素。
inline constexpr int kMaxCornerRadius = 999;
// 聚光灯四周遮罩的深浅，从 0 到这个值。0 是没有遮罩，最大是全黑。
inline constexpr int kMaxDimming = 100;

// 序号能从多大的数字开始。
inline constexpr int kMaxStartNumber = 999;

// 标注的样式。颜色和粗细各种标注通用；variant 是每种标注自己的样式序号，比如箭头的等宽和渐细。
struct Style {
    // 按 sRGB 理解，绘制时换算到目标的色彩空间。
    QColor color;
    // 文字和序号的字号也存在这里。
    int width = 0;
    int variant = 0;
    // 矩形的圆角半径。超过短边的一半时按一半画。
    int cornerRadius = 0;
    int blockSize = 32;
    // 文字的字体，空的表示系统默认字体。
    QString fontFamily = {};
    // 文字的描边。
    int outlineWidth = 2;
    QColor outlineColor = Qt::white;
    // 序号的数字类型，见 Numbering。
    int numbering = 0;

    bool operator==(const Style &) const = default;
};

} // namespace stasis::annotation
