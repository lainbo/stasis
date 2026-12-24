#pragma once

#include "annotation/Style.h"

#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QTransform>

#include <cmath>
#include <memory>

class QColorTransform;
class QPainter;

namespace stasis::annotation {

// 线条的长度、图形的宽或高不到这么多逻辑像素时，当作误点，不留下标注。
inline constexpr qreal kMinLength = 3;
// 抗锯齿会在边缘外多画一点，重绘范围再放宽这么多。
inline constexpr qreal kAntialiasMargin = 1;
// 按住 Rotate 手柄的范围是一个圆，半径是这么多逻辑像素。
inline constexpr qreal kRotateRadius = 12;

// pos 到 start 和 end 之间线段的距离。
qreal distanceToSegment(const QPointF &pos, const QPointF &start, const QPointF &end);

// 选中的标注上可以拖动的手柄。
struct Handle {
    enum class Kind {
        // 线条的端点。
        Endpoint,
        // 改变图形的宽和高。
        Resize,
        // 旋转图形。看不见，鼠标移到这里时指针会变。
        Rotate,
        // 改变矩形的圆角。
        CornerRadius,
    };
    Kind kind;
    QPointF pos;
    // 第几个端点，或者哪个角、哪条边的 Resize 和 Rotate 手柄。
    int index = 0;
    // Resize 和 Rotate 手柄从图形中心朝外的方向，从 x 轴正方向顺时针计算的角度。
    qreal angle = 0;
};

// 按绘制顺序保存的内容，包括不可编辑的笔迹。
class Paintable {
public:
    virtual ~Paintable() = default;
    // toTarget 把 sRGB 颜色换算到 painter 目标的色彩空间。
    virtual void paint(QPainter &painter, const QColorTransform &toTarget) const = 0;
    virtual void translate(const QPointF &offset) = 0;

    // 从保存的坐标换算到现在的画面。画好以后画面翻转、旋转或缩放过，两者才不同。
    const QTransform &placement() const { return m_placement; }
    // 画面按 change 变了，跟着变。
    void transform(const QTransform &change) { m_placement *= change; }
    // 保存的一个单位，在现在的画面里有多长。
    qreal zoom() const { return std::sqrt(std::abs(m_placement.determinant())); }

private:
    QTransform m_placement;
};

// 一个标注对象，保存重画它所需的全部数据。坐标是画它的时候画面的逻辑像素，用 placement() 换算到现在的画面。
class Annotation : public Paintable {
public:
    explicit Annotation(const Style &style)
        : m_style(style)
    {
    }

    // 复制一份，之后各改各的。
    virtual std::unique_ptr<Annotation> clone() const = 0;
    // 种类、样式、位置和内容都一样。
    virtual bool equals(const Annotation &other) const;

    const Style &style() const { return m_style; }
    void setStyle(const Style &style) { m_style = style; }

    // 画这个标注时鼠标拖到了 pos。constrained 表示按住了 Shift，怎样约束由每种标注决定。
    virtual void dragTo(const QPointF &pos, bool constrained) = 0;
    // 太小、看不出来的标注，松开鼠标后丢弃。
    virtual bool isEmpty() const = 0;

    // 选中后显示的骨架，是一条折线。
    virtual QPolygonF skeleton() const = 0;
    virtual QList<Handle> handles() const = 0;
    // 把 handles() 里的 handle 从 from 拖到 to。constrained 和 dragTo() 的一样。
    virtual void moveHandle(const Handle &handle, const QPointF &from, const QPointF &to, bool constrained) = 0;
    // pos 是否在画出来的内容上，或者离它不超过 tolerance。
    virtual bool contains(const QPointF &pos, qreal tolerance) const = 0;

    // 绘制时涉及的范围，用来计算重绘区域。
    virtual QRectF bounds() const = 0;
    // 正在画的时候，dragTo() 前后各取一次，合起来包含所有变了的地方。
    virtual QRectF changingBounds() const { return bounds(); }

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

    bool equals(const Annotation &other) const override;

    QPointF start() const { return m_start; }
    QPointF end() const { return m_end; }

    void dragTo(const QPointF &pos, bool constrained) override { moveEndpoint(1, pos, constrained); }
    bool isEmpty() const override;

    QPolygonF skeleton() const override { return {m_start, m_end}; }
    // 依次是起点和终点。
    QList<Handle> handles() const override;
    void moveHandle(const Handle &handle, const QPointF &from, const QPointF &to, bool constrained) override;
    void translate(const QPointF &offset) override;

protected:
    // pos 到起点和终点之间连线的距离。
    qreal distanceToLine(const QPointF &pos) const { return distanceToSegment(pos, m_start, m_end); }
    // 包含起点和终点的矩形，四周各放宽 margin。
    QRectF pointsRect(qreal margin) const;

private:
    void moveEndpoint(int index, const QPointF &pos, bool constrained);

    QPointF m_start;
    QPointF m_end;
};

} // namespace stasis::annotation
