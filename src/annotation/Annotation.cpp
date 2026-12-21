#include "annotation/Annotation.h"

#include <QLineF>

namespace stasis::annotation {

namespace {

// 起点和终点相距不到这么多逻辑像素时，当作误点，不留下标注。
constexpr qreal kMinLength = 3;

} // namespace

bool TwoPointAnnotation::isEmpty() const
{
    return QLineF(m_start, m_end).length() < kMinLength;
}

QRectF TwoPointAnnotation::pointsRect(qreal margin) const
{
    return QRectF(m_start, m_end).normalized().adjusted(-margin, -margin, margin, margin);
}

} // namespace stasis::annotation
