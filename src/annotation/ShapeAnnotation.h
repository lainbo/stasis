#pragma once

#include "annotation/Annotation.h"

#include <QPainterPath>
#include <QTransform>

namespace stasis::annotation {

// 由一个方框决定位置和大小的图形，方框可以绕自己的中心旋转。画的时候按住 Shift，方框锁定为正方形。
// 空心图形的线条画在方框内侧，方框就是图形的外缘。线条粗到中间没有空隙时，看起来和实心一样。
class ShapeAnnotation : public Annotation {
public:
    // Style::variant 的取值。用户设置里存的就是这些数字，已有的不能改。
    enum Variant { Outlined = 0, Filled = 1 };

    ShapeAnnotation(const Style &style, const QPointF &start)
        : Annotation(style)
        , m_center(start)
    {
    }

    bool equals(const Annotation &other) const override;
    void dragTo(const QPointF &pos, bool constrained) override;
    bool isEmpty() const override;

    QPolygonF skeleton() const override;
    // 四角和四边的 Resize 手柄，以及四角外侧的 Rotate 手柄。
    QList<Handle> handles() const override;
    void moveHandle(const Handle &handle, const QPointF &from, const QPointF &to, bool constrained) override;
    void translate(const QPointF &offset) override { m_center += offset; }
    bool contains(const QPointF &pos, qreal tolerance) const override;
    QRectF bounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;

protected:
    // 方框旋转之前的样子，原点在中心。
    QRectF box() const;
    // 从 box() 的坐标换算到截图窗口的坐标。
    QTransform toCanvas() const;
    // 把方框放到 rect，坐标是截图窗口的逻辑像素。只用于没有旋转的图形。
    void setBox(const QRectF &rect);
    // 第 index 个 Resize 手柄在方框的哪个角或哪条边上：x 是 -1 表示左边，1 表示右边，y 是 -1 表示上边，1 表示下边，
    // 0 表示在这个方向的正中。
    static QPoint handleSide(int index);
    // 中间有没有空隙。
    bool isHollow() const;
    // 画出来的部分，坐标和 box() 一样。
    virtual QPainterPath area() const = 0;

private:
    void resize(int index, const QPointF &pos, bool constrained);

    QPointF m_center;
    // 从第一个角到对角的横向和纵向距离。拖过对边以后是负数，手柄的编号仍然对应原来的角和边。
    QPointF m_extent;
    // 顺时针旋转的角度。
    qreal m_rotation = 0;
};

// 矩形，四个角可以是圆角。
class RectangleAnnotation : public ShapeAnnotation {
public:
    using ShapeAnnotation::ShapeAnnotation;

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<RectangleAnnotation>(*this); }
    // 方框放得下时，四角内侧各多一个 CornerRadius 手柄。
    QList<Handle> handles() const override;
    void moveHandle(const Handle &handle, const QPointF &from, const QPointF &to, bool constrained) override;

protected:
    QPainterPath area() const override;

    QPainterPath outerArea() const;
    // 是 0 时四个角总是直角，也没有 CornerRadius 手柄。
    virtual qreal maxCornerRadius() const;

private:
    // 实际画出来的圆角半径。
    qreal cornerRadius() const;
};

// 椭圆和正圆。
class EllipseAnnotation : public ShapeAnnotation {
public:
    using ShapeAnnotation::ShapeAnnotation;

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<EllipseAnnotation>(*this); }

protected:
    QPainterPath area() const override;
};

// 聚光灯：方框里面保持明亮，选区里的其余地方盖上遮罩。所有聚光灯共用一层遮罩，由 AnnotationLayer 画。
class SpotlightAnnotation : public ShapeAnnotation {
public:
    // Style::variant 的取值。用户设置里存的就是这些数字，已有的不能改。
    enum Variant { Rectangle = 0, Ellipse = 1 };

    using ShapeAnnotation::ShapeAnnotation;

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<SpotlightAnnotation>(*this); }

    // 没有遮罩的范围，坐标是截图窗口的逻辑像素。
    QPainterPath litArea() const { return toCanvas().map(area()); }

    // 只有边缘算，亮的地方留给别的标注。
    bool contains(const QPointF &pos, qreal tolerance) const override;
    void paint(QPainter &, const QColorTransform &) const override { }

protected:
    QPainterPath area() const override;
};

} // namespace stasis::annotation
