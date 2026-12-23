#include "annotation/ShapeAnnotation.h"

#include <QColorTransform>
#include <QPainter>
#include <QPainterPathStroker>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace stasis::annotation {

namespace {

// Resize 和 Rotate 手柄在方框的哪个角或哪条边上，下标就是 Handle::index。取值见 ShapeAnnotation::handleSide()。
constexpr std::array<QPoint, 8> kDirections{{{1, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
// 画新图形时鼠标拖动的是右下角。
constexpr int kDrawnCorner = 0;

// 下面三个是屏幕上看到的长度。
// 长边不到这么多逻辑像素时不显示四边的手柄，否则边上全是手柄，没有地方可以按住移动整个图形。
constexpr qreal kMinLengthForEdgeHandles = 48;

// 短边不到这么多逻辑像素时放不下调圆角的手柄。
constexpr qreal kMinLengthForRadiusHandles = 40;
// 圆角半径是 0 时，调圆角的手柄离两条边的距离，留出这段距离才不会和角上的手柄重叠。
constexpr qreal kRadiusHandleInset = 12;

constexpr qreal kSpotlightCornerRadius = 14;

bool isCorner(const QPoint &direction)
{
    return direction.x() != 0 && direction.y() != 0;
}

QPointF scaled(const QPointF &point, qreal x, qreal y)
{
    return {point.x() * x, point.y() * y};
}

} // namespace

bool ShapeAnnotation::equals(const Annotation &other) const
{
    if (!Annotation::equals(other))
        return false;
    const auto &shape = static_cast<const ShapeAnnotation &>(other);
    return m_center == shape.m_center && m_extent == shape.m_extent && m_rotation == shape.m_rotation;
}

void ShapeAnnotation::dragTo(const QPointF &pos, bool constrained)
{
    resize(kDrawnCorner, pos, constrained);
}

bool ShapeAnnotation::isEmpty() const
{
    return std::min(box().width(), box().height()) < kMinLength;
}

QPolygonF ShapeAnnotation::skeleton() const
{
    return toCanvas().map(QPolygonF(box()));
}

QList<Handle> ShapeAnnotation::handles() const
{
    const QTransform transform = toCanvas();
    const bool hasEdgeHandles = std::max(box().width(), box().height()) * zoom() >= kMinLengthForEdgeHandles;
    QList<Handle> handles;
    for (int index = 0; index < int(kDirections.size()); ++index) {
        const QPoint direction = kDirections[index];
        if (!isCorner(direction) && !hasEdgeHandles)
            continue;
        const QPointF pos = scaled(m_extent / 2, direction.x(), direction.y());
        const QPointF outward = scaled(direction, std::copysign(1.0, m_extent.x()), std::copysign(1.0, m_extent.y()));
        const qreal angle = qRadiansToDegrees(std::atan2(outward.y(), outward.x())) + m_rotation;
        handles.append({.kind = Handle::Kind::Resize, .pos = transform.map(pos), .index = index, .angle = angle});
        // 旋转的范围在角的外侧，边缘正好经过这个角，不占用图形里面的地方。
        if (isCorner(direction)) {
            const QPointF outside = pos + outward * (kRotateRadius / zoom() / std::numbers::sqrt2);
            handles.append(
                {.kind = Handle::Kind::Rotate, .pos = transform.map(outside), .index = index, .angle = angle});
        }
    }
    return handles;
}

void ShapeAnnotation::moveHandle(const Handle &handle, const QPointF &from, const QPointF &to, bool constrained)
{
    if (handle.kind == Handle::Kind::Resize) {
        resize(handle.index, to, constrained);
        return;
    }
    const auto angleOf = [this](const QPointF &pos) {
        const QPointF offset = pos - m_center;
        return qRadiansToDegrees(std::atan2(offset.y(), offset.x()));
    };
    m_rotation += angleOf(to) - angleOf(from);
}

// 把第 index 个 Resize 手柄移到 pos，它对面的角或边不动。constrained 只对角上的手柄起作用。
void ShapeAnnotation::resize(int index, const QPointF &pos, bool constrained)
{
    const QPoint direction = kDirections[index];
    const QTransform rotation = QTransform().rotate(m_rotation);
    const QPointF fixed = m_center - rotation.map(scaled(m_extent / 2, direction.x(), direction.y()));

    // 从不动的角或边到手柄的距离，沿方框自己的横向和纵向计算。
    const QPointF distance = rotation.inverted().map(pos - fixed);
    QPointF moved = scaled(distance, std::abs(direction.x()), std::abs(direction.y()));
    if (constrained && isCorner(direction)) {
        const qreal side = std::max(std::abs(moved.x()), std::abs(moved.y()));
        moved = {std::copysign(side, moved.x()), std::copysign(side, moved.y())};
    }
    m_center = fixed + rotation.map(moved / 2);
    if (direction.x() != 0)
        m_extent.setX(moved.x() * direction.x());
    if (direction.y() != 0)
        m_extent.setY(moved.y() * direction.y());
}

bool ShapeAnnotation::contains(const QPointF &pos, qreal tolerance) const
{
    const QPointF local = toCanvas().inverted().map(pos);
    const QPointF margin(tolerance, tolerance);
    return area().intersects(QRectF(local - margin, local + margin));
}

QRectF ShapeAnnotation::bounds() const
{
    return toCanvas().mapRect(box()).adjusted(-kAntialiasMargin, -kAntialiasMargin, kAntialiasMargin, kAntialiasMargin);
}

void ShapeAnnotation::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(toTarget.map(style().color));
    painter.drawPath(toCanvas().map(area()));
}

QRectF ShapeAnnotation::box() const
{
    return QRectF(-m_extent / 2, m_extent / 2).normalized();
}

QTransform ShapeAnnotation::toCanvas() const
{
    return QTransform::fromTranslate(m_center.x(), m_center.y()).rotate(m_rotation);
}

void ShapeAnnotation::setBox(const QRectF &rect)
{
    m_center = rect.center();
    m_extent = {rect.width(), rect.height()};
}

QPoint ShapeAnnotation::handleSide(int index)
{
    return kDirections[index];
}

bool ShapeAnnotation::isHollow() const
{
    return style().variant == Outlined && style().width * 2 < std::min(box().width(), box().height());
}

QList<Handle> RectangleAnnotation::handles() const
{
    QList<Handle> handles = ShapeAnnotation::handles();
    const qreal maxRadius = maxCornerRadius();
    if (maxRadius * 2 * zoom() < kMinLengthForRadiusHandles)
        return handles;
    // 半径从 0 到最大时，手柄从角的内侧均匀地移到离两条边都是最大半径的位置。
    const qreal minInset = kRadiusHandleInset / zoom();
    const qreal inset = minInset + cornerRadius() * (1 - minInset / maxRadius);
    const QTransform transform = toCanvas();
    const QPolygonF corners(box().adjusted(inset, inset, -inset, -inset));
    // 多边形的最后一个点和第一个重合。
    for (const QPointF &corner : corners.first(4))
        handles.append({.kind = Handle::Kind::CornerRadius, .pos = transform.map(corner)});
    return handles;
}

void RectangleAnnotation::moveHandle(const Handle &handle, const QPointF &from, const QPointF &to, bool constrained)
{
    if (handle.kind != Handle::Kind::CornerRadius) {
        ShapeAnnotation::moveHandle(handle, from, to, constrained);
        return;
    }
    // 只看离最近两条边的距离，不管拖的是哪个角的手柄：几个手柄重合时，往哪个角拖都能改小。
    const QPointF local = toCanvas().inverted().map(to);
    const qreal inset = (box().right() - std::abs(local.x()) + box().bottom() - std::abs(local.y())) / 2;
    const qreal maxRadius = maxCornerRadius();
    const qreal minInset = kRadiusHandleInset / zoom();
    const qreal radius = (inset - minInset) / (1 - minInset / maxRadius);
    Style changed = style();
    changed.cornerRadius = qRound(std::clamp(radius, 0.0, maxRadius));
    setStyle(changed);
}

QPainterPath RectangleAnnotation::outerArea() const
{
    const qreal radius = cornerRadius();
    QPainterPath path;
    path.addRoundedRect(box(), radius, radius);
    return path;
}

QPainterPath RectangleAnnotation::area() const
{
    QPainterPath path = outerArea();
    if (isHollow()) {
        const qreal radius = cornerRadius();
        const qreal width = style().width;
        // 圆角处的线条和直边一样粗，内侧的半径要减去线条的粗细。
        const qreal innerRadius = std::max(radius - width, 0.0);
        path.addRoundedRect(box().adjusted(width, width, -width, -width), innerRadius, innerRadius);
    }
    return path;
}

qreal RectangleAnnotation::maxCornerRadius() const
{
    return std::min(box().width(), box().height()) / 2;
}

qreal RectangleAnnotation::cornerRadius() const
{
    return std::min<qreal>(style().cornerRadius, maxCornerRadius());
}

QPainterPath EllipseAnnotation::area() const
{
    QPainterPath path;
    if (!isHollow()) {
        path.addEllipse(box());
        return path;
    }
    // 两个椭圆相减得到的线条在扁的地方会变细，沿中线描边才处处一样粗。
    const qreal width = style().width;
    const qreal inset = width / 2;
    path.addEllipse(box().adjusted(inset, inset, -inset, -inset));
    QPainterPathStroker stroker;
    stroker.setWidth(width);
    // 默认精度的边缘误差在 Retina 屏幕上接近半个像素，线条会粗细不匀。
    stroker.setCurveThreshold(0.05);
    return stroker.createStroke(path);
}

bool SpotlightAnnotation::contains(const QPointF &pos, qreal tolerance) const
{
    const QPointF margin(tolerance, tolerance);
    return ShapeAnnotation::contains(pos, tolerance) && !litArea().contains(QRectF(pos - margin, pos + margin));
}

QPainterPath SpotlightAnnotation::area() const
{
    QPainterPath path;
    if (style().variant == Ellipse) {
        path.addEllipse(box());
    } else {
        const qreal radius = std::min({kSpotlightCornerRadius, box().width() / 2, box().height() / 2});
        path.addRoundedRect(box(), radius, radius);
    }
    return path;
}

} // namespace stasis::annotation
