#include "annotation/PenAnnotation.h"

#include <QColorTransform>
#include <QLineF>
#include <QPainter>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace stasis::annotation {

void paintLongLine(QPainter &painter, const QPolygonF &line)
{
    constexpr qsizetype pieceLength = 64;
    const qreal margin = painter.pen().widthF() / 2 + kAntialiasMargin;
    for (qsizetype i = 0; i + 1 < line.size(); i += pieceLength) {
        // 从上一段的终点开始。
        const QPolygonF piece = line.sliced(i, std::min(pieceLength + 1, line.size() - i));
        const QRectF area = piece.boundingRect().adjusted(-margin, -margin, margin, margin);
        if (!painter.hasClipping() || painter.clipBoundingRect().intersects(area))
            painter.drawPolyline(piece);
    }
}

bool PenAnnotation::equals(const Annotation &other) const
{
    return Annotation::equals(other) && m_points == static_cast<const PenAnnotation &>(other).m_points;
}

void PenAnnotation::dragTo(const QPointF &pos, bool constrained)
{
    if (!constrained) {
        m_fixedCount.reset();
        if (pos != m_points.last())
            m_points.append(pos);
        return;
    }
    // 一直按住 Shift 时，之前画好的不变，只有最后这段直线跟着鼠标变。
    if (!m_fixedCount)
        m_fixedCount = m_points.size();
    m_points.resize(*m_fixedCount);
    const QPointF start = m_points.last();
    if (pos != start)
        m_points << start << pos << pos;
}

bool PenAnnotation::isEmpty() const
{
    // 绕一圈会回到起点，所以看整笔的范围。
    const QRectF rect = m_points.boundingRect();
    return QLineF(rect.topLeft(), rect.bottomRight()).length() < kMinLength;
}

QPolygonF PenAnnotation::skeleton() const
{
    // 折线离曲线最多这么远，看不出折角。
    constexpr qreal tolerance = 0.05;
    QPolygonF line{m_points.first()};
    for (qsizetype i = 1; i < m_points.size(); ++i) {
        const QPointF start = line.last();
        const QPointF control = m_points[i];
        const QPointF end = i + 1 < m_points.size() ? (control + m_points[i + 1]) / 2 : control;
        // 控制点和一端重合时是直线。
        if (control != start && control != end) {
            // 曲线上的点是 start + 2t(control - start) + t²·bend，t 从 0 到 1。平均分成 n 段时，误差是 |bend| / 4n²。
            const QPointF bend = start - 2 * control + end;
            const int count = qCeil(std::sqrt(std::hypot(bend.x(), bend.y()) / 4 / tolerance));
            for (int step = 1; step < count; ++step) {
                const qreal t = qreal(step) / count;
                line.append(start + 2 * t * (control - start) + t * t * bend);
            }
        }
        line.append(end);
    }
    return line;
}

bool PenAnnotation::contains(const QPointF &pos, qreal tolerance) const
{
    const QPolygonF line = skeleton();
    const auto isNear = [&, reach = style().width / 2.0 + tolerance](const QPointF &start, const QPointF &end) {
        return distanceToSegment(pos, start, end) <= reach;
    };
    return std::ranges::adjacent_find(line, isNear) != line.end();
}

QRectF PenAnnotation::changingBounds() const
{
    // 增加或去掉一个点，只影响它和前面两个点之间的线。
    return strokeRect(m_points.last(std::min<qsizetype>(3, m_points.size())));
}

QRectF PenAnnotation::strokeRect(const QPolygonF &points) const
{
    const qreal margin = style().width / 2.0 + kAntialiasMargin;
    return points.boundingRect().adjusted(-margin, -margin, margin, margin);
}

void PenAnnotation::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    painter.setPen(QPen(toTarget.map(style().color), style().width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    paintLongLine(painter, skeleton());
}

} // namespace stasis::annotation
