#pragma once

#include "annotation/Annotation.h"

#include <QPainterPath>
#include <QString>

#include <array>

namespace stasis::annotation {

// 序号的数字类型，Style::numbering 的取值。用户设置里存的就是这些数字，已有的不能改。
enum class Numbering { Arabic = 0, Roman = 1, LowerLetters = 2, UpperLetters = 3, Chinese = 4 };
inline constexpr std::array kNumberings{Numbering::Arabic, Numbering::Roman, Numbering::LowerLetters,
                                        Numbering::UpperLetters, Numbering::Chinese};

// 按 numbering 写出 number。罗马数字和字母没有 0，写成阿拉伯数字。
QString numberText(int number, Numbering numbering);

// 序号，点一下放置，正中在点的地方。Style::width 是字号，底色的大小跟着字号和内容变。
class NumberAnnotation : public Annotation {
public:
    // Style::variant 的取值。用户设置里存的就是这些数字，已有的不能改。
    enum Variant { Filled = 0, Ringed = 1, Outlined = 2, Plain = 3, Square = 4 };

    NumberAnnotation(const Style &style, const QPointF &center)
        : Annotation(style)
        , m_center(center)
    {
    }

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<NumberAnnotation>(*this); }
    bool equals(const Annotation &other) const override;

    // 数字由 AnnotationLayer 安排。
    int number() const { return m_number; }
    void setNumber(int number) { m_number = number; }

    void dragTo(const QPointF &pos, bool) override { m_center = pos; }
    bool isEmpty() const override { return false; }
    QPolygonF skeleton() const override;
    // 大小用滑杆调，没有手柄。
    QList<Handle> handles() const override { return {}; }
    void moveHandle(const Handle &, const QPointF &, const QPointF &, bool) override { Q_UNREACHABLE(); }
    void translate(const QPointF &offset) override { m_center += offset; }
    bool contains(const QPointF &pos, qreal tolerance) const override;
    QRectF bounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;

private:
    // 下面几个的坐标都以序号的正中为原点。
    QPainterPath glyphs() const;
    // 数字下面的底色，不包括双圈外面的一圈。只有数字的样式也按这个范围选中。
    QRectF badge() const;
    // 连同外面的一圈。
    QRectF outline() const;
    // 形状和底色一样，四周放宽 margin。
    QPainterPath badgePath(qreal margin) const;

    QPointF m_center;
    int m_number = 0;
};

} // namespace stasis::annotation
