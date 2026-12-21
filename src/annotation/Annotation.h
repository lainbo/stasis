#pragma once

#include "annotation/Style.h"

#include <QList>
#include <QPointF>
#include <QRectF>

class QColorTransform;
class QPainter;

namespace stasis::annotation {

// 一个标注对象，保存重画它所需的全部数据。坐标是截图窗口的逻辑像素。
class Annotation {
public:
    explicit Annotation(const Style &style)
        : m_style(style)
    {
    }
    virtual ~Annotation() = default;

    const Style &style() const { return m_style; }
    void setStyle(const Style &style) { m_style = style; }

    // 画这个标注时鼠标拖到了 pos。constrained 表示按住了 Shift，怎样约束由每种标注决定。
    virtual void dragTo(const QPointF &pos, bool constrained) = 0;
    // 太小、看不出来的标注，松开鼠标后丢弃。
    virtual bool isEmpty() const = 0;

    // 选中后可以拖动的端点。
    virtual QList<QPointF> handles() const = 0;
    // 把 handles() 里第 index 个端点移到 pos。constrained 和 dragTo() 的一样。
    virtual void moveHandle(qsizetype index, const QPointF &pos, bool constrained) = 0;
    virtual void translate(const QPointF &offset) = 0;
    // pos 是否在画出来的线条上，或者离线条不超过 tolerance。
    virtual bool contains(const QPointF &pos, qreal tolerance) const = 0;

    // 绘制时涉及的范围，用来计算重绘区域。
    virtual QRectF bounds() const = 0;
    // toTarget 把 sRGB 颜色换算到 painter 目标的色彩空间。
    virtual void paint(QPainter &painter, const QColorTransform &toTarget) const = 0;

private:
    Style m_style;
};

// 由起点和终点决定的标注，比如直线和箭头。按住 Shift 时，方向锁定为 45° 的倍数。
class TwoPointAnnotation : public Annotation {
public:
    TwoPointAnnotation(const Style &style, const QPointF &start)
        : Annotation(style)
        , m_start(start)
        , m_end(start)
    {
    }

    QPointF start() const { return m_start; }
    QPointF end() const { return m_end; }

    void dragTo(const QPointF &pos, bool constrained) override { moveHandle(1, pos, constrained); }
    bool isEmpty() const override;

    // 依次是起点和终点。
    QList<QPointF> handles() const override { return {m_start, m_end}; }
    void moveHandle(qsizetype index, const QPointF &pos, bool constrained) override;
    void translate(const QPointF &offset) override;

protected:
    // pos 到起点和终点之间连线的距离。
    qreal distanceToLine(const QPointF &pos) const;
    // 包含起点和终点的矩形，四周各放宽 margin。
    QRectF pointsRect(qreal margin) const;

private:
    QPointF m_start;
    QPointF m_end;
};

} // namespace stasis::annotation
