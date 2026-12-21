#include "annotation/AnnotationLayer.h"

#include <QLineF>
#include <QPainter>

#include <algorithm>
#include <ranges>

namespace stasis::annotation {

namespace {

// 鼠标离线条多近时算作点在标注上。
constexpr qreal kBodyTolerance = 6;
constexpr qreal kHandleRadius = 4.5;
// 鼠标离端点中心多近时算作按在端点上，比画出来的圆点大一些。
constexpr qreal kHandleGrabRadius = 9;

// 标注连同骨架和端点占用的范围。
QRectF paintedArea(const Annotation &item)
{
    constexpr qreal margin = kHandleRadius + 2;
    return item.bounds().adjusted(-margin, -margin, margin, margin);
}

} // namespace

AnnotationLayer::Part AnnotationLayer::partAt(const QPointF &pos, const QRectF &visibleArea) const
{
    if (handleAt(pos))
        return Part::Handle;
    return itemAt(pos, visibleArea) ? Part::Body : Part::None;
}

QRectF AnnotationLayer::begin(std::unique_ptr<Annotation> annotation, const QPointF &pos)
{
    const QRectF before = deselect();
    m_selected = m_items.emplace_back(std::move(annotation)).get();
    m_drag = Drag::Draw;
    m_lastPos = pos;
    return before | paintedArea(*m_selected);
}

QRectF AnnotationLayer::press(const QPointF &pos, const QRectF &visibleArea)
{
    m_lastPos = pos;
    if (const auto handle = handleAt(pos)) {
        m_drag = Drag::Handle;
        m_handle = *handle;
        m_handleOffset = m_selected->handles()[m_handle] - pos;
        return {};
    }
    // 在选区外只能点中已选中的标注，所以要在取消选中之前找。
    Annotation *item = itemAt(pos, visibleArea);
    const QRectF before = deselect();
    m_drag = Drag::Body;
    m_selected = item;
    return before | paintedArea(*m_selected);
}

QRectF AnnotationLayer::dragTo(const QPointF &pos, bool constrained)
{
    const QRectF before = paintedArea(*m_selected);
    if (m_drag == Drag::Draw)
        m_selected->dragTo(pos, constrained);
    else if (m_drag == Drag::Handle)
        m_selected->moveHandle(m_handle, pos + m_handleOffset, constrained);
    else
        m_selected->translate(pos - m_lastPos);
    m_lastPos = pos;
    return before | paintedArea(*m_selected);
}

QRectF AnnotationLayer::finish()
{
    const bool discard = m_drag == Drag::Draw && m_selected->isEmpty();
    m_drag = Drag::None;
    return discard ? removeSelected() : paintedArea(*m_selected);
}

QRectF AnnotationLayer::deselect()
{
    const QRectF area = m_selected ? paintedArea(*m_selected) : QRectF();
    m_selected = nullptr;
    m_drag = Drag::None;
    return area;
}

QRectF AnnotationLayer::setSelectedStyle(const Style &style)
{
    if (!m_selected)
        return {};
    const QRectF before = paintedArea(*m_selected);
    m_selected->setStyle(style);
    return before | paintedArea(*m_selected);
}

QRectF AnnotationLayer::removeSelected()
{
    const Annotation *removed = m_selected;
    const QRectF area = deselect();
    std::erase_if(m_items, [removed](const auto &item) { return item.get() == removed; });
    return area;
}

void AnnotationLayer::clear()
{
    deselect();
    m_items.clear();
}

void AnnotationLayer::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    for (const auto &item : m_items)
        item->paint(painter, toTarget);
    painter.restore();
}

void AnnotationLayer::paintSkeleton(QPainter &painter, const QColor &color) const
{
    if (!m_selected || m_drag == Drag::Draw)
        return;
    const QList<QPointF> handles = m_selected->handles();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1));
    painter.drawPolyline(handles);
    painter.setPen(QPen(color, 1.5));
    painter.setBrush(Qt::white);
    for (const QPointF &handle : handles)
        painter.drawEllipse(handle, kHandleRadius, kHandleRadius);
    painter.restore();
}

std::optional<qsizetype> AnnotationLayer::handleAt(const QPointF &pos) const
{
    if (!m_selected)
        return std::nullopt;
    const QList<QPointF> handles = m_selected->handles();
    const auto distance = [&pos](const QPointF &handle) { return QLineF(pos, handle).length(); };
    // 标注很短时两个端点挨在一起，取近的那个。
    const auto nearest = std::ranges::min_element(handles, {}, distance);
    if (distance(*nearest) > kHandleGrabRadius)
        return std::nullopt;
    return nearest - handles.begin();
}

Annotation *AnnotationLayer::itemAt(const QPointF &pos, const QRectF &visibleArea) const
{
    const bool visible = visibleArea.contains(pos);
    // 后画的在上层，从最上层开始找。
    for (const auto &item : m_items | std::views::reverse) {
        if ((visible || item.get() == m_selected) && item->contains(pos, kBodyTolerance))
            return item.get();
    }
    return nullptr;
}

} // namespace stasis::annotation
