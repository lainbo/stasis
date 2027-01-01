#include "trim/Timeline.h"

#include "ui/Colors.h"
#include "ui/Panel.h"
#include "ui/Style.h"
#include "ui/TimeText.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace stasis::trim {

namespace {

// 从上到下：说明、刻度、缩略图、波形、底部进度拖拽轨道。
constexpr int kTipHeight = 34;
constexpr int kRulerHeight = 22;
constexpr int kStripHeight = 56;
constexpr int kWaveGap = 6;
constexpr int kWaveHeight = 22;
constexpr int kScrubGap = 6;
constexpr int kScrubHeight = 20;
constexpr int kBottomMargin = 2;
constexpr int kSmallFontSize = 11;
// 留下的部分上下的蓝边，比缩略图高出这么多。
constexpr int kFrameWidth = 3;
constexpr int kFrameOutset = 2;
constexpr int kEdgeWidth = 8;
constexpr qreal kEdgeRadius = 3;
constexpr qreal kHandleRadius = 5;
// 离边的正中这么近就能拖动它。
constexpr qreal kGrabDistance = 8;
constexpr int kHatchStep = 10;
constexpr qreal kVeilOpacity = 0.8;
constexpr qreal kSelectionOpacity = 0.24;
constexpr int kHeadRadius = 6;
constexpr int kTipFadeDuration = 120;
// 刻度之间至少空这么多。
constexpr qreal kMinTickGap = 64;
// 刻度的间隔，单位是毫秒，很短的视频也能标出 0.1 秒级刻度。
constexpr qint64 kTickSteps[] = {100,   200,   500,    1000,   2000,   5000,    10000,  15000,
                                 30000, 60000, 120000, 300000, 600000, 1800000, 3600000};

QString secondsText(qint64 time)
{
    return QString::number(double(time) / 1000, 'f', 2);
}

} // namespace

Timeline::Timeline(Cuts *cuts, QWidget *parent)
    : QWidget(parent)
    , m_cuts(cuts)
    , m_tipOpacity(this, 0.0)
{
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(cuts, &Cuts::changed, this, qOverload<>(&Timeline::update));
}

void Timeline::reset()
{
    m_thumbnails.clear();
    m_levels.clear();
    m_position = 0;
    m_drag.reset();
    m_selection.reset();
    m_hadTip = false;
    m_tipOpacity.stop();
    updateGeometry();
    update();
}

QSize Timeline::sizeHint() const
{
    const int content = m_levels.isEmpty() ? kFrameOutset : kWaveGap + kWaveHeight;
    return {600, kTipHeight + kRulerHeight + kStripHeight + content + kScrubGap + kScrubHeight + kBottomMargin};
}

QSize Timeline::thumbnailSize() const
{
    return (QSizeF(track().width() / kThumbnailCount, kStripHeight) * devicePixelRatio()).toSize();
}

void Timeline::setThumbnails(const QList<QImage> &thumbnails)
{
    m_thumbnails = thumbnails;
    update();
}

void Timeline::setSoundLevels(const QList<float> &levels)
{
    m_levels = levels;
    updateGeometry();
    update();
}

void Timeline::setPosition(qint64 position)
{
    const auto headArea = [this] {
        const qreal x = xOf(m_position);
        return QRectF(x - kHeadRadius - 2, 0, 2 * (kHeadRadius + 2), height()).toAlignedRect();
    };
    const QRect before = headArea();
    m_position = position;
    // 播放时每一帧都到这里，只重画播放头经过的地方。拖动时说明跟着它移动，整个重画。
    if (m_drag)
        update();
    else
        update(before | headArea());
}

QRectF Timeline::track() const
{
    return {kInset, kTipHeight + kRulerHeight, qreal(width() - 2 * kInset), kStripHeight};
}

qreal Timeline::contentBottom() const
{
    return track().bottom() + (m_levels.isEmpty() ? kFrameOutset : kWaveGap + kWaveHeight);
}

qreal Timeline::scrubY() const
{
    return contentBottom() + kScrubGap + kScrubHeight / 2.0;
}

qreal Timeline::xOf(qint64 time) const
{
    return track().left() + track().width() * qreal(time) / qreal(m_cuts->duration());
}

qint64 Timeline::timeAt(qreal x) const
{
    const qreal ratio = std::clamp((x - track().left()) / track().width(), 0.0, 1.0);
    return std::llround(ratio * qreal(m_cuts->duration()));
}

QRectF Timeline::rectOf(const TimeRange &range) const
{
    return QRectF(QPointF(xOf(range.start), track().top()), QPointF(xOf(range.end), track().bottom()));
}

QList<Timeline::Edge> Timeline::edges() const
{
    const Ranges &removed = m_cuts->removed();
    const qint64 duration = m_cuts->duration();
    const auto without = [&](qsizetype index) {
        Ranges others = removed;
        others.removeAt(index);
        return others;
    };
    QList<Edge> result;
    const qreal handleOffset = kInset / 2.0;
    // 还没有剪掉开头和结尾时，把手在两端。
    if (m_cuts->start() == 0)
        result.append({xOf(0) - handleOffset, 0, removed, true});
    if (m_cuts->end() == duration)
        result.append({xOf(duration) + handleOffset, duration, removed, true});
    for (qsizetype i = 0; i < removed.size(); ++i) {
        const auto [start, end] = removed[i];
        if (start > 0)
            result.append({xOf(start) + (end == duration ? handleOffset : 0), end, without(i), end == duration});
        if (end < duration)
            result.append({xOf(end) - (start == 0 ? handleOffset : 0), start, without(i), start == 0});
    }
    return result;
}

std::optional<Timeline::Edge> Timeline::edgeAt(const QPoint &pos) const
{
    if (pos.y() < track().top() - kFrameOutset || pos.y() > track().bottom() + kFrameOutset)
        return std::nullopt;
    const QList<Edge> all = edges();
    const auto distance = [&pos](const Edge &edge) { return std::abs(edge.x - pos.x()); };
    const auto nearest = std::ranges::min_element(all, {}, distance);
    // 剪掉的一段很窄时，正中仍然留给“恢复”。
    const int cut = cutAt(pos);
    const qreal reach = cut < 0 ? kGrabDistance : std::min(kGrabDistance, rectOf(m_cuts->removed()[cut]).width() / 4);
    return distance(*nearest) <= reach ? std::optional(*nearest) : std::nullopt;
}

int Timeline::cutAt(const QPoint &pos) const
{
    const Ranges &removed = m_cuts->removed();
    const auto found = std::ranges::find_if(removed, [&](const TimeRange &range) {
        return range.start > 0 && range.end < m_cuts->duration() && rectOf(range).contains(pos);
    });
    return found == removed.end() ? -1 : int(found - removed.begin());
}

void Timeline::pick(qint64 time)
{
    setPosition(std::clamp(time, m_cuts->start(), m_cuts->end()));
    emit positionPicked(m_position);
}

void Timeline::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const QPoint pos = event->position().toPoint();
    if (const auto edge = edgeAt(pos)) {
        m_drag = Drag{Drag::Edge, edge->anchor, edge->others, pos.x()};
    } else if (pos.y() < track().top() || pos.y() > contentBottom()) {
        m_drag = Drag{Drag::Head, 0, {}, pos.x()};
        pick(timeAt(pos.x()));
    } else {
        m_drag = Drag{Drag::Selection, timeAt(pos.x()), m_cuts->removed(), pos.x()};
    }
}

void Timeline::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    if (!m_drag) {
        const bool isEdge = edgeAt(pos).has_value();
        const bool isPointable = pos.y() > contentBottom() || cutAt(pos) >= 0;
        setCursor(isEdge ? Qt::SizeHorCursor : isPointable ? Qt::PointingHandCursor : Qt::ArrowCursor);
        return;
    }
    const qint64 time = timeAt(pos.x());
    if (m_drag->kind == Drag::Head) {
        pick(time);
        return;
    }
    if (std::abs(pos.x() - m_drag->pressX) >= QApplication::startDragDistance())
        m_drag->isMoved = true;
    if (!m_drag->isMoved)
        return;
    const TimeRange range{std::min(m_drag->anchor, time), std::max(m_drag->anchor, time)};
    if (m_drag->kind == Drag::Edge)
        m_cuts->adjust(m_drag->others + Ranges{range});
    else
        m_selection = range;
    updateTipMotion();
    // 显示剪切的地方是什么画面。
    pick(time);
}

void Timeline::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_drag)
        return;
    const Drag drag = *std::exchange(m_drag, std::nullopt);
    const auto selection = std::exchange(m_selection, std::nullopt);
    m_hadTip = false;
    m_tipOpacity.stop();
    if (drag.kind == Drag::Edge) {
        m_cuts->finishAdjusting();
    } else if (selection) {
        m_cuts->change(drag.others + Ranges{*selection});
    } else if (drag.kind == Drag::Selection) {
        const int cut = cutAt(event->position().toPoint());
        if (cut < 0) {
            pick(drag.anchor);
        } else {
            Ranges removed = m_cuts->removed();
            removed.removeAt(cut);
            m_cuts->change(removed);
        }
    }
    update();
}

QString Timeline::tip() const
{
    if (!m_drag || !m_drag->isMoved)
        return {};
    if (m_selection)
        return tr("trim.release").arg(secondsText(m_selection->end - m_selection->start));
    if (m_drag->anchor == 0)
        return tr("trim.head").arg(secondsText(m_cuts->start()));
    if (m_drag->anchor == m_cuts->duration())
        return tr("trim.tail").arg(secondsText(m_cuts->duration() - m_cuts->end()));
    return {};
}

void Timeline::updateTipMotion()
{
    const bool hasTip = !tip().isEmpty();
    if (hasTip && !m_hadTip) {
        m_tipOpacity.jump(0.2);
        m_tipOpacity.play(1.0, kTipFadeDuration, ui::easeOut());
    }
    m_hadTip = hasTip;
}

void Timeline::paintEvent(QPaintEvent *)
{
    // 视频还没有打开。
    if (m_cuts->duration() == 0)
        return;
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    paintTip(painter);
    paintRuler(painter);
    paintContent(painter);
    paintCuts(painter);
    paintHandles(painter);
    paintSelection(painter);
    paintHead(painter);
}

void Timeline::paintTip(QPainter &painter) const
{
    const QColor text = palette().color(QPalette::WindowText);
    const QString shown = tip();
    if (shown.isEmpty()) {
        painter.setPen(ui::withOpacity(text, 0.65));
        painter.drawText(QRect(0, 0, width(), kTipHeight - 4), Qt::AlignCenter, tr("trim.hint"));
        return;
    }
    const qreal x = m_selection ? xOf((m_selection->start + m_selection->end) / 2) : xOf(m_position);
    QRectF box(0, 2, painter.fontMetrics().horizontalAdvance(shown) + 22, kTipHeight - 8);
    box.moveCenter({std::clamp(x, box.width() / 2 + 1, width() - box.width() / 2 - 1), box.center().y()});
    painter.save();
    painter.setOpacity(m_tipOpacity.value());
    painter.setPen(ui::withOpacity(text, ui::panelShape().borderOpacity));
    painter.setBrush(ui::panelColors().background);
    painter.drawRoundedRect(box, 6, 6);
    painter.setPen(text);
    painter.drawText(box, Qt::AlignCenter, shown);
    painter.restore();
}

void Timeline::paintRuler(QPainter &painter) const
{
    const QColor text = palette().color(QPalette::WindowText);
    const qreal msWidth = track().width() / qreal(m_cuts->duration());
    const auto fits = [&](qint64 step) { return step * msWidth >= kMinTickGap; };
    const auto step = std::ranges::find_if(kTickSteps, fits);
    // 录了十几个小时，间隔用最大的也会挤在一起。
    const qint64 interval = step == std::end(kTickSteps) ? kTickSteps[std::size(kTickSteps) - 1] : *step;
    QFont font = painter.font();
    font.setPixelSize(kSmallFontSize);
    painter.save();
    painter.setFont(font);
    for (qint64 time = 0; time < m_cuts->duration(); time += interval) {
        const qreal x = xOf(time);
        painter.fillRect(QRectF(x, kTipHeight + 2, 1, kRulerHeight - 7), ui::withOpacity(text, 0.18));
        QString label = ui::timeText(time);
        if (label.startsWith(u'0'))
            label.remove(0, 1);
        if (interval < 1000)
            label += QStringLiteral(".%1").arg(time / 100 % 10);
        const QRectF place(x + 5, kTipHeight + 1, kMinTickGap, kRulerHeight - 6);
        // 最右边写不下的不写。
        if (x + 5 + painter.fontMetrics().horizontalAdvance(label) > width())
            break;
        painter.setPen(ui::withOpacity(text, 0.65));
        painter.drawText(place, Qt::AlignLeft | Qt::AlignVCenter, label);
    }
    painter.restore();
}

void Timeline::paintContent(QPainter &painter) const
{
    const QRectF strip = track();
    const QColor text = palette().color(QPalette::WindowText);
    painter.fillRect(strip, ui::withOpacity(text, 0.06));
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const qreal cellWidth = strip.width() / kThumbnailCount;
    for (qsizetype i = 0; i < m_thumbnails.size(); ++i) {
        const QRectF cell(strip.left() + cellWidth * qreal(i), strip.top(), cellWidth, strip.height());
        const QImage &image = m_thumbnails[i];
        // 裁掉多出来的部分，正中的留下。
        QRectF source(QPointF(), cell.size().scaled(image.size(), Qt::KeepAspectRatio));
        source.moveCenter(QRectF(image.rect()).center());
        painter.drawImage(cell, image, source);
        painter.fillRect(QRectF(cell.right() - 1, cell.top(), 1, cell.height()), palette().color(QPalette::Window));
    }
    const qreal barWidth = strip.width() / kLevelCount;
    painter.setPen(QPen(ui::withOpacity(text, 0.45), 2, Qt::SolidLine, Qt::RoundCap));
    const qreal middle = strip.bottom() + kWaveGap + kWaveHeight / 2.0;
    for (qsizetype i = 0; i < m_levels.size(); ++i) {
        const qreal x = strip.left() + barWidth * (qreal(i) + 0.5);
        // 说话的声音一般只有最响时的几分之一，开方以后才看得出高低。
        const qreal half = 0.5 + (kWaveHeight / 2.0 - 1.5) * std::sqrt(qreal(m_levels[i]));
        painter.drawLine(QPointF(x, middle - half), QPointF(x, middle + half));
    }
    painter.restore();
}

void Timeline::paintCuts(QPainter &painter) const
{
    const QColor text = palette().color(QPalette::WindowText);
    const qreal bottom = contentBottom();
    for (const TimeRange &range : m_cuts->removed()) {
        QRectF area = rectOf(range);
        area.setBottom(bottom);
        painter.fillRect(area, ui::withOpacity(ui::panelColors().background, kVeilOpacity));
        if (range.start == 0 || range.end == m_cuts->duration())
            continue;
        painter.save();
        painter.setClipRect(area);
        painter.setPen(ui::withOpacity(text, 0.13));
        for (qreal x = area.left() - area.height(); x < area.right(); x += kHatchStep)
            painter.drawLine(QPointF(x, area.bottom()), QPointF(x + area.height(), area.top()));
        // 写不下时只写“恢复”，再窄就不写，点一下仍然可以恢复。
        painter.setPen(text);
        QFont font = painter.font();
        font.setPixelSize(kSmallFontSize + 1);
        QFont link = font;
        link.setBold(true);
        link.setUnderline(true);
        const QString restore = tr("trim.restore");
        const QString length = tr("trim.removed").arg(secondsText(range.end - range.start));
        const QRectF label = rectOf(range).adjusted(kEdgeWidth, 8, -kEdgeWidth, -8);
        const bool hasLength = QFontMetricsF(font).horizontalAdvance(length) <= label.width();
        if (hasLength) {
            painter.setFont(font);
            painter.drawText(label, Qt::AlignHCenter | Qt::AlignTop, length);
        }
        painter.setFont(link);
        if (painter.fontMetrics().horizontalAdvance(restore) <= label.width())
            painter.drawText(label, Qt::AlignHCenter | (hasLength ? Qt::AlignBottom : Qt::AlignVCenter), restore);
        painter.restore();
    }
}

void Timeline::paintSelection(QPainter &painter) const
{
    if (!m_selection)
        return;
    QRectF area = rectOf(*m_selection);
    area.setTop(area.top() - kFrameOutset);
    area.setBottom(contentBottom());
    painter.fillRect(area, ui::withOpacity(ui::kPrimaryColor, kSelectionOpacity));
    painter.setPen(QPen(ui::kPrimaryColor, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(area.adjusted(1, 1, -1, -1));
}

void Timeline::paintHandles(QPainter &painter) const
{
    const QRectF strip = track().adjusted(0, -kFrameOutset, 0, kFrameOutset);
    const qreal left = xOf(m_cuts->start());
    const qreal right = xOf(m_cuts->end());
    const QColor accent = palette().color(QPalette::Accent);
    for (const qreal y : {strip.top(), strip.bottom() - kFrameWidth})
        painter.fillRect(QRectF(left, y, right - left, kFrameWidth), accent);
    painter.setPen(Qt::NoPen);
    for (const Edge &edge : edges()) {
        const qreal width = edge.isHandle ? kInset : kEdgeWidth;
        const QRectF area(edge.x - width / 2, strip.top(), width, strip.height());
        painter.setBrush(accent);
        if (!edge.isHandle) {
            painter.drawRoundedRect(area, kEdgeRadius, kEdgeRadius);
            continue;
        }
        // 只有外侧是圆角，里侧接着蓝边。
        QPainterPath path;
        path.addRoundedRect(area, kHandleRadius, kHandleRadius);
        const qreal inner = edge.x < left ? area.center().x() : area.left();
        path.addRect(QRectF(inner, area.top(), width / 2, area.height()));
        path.setFillRule(Qt::WindingFill);
        painter.drawPath(path);
        painter.setBrush(Qt::white);
        painter.drawRoundedRect(QRectF(edge.x - 1, area.center().y() - 10, 2, 20), 1, 1);
    }
}

void Timeline::paintHead(QPainter &painter) const
{
    const QColor text = palette().color(QPalette::WindowText);
    const qreal y = scrubY();
    // 底部独立的拖拽轨道，让进度拖拽和上方剪裁框彻底分开。
    painter.setPen(QPen(ui::withOpacity(text, 0.14), 2, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(track().left(), y), QPointF(track().right(), y));

    const qreal x = xOf(m_position);
    const qreal top = track().top() - kFrameOutset;
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    // 针从画面上沿穿过缩略图和波形，大头落在最下面的拖拽轨道上。
    path.addRect(QRectF(x - 1, top, 2, y - top));
    path.addEllipse(QPointF(x, y), kHeadRadius, kHeadRadius);
    // 画面里什么颜色都有，加一圈底色才看得清。
    painter.setPen(QPen(palette().color(QPalette::Window), 2));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path.simplified());
    painter.setPen(Qt::NoPen);
    painter.setBrush(text);
    painter.drawPath(path);
}

} // namespace stasis::trim
