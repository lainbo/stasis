#pragma once

#include "annotation/Annotation.h"

namespace stasis::annotation {

// 直线。
class LineAnnotation : public TwoPointAnnotation {
public:
    // Style::variant 的取值。用户设置里存的就是这些数字，已有的不能改。
    enum Variant { Straight = 0, Wavy = 1 };

    using TwoPointAnnotation::TwoPointAnnotation;

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<LineAnnotation>(*this); }
    bool contains(const QPointF &pos, qreal tolerance) const override;
    QRectF bounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;

private:
    // 线条边缘离起点和终点连线的最大距离，波浪线包括起伏。
    qreal halfThickness() const;
};

// 荧光笔：颜色和下面的画面相乘的直线，浅色背景被染色，深色文字保持清晰。
class HighlighterAnnotation : public LineAnnotation {
public:
    using LineAnnotation::LineAnnotation;

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<HighlighterAnnotation>(*this); }
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;
};

// 箭头：线条加一个后缘带缺口的三角形头部，头部大小随粗细变化。
class ArrowAnnotation : public TwoPointAnnotation {
public:
    // Style::variant 的取值，用户设置里存的就是这些数字，已有的不能改。Tapered 的线条从起点的一个尖逐渐变粗。
    enum Variant { Uniform = 0, Tapered = 1 };

    using TwoPointAnnotation::TwoPointAnnotation;

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<ArrowAnnotation>(*this); }
    bool contains(const QPointF &pos, qreal tolerance) const override;
    QRectF bounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;
};

} // namespace stasis::annotation
