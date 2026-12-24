#pragma once

#include "annotation/Annotation.h"

#include <optional>

namespace stasis::annotation {

// 用 painter 现在的画笔画一条折线。绘图引擎一次画几千个点很慢，分成小段画快得多。
void paintLongLine(QPainter &painter, const QPolygonF &line);

// 画笔：跟着鼠标画出的平滑的线。按住 Shift 时画直线，方向没有限制，一笔里可以有好几段。
class PenAnnotation : public Annotation {
public:
    PenAnnotation(const Style &style, const QPointF &start)
        : Annotation(style)
        , m_points{start, start}
    {
    }

    std::unique_ptr<Annotation> clone() const override { return std::make_unique<PenAnnotation>(*this); }
    bool equals(const Annotation &other) const override;

    void dragTo(const QPointF &pos, bool constrained) override;
    bool isEmpty() const override;
    QPolygonF skeleton() const override;
    // 画完以后形状不能改，没有手柄。
    QList<Handle> handles() const override { return {}; }
    void moveHandle(const Handle &, const QPointF &, const QPointF &, bool) override { Q_UNREACHABLE(); }
    void translate(const QPointF &offset) override { m_points.translate(offset); }
    bool contains(const QPointF &pos, qreal tolerance) const override;
    QRectF bounds() const override { return strokeRect(m_points); }
    QRectF changingBounds() const override;
    void paint(QPainter &painter, const QColorTransform &toTarget) const override;

private:
    // 由控制点 points 决定的线画出来的范围。
    QRectF strokeRect(const QPolygonF &points) const;

    // 二次 B 样条的控制点。线经过相邻两点的中点，在每个点附近平滑地拐弯。
    // 同一个点重复两次时，线正好经过它并在这里转折，两个转折之间是直线。起点也重复两次。
    QPolygonF m_points;
    // 按住 Shift 时，按下之前有多少个点。
    std::optional<qsizetype> m_fixedCount;
};

} // namespace stasis::annotation
