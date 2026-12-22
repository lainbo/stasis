#include "annotation/AnnotationLayer.h"

#include "annotation/Mosaic.h"
#include "annotation/ShapeAnnotation.h"
#include "annotation/TextAnnotation.h"

#include <QImage>
#include <QLineF>
#include <QPainter>

#include <algorithm>
#include <ranges>
#include <utility>

namespace stasis::annotation {

namespace {

// 鼠标离线条多近时算作点在标注上。
constexpr qreal kBodyTolerance = 6;
constexpr qreal kHandleRadius = 4.5;
// 鼠标离手柄中心多近时算作按在手柄上，比画出来的圆点大一些。
constexpr qreal kHandleGrabRadius = 9;

// item 不是聚光灯时返回空指针。
const SpotlightAnnotation *asSpotlight(const std::unique_ptr<Paintable> &item)
{
    return dynamic_cast<const SpotlightAnnotation *>(item.get());
}

// 比任何屏幕都大的范围，表示全部重绘。
constexpr QRectF kEverywhere(-1e5, -1e5, 2e5, 2e5);

// 标注连同骨架和手柄占用的范围。
QRectF paintedArea(const Annotation &item)
{
    constexpr qreal margin = kHandleRadius + 2;
    return item.bounds().adjusted(-margin, -margin, margin, margin);
}

} // namespace

std::optional<Handle> AnnotationLayer::handleAt(const QPointF &pos) const
{
    if (!m_selected)
        return std::nullopt;
    const auto distance = [&pos](const Handle &handle) { return QLineF(pos, handle.pos).length(); };
    QList<Handle> near = m_selected->handles();
    near.removeIf([&](const Handle &handle) {
        return distance(handle) > (handle.kind == Handle::Kind::Rotate ? kRotateRadius : kHandleGrabRadius);
    });
    if (near.isEmpty())
        return std::nullopt;
    // 几个手柄挨在一起时取最近的。旋转的范围和看得见的手柄重叠时，取看得见的。
    return *std::ranges::min_element(near, {}, [&](const Handle &handle) {
        return std::pair(handle.kind == Handle::Kind::Rotate, distance(handle));
    });
}

std::optional<Handle> AnnotationLayer::rotatingHandle() const
{
    if (m_drag != Drag::Handle || m_handle.kind != Handle::Kind::Rotate)
        return std::nullopt;
    const QList<Handle> handles = m_selected->handles();
    return *std::ranges::find_if(handles, [this](const Handle &handle) {
        return handle.kind == Handle::Kind::Rotate && handle.index == m_handle.index;
    });
}

QRectF AnnotationLayer::beginStroke(std::unique_ptr<MosaicStroke> stroke, const QPointF &pos)
{
    const QRectF before = deselect();
    m_stroke = stroke.get();
    m_items.push_back(std::move(stroke));
    m_drag = Drag::Stroke;
    m_lastPos = pos;
    return before | m_stroke->append(pos);
}

QRectF AnnotationLayer::begin(std::unique_ptr<Annotation> annotation, const QPointF &pos)
{
    const QRectF before = deselect();
    const bool wasMasked = hasMask();
    m_selected = annotation.get();
    const bool spotlight = dynamic_cast<SpotlightAnnotation *>(m_selected);
    m_items.insert(spotlight ? m_items.begin() : m_items.end(), std::move(annotation));
    m_drag = Drag::Draw;
    m_lastPos = pos;
    return wasMasked == hasMask() ? before | paintedArea(*m_selected) : kEverywhere;
}

QRectF AnnotationLayer::press(const QPointF &pos, const QRectF &visibleArea)
{
    m_lastPos = pos;
    if (const auto handle = handleAt(pos)) {
        m_drag = Drag::Handle;
        m_handle = *handle;
        // 旋转的角度按鼠标绕中心转过的角度计算，要用鼠标本来的位置。
        m_handleOffset = handle->kind == Handle::Kind::Rotate ? QPointF() : handle->pos - pos;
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
    if (m_stroke) {
        m_lastPos = pos;
        return m_stroke->append(pos);
    }
    const QRectF before = paintedArea(*m_selected);
    if (m_drag == Drag::Draw)
        m_selected->dragTo(pos, constrained);
    else if (m_drag == Drag::Handle)
        m_selected->moveHandle(m_handle, m_lastPos + m_handleOffset, pos + m_handleOffset, constrained);
    else
        m_selected->translate(pos - m_lastPos);
    m_lastPos = pos;
    return before | paintedArea(*m_selected);
}

QRectF AnnotationLayer::finish(const QRectF &visibleArea)
{
    if (m_stroke)
        return deselect();
    const bool drawn = std::exchange(m_drag, Drag::None) == Drag::Draw;
    if (drawn && m_selected->isEmpty())
        return removeSelected();
    const QRectF before = paintedArea(*m_selected);
    if (TextAnnotation *text = selectedText(); drawn && text)
        text->place(visibleArea);
    return before | paintedArea(*m_selected);
}

TextAnnotation *AnnotationLayer::selectedText() const
{
    return dynamic_cast<TextAnnotation *>(m_selected);
}

QRectF AnnotationLayer::layoutSelectedText(const QRectF &visibleArea)
{
    TextAnnotation *text = selectedText();
    const QRectF before = paintedArea(*text);
    text->layoutIn(visibleArea);
    return before | paintedArea(*text);
}

QRectF AnnotationLayer::deselect()
{
    const QRectF area = m_selected ? paintedArea(*m_selected) : QRectF();
    m_selected = nullptr;
    m_stroke = nullptr;
    m_drag = Drag::None;
    return area;
}

QRectF AnnotationLayer::setSelectedStyle(const Style &style, const QRectF &visibleArea)
{
    if (!m_selected)
        return {};
    const QRectF before = paintedArea(*m_selected);
    const Style old = m_selected->style();
    m_selected->setStyle(style);
    // 正在拖出的框还没有内容，松开鼠标时再摆放。
    if (selectedText() && m_drag != Drag::Draw
        && (style.width != old.width || style.fontFamily != old.fontFamily || style.outlineWidth != old.outlineWidth))
        return before | layoutSelectedText(visibleArea);
    return before | paintedArea(*m_selected);
}

QRectF AnnotationLayer::removeSelected()
{
    const Annotation *removed = m_selected;
    const QRectF area = deselect();
    const bool wasMasked = hasMask();
    std::erase_if(m_items, [removed](const auto &item) { return item.get() == removed; });
    return wasMasked == hasMask() ? area : kEverywhere;
}

void AnnotationLayer::clear()
{
    deselect();
    m_items.clear();
}

void AnnotationLayer::translate(const QPointF &offset)
{
    for (const auto &item : m_items)
        item->translate(offset);
}

void AnnotationLayer::paintMask(QPainter &painter, const QRectF &area, int dimming) const
{
    if (!hasMask())
        return;
    // 先在单独的图片里画好再盖上去：几个聚光灯重叠时，重叠的地方也是亮的。
    const qreal scale = painter.deviceTransform().m11();
    QImage mask((area.size() * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    mask.setDevicePixelRatio(scale);
    mask.fill(QColor(0, 0, 0, dimming * 255 / kMaxDimming));
    QPainter maskPainter(&mask);
    maskPainter.setRenderHint(QPainter::Antialiasing);
    maskPainter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    maskPainter.translate(-area.topLeft());
    for (const auto &item : m_items) {
        if (const auto *spotlight = asSpotlight(item))
            maskPainter.fillPath(spotlight->litArea(), Qt::black);
    }
    maskPainter.end();
    painter.drawImage(area.topLeft(), mask);
}

bool AnnotationLayer::hasMask() const
{
    return std::ranges::any_of(m_items, asSpotlight);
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
    if (!m_selected || (m_drag == Drag::Draw && !selectedText()))
        return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1));
    painter.drawPolyline(m_selected->skeleton());
    painter.setPen(QPen(color, 1.5));
    for (const Handle &handle : m_selected->handles()) {
        if (handle.kind == Handle::Kind::Rotate)
            continue;
        painter.setBrush(Qt::white);
        painter.drawEllipse(handle.pos, kHandleRadius, kHandleRadius);
        // 调圆角的手柄中间多一个点，和调大小的区分开。
        if (handle.kind == Handle::Kind::CornerRadius) {
            painter.setBrush(color);
            painter.drawEllipse(handle.pos, 1, 1);
        }
    }
    painter.restore();
}

Annotation *AnnotationLayer::itemAt(const QPointF &pos, const QRectF &visibleArea) const
{
    const bool visible = visibleArea.contains(pos);
    const auto hit = [&](Annotation *item) {
        if (item->contains(pos, kBodyTolerance))
            return true;
        // 选中的文字看得见框，框里的空白也算。没选中时框是看不见的，只有文字算。
        if (item == m_selected && selectedText() && selectedText()->frameContains(pos, kBodyTolerance))
            return true;
        const auto *spotlight = dynamic_cast<const SpotlightAnnotation *>(item);
        return m_spotlightActive && spotlight && spotlight->litArea().contains(pos);
    };
    // 从最上层开始找。
    for (const auto &item : m_items | std::views::reverse) {
        auto *annotation = dynamic_cast<Annotation *>(item.get());
        if (annotation && (visible || annotation == m_selected) && hit(annotation))
            return annotation;
    }
    return nullptr;
}

} // namespace stasis::annotation
