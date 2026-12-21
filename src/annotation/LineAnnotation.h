#pragma once

#include "annotation/Annotation.h"

namespace stasis::annotation {

// 直线。
class LineAnnotation : public TwoPointAnnotation {
public:
    // Style::variant 的取值。
    enum Variant { Straight, Wavy };

    using TwoPointAnnotation::TwoPointAnnotation;

    QRectF bounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;
};

// 箭头：线条加一个后缘带缺口的三角形头部，头部大小随粗细变化。
class ArrowAnnotation : public TwoPointAnnotation {
public:
    // Style::variant 的取值。Tapered 的线条从起点的一个尖逐渐变粗。
    enum Variant { Uniform, Tapered };

    using TwoPointAnnotation::TwoPointAnnotation;

    QRectF bounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;
};

} // namespace stasis::annotation
