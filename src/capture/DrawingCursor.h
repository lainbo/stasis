#pragma once

// 自己画的鼠标指针。它们是交给系统显示的图片，由系统移动，和普通指针一样跟手。

#include <QColor>
#include <QCursor>
#include <QPainter>

#include <optional>

namespace stasis {

// 画线条和涂抹时的鼠标指针：上下左右各有一条短线，中间的圆点和画出来的线条一样粗、颜色相同。

// 线条粗细是 width 时，图片的中心到四边的距离，单位是逻辑像素。鼠标的位置在图片正中间。
int drawingCursorRadius(int width);

// 以 painter 的原点为中心画出指针。dotColor 为空时只画短线。
void paintDrawingCursor(QPainter &painter, int width, const std::optional<QColor> &dotColor);

// 旋转标注时的鼠标指针：两端带箭头、弯成直角的线，拐角是圆弧，朝着 angle 的方向。
// angle 从 x 轴正方向顺时针计算，devicePixelRatio 是屏幕的缩放比例。
QCursor rotateCursor(qreal angle, qreal devicePixelRatio);

} // namespace stasis
