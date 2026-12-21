#include "annotation/AnnotationLayer.h"

#include <QPainter>

namespace stasis::annotation {

QRectF AnnotationLayer::begin(std::unique_ptr<Annotation> annotation)
{
    m_current = m_items.emplace_back(std::move(annotation)).get();
    m_drawing = true;
    return m_current->bounds();
}

QRectF AnnotationLayer::dragTo(const QPointF &pos)
{
    Annotation &item = *m_items.back();
    const QRectF before = item.bounds();
    item.dragTo(pos);
    return before | item.bounds();
}

QRectF AnnotationLayer::finish()
{
    m_drawing = false;
    if (!m_items.back()->isEmpty())
        return {};
    const QRectF bounds = m_items.back()->bounds();
    m_items.pop_back();
    m_current = nullptr;
    return bounds;
}

QRectF AnnotationLayer::setCurrentWidth(int width)
{
    if (!m_current || m_current->style().width == width)
        return {};
    const QRectF before = m_current->bounds();
    Style style = m_current->style();
    style.width = width;
    m_current->setStyle(style);
    return before | m_current->bounds();
}

void AnnotationLayer::clear()
{
    m_items.clear();
    m_current = nullptr;
    m_drawing = false;
}

void AnnotationLayer::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    for (const auto &item : m_items)
        item->paint(painter, toTarget);
    painter.restore();
}

} // namespace stasis::annotation
