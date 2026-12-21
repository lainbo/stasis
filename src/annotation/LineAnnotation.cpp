#include "annotation/LineAnnotation.h"

#include <QColorTransform>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace stasis::annotation {

namespace {

// 抗锯齿会在边缘外多画一点，重绘范围再放宽这么多。
constexpr qreal kAntialiasMargin = 1;

// 渐细箭头在头部的粗细是设定粗细的倍数。线条平均下来变细了，放粗一些和等宽箭头看起来差不多。
constexpr qreal kTaperedWidthRatio = 1.25;

// 波浪线的波长和振幅随粗细变化，并留出下限，细线也看得出起伏。
qreal waveLength(int width)
{
    return width * 4 + 12;
}

qreal waveAmplitude(int width)
{
    return width / 2.0 + 2;
}

// 箭头头部的长度；头部的半宽是长度的一半。
qreal headLength(int width)
{
    return width * 3 + 6;
}

// 头部的四个顶点：尖端、一侧的翼、后缘的缺口、另一侧的翼。line 的长度不能是 0。
QPolygonF headPolygon(const QLineF &line, int width)
{
    // 箭头比头部还短时，头部按比例缩小。
    const qreal head = std::min(headLength(width), line.length());
    const QPointF direction = (line.p2() - line.p1()) / line.length();
    const QPointF wing = QPointF(-direction.y(), direction.x()) * (head / 2);
    const QPointF back = line.p2() - direction * head;
    return {line.p2(), back + wing, line.p2() - direction * (head / 2), back - wing};
}

QPainterPath wavePath(const QLineF &line, int width)
{
    const qreal length = line.length();
    const qreal wavelength = waveLength(width);
    const qreal amplitude = waveAmplitude(width);
    const auto offset = [&](qreal x) { return amplitude * std::sin(2 * std::numbers::pi * x / wavelength); };

    // 先沿 x 轴画，每个波长取 16 个点，连起来看是平滑的曲线；再转到直线的位置和方向。
    QPainterPath path;
    path.moveTo(0, 0);
    for (qreal x = wavelength / 16; x < length; x += wavelength / 16)
        path.lineTo(x, offset(x));
    path.lineTo(length, offset(length));

    QTransform transform;
    transform.translate(line.x1(), line.y1());
    transform.rotate(-line.angle());
    return transform.map(path);
}

} // namespace

qreal LineAnnotation::halfThickness() const
{
    const int width = style().width;
    return width / 2.0 + (style().variant == Wavy ? waveAmplitude(width) : 0);
}

bool LineAnnotation::contains(const QPointF &pos, qreal tolerance) const
{
    return distanceToLine(pos) <= halfThickness() + tolerance;
}

QRectF LineAnnotation::bounds() const
{
    return pointsRect(halfThickness() + kAntialiasMargin);
}

void LineAnnotation::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    const QLineF line(start(), end());
    painter.setPen(QPen(toTarget.map(style().color), style().width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    if (style().variant == Wavy)
        painter.drawPath(wavePath(line, style().width));
    else
        painter.drawLine(line);
}

void HighlighterAnnotation::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    painter.setCompositionMode(QPainter::CompositionMode_Multiply);
    LineAnnotation::paint(painter, toTarget);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

bool ArrowAnnotation::contains(const QPointF &pos, qreal tolerance) const
{
    if (distanceToLine(pos) <= style().width / 2.0 + tolerance)
        return true;
    // 粗箭头的头部比线条宽很多，单独判断。
    return !isEmpty() && headPolygon({start(), end()}, style().width).containsPoint(pos, Qt::WindingFill);
}

QRectF ArrowAnnotation::bounds() const
{
    // 头部的半宽比线条的一半宽，按头部算就能包住整个箭头。
    return pointsRect(headLength(style().width) / 2 + kAntialiasMargin);
}

void ArrowAnnotation::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    const QLineF line(start(), end());
    if (line.length() < 1)
        return;

    const int width = style().width;
    const QPolygonF head = headPolygon(line, width);
    // 线条接到头部后缘的缺口，被头部盖住。
    const QPointF notch = head[2];

    const QColor color = toTarget.map(style().color);
    painter.setBrush(color);
    if (style().variant == Tapered) {
        const QPointF normal = line.normalVector().unitVector().p2() - start();
        const QPointF halfWidth = normal * (width * kTaperedWidthRatio / 2);
        painter.setPen(Qt::NoPen);
        painter.drawPolygon(QPolygonF{start(), notch + halfWidth, notch - halfWidth});
    } else {
        painter.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(start(), notch);
    }
    painter.setPen(Qt::NoPen);
    painter.drawPolygon(head);
}

} // namespace stasis::annotation
