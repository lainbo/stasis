#include "annotation/Annotation.h"

#include <QLineF>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <typeinfo>

namespace stasis::annotation {

namespace {

// 从 origin 到 pos 的方向取最近的 45° 的倍数，返回 pos 在这个方向上的垂足。
QPointF snapTo45Degrees(const QPointF &origin, const QPointF &pos)
{
    // 和水平或垂直方向的夹角小于 22.5° 时取水平或垂直，否则取对角线。
    constexpr qreal kTan22_5 = std::numbers::sqrt2 - 1;
    const QPointF offset = pos - origin;
    const qreal dx = std::abs(offset.x());
    const qreal dy = std::abs(offset.y());
    if (dy < dx * kTan22_5)
        return {pos.x(), origin.y()};
    if (dx < dy * kTan22_5)
        return {origin.x(), pos.y()};
    const qreal side = (dx + dy) / 2;
    return origin + QPointF(std::copysign(side, offset.x()), std::copysign(side, offset.y()));
}

} // namespace

qreal distanceToSegment(const QPointF &pos, const QPointF &start, const QPointF &end)
{
    const QPointF line = end - start;
    const qreal lengthSquared = QPointF::dotProduct(line, line);
    // 垂足在线段上的位置，0 是起点，1 是终点；落在两端之外时取最近的端点。
    const qreal ratio =
        lengthSquared > 0 ? std::clamp(QPointF::dotProduct(pos - start, line) / lengthSquared, 0.0, 1.0) : 0;
    return QLineF(pos, start + line * ratio).length();
}

bool Annotation::equals(const Annotation &other) const
{
    return typeid(*this) == typeid(other) && m_style == other.m_style;
}

bool TwoPointAnnotation::equals(const Annotation &other) const
{
    if (!Annotation::equals(other))
        return false;
    const auto &line = static_cast<const TwoPointAnnotation &>(other);
    return m_start == line.m_start && m_end == line.m_end;
}

bool TwoPointAnnotation::isEmpty() const
{
    return QLineF(m_start, m_end).length() < kMinLength;
}

QList<Handle> TwoPointAnnotation::handles() const
{
    return {{.kind = Handle::Kind::Endpoint, .pos = m_start, .index = 0},
            {.kind = Handle::Kind::Endpoint, .pos = m_end, .index = 1}};
}

void TwoPointAnnotation::moveHandle(const Handle &handle, const QPointF &, const QPointF &to, bool constrained)
{
    moveEndpoint(handle.index, to, constrained);
}

void TwoPointAnnotation::moveEndpoint(int index, const QPointF &pos, bool constrained)
{
    QPointF &moved = index == 0 ? m_start : m_end;
    const QPointF &fixed = index == 0 ? m_end : m_start;
    moved = constrained ? snapTo45Degrees(fixed, pos) : pos;
}

void TwoPointAnnotation::translate(const QPointF &offset)
{
    m_start += offset;
    m_end += offset;
}

QRectF TwoPointAnnotation::pointsRect(qreal margin) const
{
    return QRectF(m_start, m_end).normalized().adjusted(-margin, -margin, margin, margin);
}

} // namespace stasis::annotation
