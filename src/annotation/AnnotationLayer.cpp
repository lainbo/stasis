#include "annotation/AnnotationLayer.h"

#include "annotation/Mosaic.h"
#include "annotation/NumberAnnotation.h"
#include "annotation/PenAnnotation.h"
#include "annotation/ShapeAnnotation.h"
#include "annotation/TextAnnotation.h"

#include <QImage>
#include <QLineF>
#include <QPainter>
#include <QPainterPathStroker>
#include <QtMath>

#include <algorithm>
#include <cmath>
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
const SpotlightAnnotation *asSpotlight(const std::shared_ptr<Paintable> &item)
{
    return dynamic_cast<const SpotlightAnnotation *>(item.get());
}

// 比任何屏幕都大的范围，表示全部重绘。
constexpr QRectF kEverywhere(-1e5, -1e5, 2e5, 2e5);

// item 的 bounds 范围在画面里占用的地方，包括骨架和手柄。
QRectF paintedArea(const Annotation &item, const QRectF &bounds)
{
    constexpr qreal margin = kHandleRadius + 2;
    return item.placement().mapRect(bounds).adjusted(-margin, -margin, margin, margin);
}

QRectF paintedArea(const Annotation &item)
{
    return paintedArea(item, item.bounds());
}

// 换算到 item 保存的坐标。
QPointF toItem(const Paintable &item, const QPointF &pos)
{
    return item.placement().inverted().map(pos);
}

QRectF toItem(const Paintable &item, const QRectF &area)
{
    return item.placement().inverted().mapRect(area);
}

// item 的手柄在现在画面里的位置和方向。
QList<Handle> placedHandles(const Annotation &item)
{
    QList<Handle> handles = item.handles();
    for (Handle &handle : handles) {
        const qreal angle = qDegreesToRadians(handle.angle);
        const QLineF outward =
            item.placement().map(QLineF(handle.pos, handle.pos + QPointF(std::cos(angle), std::sin(angle))));
        handle.pos = outward.p1();
        handle.angle = qRadiansToDegrees(std::atan2(outward.dy(), outward.dx()));
    }
    return handles;
}

// 按在离 handle 多近的地方算按住了它。
qreal grabRadius(const Handle &handle)
{
    return handle.kind == Handle::Kind::Rotate ? kRotateRadius : kHandleGrabRadius;
}

} // namespace

std::optional<Handle> AnnotationLayer::handleAt(const QPointF &pos) const
{
    if (!m_selected)
        return std::nullopt;
    const auto distance = [&pos](const Handle &handle) { return QLineF(pos, handle.pos).length(); };
    QList<Handle> near = placedHandles(*m_selected);
    near.removeIf([&](const Handle &handle) { return distance(handle) > grabRadius(handle); });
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
    const QList<Handle> handles = placedHandles(*m_selected);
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
    if (auto *number = dynamic_cast<NumberAnnotation *>(m_selected))
        number->setNumber(m_nextNumber++);
    const bool spotlight = dynamic_cast<SpotlightAnnotation *>(m_selected);
    m_items.insert(spotlight ? m_items.begin() : m_items.end(), std::move(annotation));
    m_drag = Drag::Draw;
    m_lastPos = pos;
    return wasMasked == hasMask() ? before | paintedArea(*m_selected) : kEverywhere;
}

QRectF AnnotationLayer::add(std::unique_ptr<Annotation> annotation)
{
    const QRectF area = paintedArea(*annotation);
    m_items.push_back(std::move(annotation));
    return area;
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
    // 接下来可能要修改它，和记下的步骤共用时换成单独的一份。
    if (auto &owner = *std::ranges::find(m_items, item, &std::shared_ptr<Paintable>::get); owner.use_count() > 1) {
        std::shared_ptr<Annotation> copy = item->clone();
        item = copy.get();
        owner = std::move(copy);
    }
    m_selected = item;
    return before | paintedArea(*m_selected);
}

QRectF AnnotationLayer::dragTo(const QPointF &pos, bool constrained)
{
    if (m_stroke) {
        m_lastPos = pos;
        return m_stroke->append(pos);
    }
    const auto changingArea = [this] {
        return paintedArea(*m_selected, m_drag == Drag::Draw ? m_selected->changingBounds() : m_selected->bounds());
    };
    const QRectF before = changingArea();
    const auto local = [this](const QPointF &point) { return toItem(*m_selected, point); };
    if (m_drag == Drag::Draw)
        m_selected->dragTo(pos, constrained);
    else if (m_drag == Drag::Handle)
        m_selected->moveHandle(m_handle, local(m_lastPos + m_handleOffset), local(pos + m_handleOffset), constrained);
    else
        m_selected->translate(local(pos) - local(m_lastPos));
    m_lastPos = pos;
    return before | changingArea();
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
    text->layoutIn(toItem(*text, visibleArea));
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
    QRectF area = deselect();
    if (const auto *number = dynamic_cast<const NumberAnnotation *>(removed))
        area |= closeNumberGap(*number);
    const bool wasMasked = hasMask();
    std::erase_if(m_items, [removed](const auto &item) { return item.get() == removed; });
    return wasMasked == hasMask() ? area : kEverywhere;
}

QRectF AnnotationLayer::closeNumberGap(const NumberAnnotation &removed)
{
    QRectF area;
    int following = removed.number() + 1;
    const auto position = std::ranges::find(m_items, &removed, &std::shared_ptr<Paintable>::get);
    for (auto &item : std::ranges::subrange(position + 1, m_items.end())) {
        const auto *number = dynamic_cast<const NumberAnnotation *>(item.get());
        if (!number)
            continue;
        if (number->number() != following)
            return area;
        // 原来的和记下的步骤共用，换成单独的一份再改。
        auto changed = std::make_shared<NumberAnnotation>(*number);
        changed->setNumber(following - 1);
        area |= paintedArea(*number) | paintedArea(*changed);
        item = std::move(changed);
        ++following;
    }
    if (m_nextNumber == following)
        --m_nextNumber;
    return area;
}

void AnnotationLayer::setNextNumber(int number)
{
    if (number == m_nextNumber)
        return;
    m_nextNumber = number;
    m_history[m_current].nextNumber = number;
}

void AnnotationLayer::clear()
{
    deselect();
    m_items.clear();
    m_history.resize(1);
    m_history.front().nextNumber = m_nextNumber;
    m_current = 0;
    m_textLines.clear();
    m_canvasVersion = newVersion();
}

void AnnotationLayer::replaceWith(const AnnotationLayer &other)
{
    *this = other;
    m_canvasVersion = newVersion();
}

int AnnotationLayer::newVersion()
{
    static int last = 0;
    return ++last;
}

bool AnnotationLayer::record(bool merged)
{
    if (TextAnnotation *text = selectedText()) {
        if (text->isBlank())
            return false;
        // 输入的内容记进这一步，之后在输入框里只撤销这以后输入的。
        text->document().clearUndoRedoStacks();
    }
    if (merged) {
        m_history.pop_back();
        --m_current;
    }
    if (!hasChanged())
        return false;
    State state{m_items, m_dimming, m_nextNumber};
    if (m_selected)
        *std::ranges::find(state.items, m_selected, &std::shared_ptr<Paintable>::get) = m_selected->clone();
    m_history.resize(++m_current);
    m_history.push_back(std::move(state));
    return true;
}

bool AnnotationLayer::hasChanged() const
{
    const State &last = m_history[m_current];
    if (hasMask() && m_dimming != last.dimming)
        return true;
    return !std::ranges::equal(m_items, last.items, [](const auto &a, const auto &b) {
        if (a == b)
            return true;
        const auto *first = dynamic_cast<const Annotation *>(a.get());
        const auto *second = dynamic_cast<const Annotation *>(b.get());
        return first && second && first->equals(*second);
    });
}

QRectF AnnotationLayer::restore(size_t index)
{
    deselect();
    m_current = index;
    m_items = m_history[index].items;
    m_nextNumber = m_history[index].nextNumber;
    // 没有聚光灯时，深浅是之后画的设置，不跟着变。
    if (hasMask())
        m_dimming = m_history[index].dimming;
    return kEverywhere;
}

QSet<Paintable *> AnnotationLayer::allItems() const
{
    QSet<Paintable *> all;
    const auto add = [&all](const Items &items) {
        for (const auto &item : items)
            all.insert(item.get());
    };
    add(m_items);
    for (const State &state : m_history)
        add(state.items);
    return all;
}

void AnnotationLayer::translate(const QPointF &offset)
{
    for (Paintable *item : allItems())
        item->translate(offset);
    for (QRectF &line : m_textLines)
        line.translate(offset);
    m_canvasVersion = newVersion();
}

void AnnotationLayer::transform(const QTransform &change)
{
    // 只移动贴图时画面没有变。
    if (change.isIdentity())
        return;
    for (Paintable *item : allItems())
        item->transform(change);
    for (QRectF &line : m_textLines)
        line = change.mapRect(line);
    m_canvasVersion = newVersion();
}

QRegion AnnotationLayer::handleArea() const
{
    if (!m_selected)
        return {};
    QPainterPath skeleton;
    skeleton.addPolygon(m_selected->placement().map(m_selected->skeleton()));
    QPainterPathStroker stroker;
    stroker.setWidth(kBodyTolerance * 2);
    QRegion area(stroker.createStroke(skeleton).toFillPolygon().toPolygon(), Qt::WindingFill);
    for (const Handle &handle : placedHandles(*m_selected)) {
        const qreal radius = grabRadius(handle);
        area += QRectF(handle.pos - QPointF(radius, radius), QSizeF(radius, radius) * 2).toAlignedRect();
    }
    return area;
}

void AnnotationLayer::paintMask(QPainter &painter, const QRectF &area) const
{
    if (!hasMask())
        return;
    // 先在单独的图片里画好再盖上去：几个聚光灯重叠时，重叠的地方也是亮的。
    const qreal scale = painter.deviceTransform().m11();
    QImage mask((area.size() * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    mask.setDevicePixelRatio(scale);
    mask.fill(QColor(0, 0, 0, m_dimming * 255 / kMaxDimming));
    QPainter maskPainter(&mask);
    maskPainter.setRenderHint(QPainter::Antialiasing);
    maskPainter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    maskPainter.translate(-area.topLeft());
    for (const auto &item : m_items) {
        if (const auto *spotlight = asSpotlight(item))
            maskPainter.fillPath(spotlight->placement().map(spotlight->litArea()), Qt::black);
    }
    maskPainter.end();
    painter.drawImage(area.topLeft(), mask);
}

bool AnnotationLayer::hasMosaicAt(const QPointF &pos) const
{
    return std::ranges::any_of(m_items, [&pos](const auto &item) {
        const auto *mosaic = dynamic_cast<const MosaicRectangle *>(item.get());
        return mosaic && mosaic->contains(toItem(*mosaic, pos), 0);
    });
}

QList<const Mosaic *> AnnotationLayer::unreadMosaics() const
{
    QList<const Mosaic *> mosaics;
    for (const auto &item : m_items) {
        const auto *mosaic = dynamic_cast<const Mosaic *>(item.get());
        if (mosaic && !mosaic->textures()->isRead(mosaic->pixelArea()))
            mosaics.append(mosaic);
    }
    return mosaics;
}

std::optional<QRectF> AnnotationLayer::textLineAt(const QPointF &pos) const
{
    const auto line = std::ranges::find_if(m_textLines, [&pos](const QRectF &line) { return line.contains(pos); });
    return line != m_textLines.end() ? std::optional(*line) : std::nullopt;
}

bool AnnotationLayer::hasMask() const
{
    return std::ranges::any_of(m_items, asSpotlight);
}

void AnnotationLayer::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF clip = painter.clipBoundingRect();
    for (const auto &item : m_items) {
        // 画在范围外面的看不见，但是字的描边、波浪线这些照样要算，很慢。笔迹自己会跳过。
        const auto *annotation = dynamic_cast<const Annotation *>(item.get());
        if (annotation && painter.hasClipping() && !clip.intersects(paintedArea(*annotation)))
            continue;
        painter.save();
        painter.setTransform(item->placement(), true);
        item->paint(painter, toTarget);
        painter.restore();
    }
    painter.restore();
}

void AnnotationLayer::paintSkeleton(QPainter &painter, const QColor &color) const
{
    if (!m_selected || (m_drag == Drag::Draw && !selectedText()))
        return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1));
    paintLongLine(painter, m_selected->placement().map(m_selected->skeleton()));
    painter.setPen(QPen(color, 1.5));
    for (const Handle &handle : placedHandles(*m_selected)) {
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
        const QPointF local = toItem(*item, pos);
        const qreal tolerance = kBodyTolerance / item->zoom();
        if (item->contains(local, tolerance))
            return true;
        // 选中的文字看得见框，框里的空白也算。没选中时框是看不见的，只有文字算。
        if (item == m_selected && selectedText() && selectedText()->frameContains(local, tolerance))
            return true;
        const auto *spotlight = dynamic_cast<const SpotlightAnnotation *>(item);
        return m_spotlightActive && spotlight && spotlight->litArea().contains(local);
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
