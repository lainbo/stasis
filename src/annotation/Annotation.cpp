#include "annotation/Annotation.h"

#include <QLineF>

#include <algorithm>

namespace stasis::annotation {

namespace {

// 起点和终点相距不到这么多逻辑像素时，当作误点，不留下标注。
constexpr qreal kMinLength = 3;

} // namespace

bool TwoPointAnnotation::isEmpty() const
{
    return QLineF(m_start, m_end).length() < kMinLength;
}

void TwoPointAnnotation::translate(const QPointF &offset)
{
    m_start += offset;
    m_end += offset;
}

qreal TwoPointAnnotation::distanceToLine(const QPointF &pos) const
{
    const QPointF line = m_end - m_start;
    const qreal lengthSquared = QPointF::dotProduct(line, line);
    // 垂足在连线上的位置，0 是起点，1 是终点；落在两端之外时取最近的端点。
    const qreal ratio = lengthSquared > 0
        ? std::clamp(QPointF::dotProduct(pos - m_start, line) / lengthSquared, 0.0, 1.0)
        : 0;
    return QLineF(pos, m_start + line * ratio).length();
}

QRectF TwoPointAnnotation::pointsRect(qreal margin) const
{
    return QRectF(m_start, m_end).normalized().adjusted(-margin, -margin, margin, margin);
}

} // namespace stasis::annotation
