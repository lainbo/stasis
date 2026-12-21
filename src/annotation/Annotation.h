#pragma once

#include "annotation/Style.h"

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

    // 画这个标注时鼠标拖到了 pos。
    virtual void dragTo(const QPointF &pos) = 0;
    // 太小、看不出来的标注，松开鼠标后丢弃。
    virtual bool isEmpty() const = 0;
    // 绘制时涉及的范围，用来计算重绘区域。
    virtual QRectF bounds() const = 0;
    // toTarget 把 sRGB 颜色换算到 painter 目标的色彩空间。
    virtual void paint(QPainter &painter, const QColorTransform &toTarget) const = 0;

private:
    Style m_style;
};

// 由起点和终点决定的标注，比如直线和箭头。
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

    void dragTo(const QPointF &pos) override { m_end = pos; }
    bool isEmpty() const override;

protected:
    // 包含起点和终点的矩形，四周各放宽 margin。
    QRectF pointsRect(qreal margin) const;

private:
    QPointF m_start;
    QPointF m_end;
};

} // namespace stasis::annotation
