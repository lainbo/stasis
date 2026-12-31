#include "collage/Canvas.h"

#include "collage/Document.h"
#include "collage/EdgeScroll.h"
#include "collage/Snapping.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"
#include "ui/ShortcutField.h"
#include "ui/WheelSteps.h"

#include <QApplication>
#include <QColorSpace>
#include <QColorTransform>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTransform>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace stasis::collage {

namespace {

// 没有写明单位的长度都是逻辑像素。

// 画布四周留的空隙。
constexpr int kPadding = 24;
// 滚轮每滚一行，或者按一下方向键，滚动这么多。
constexpr int kScrollStep = 20;
// 很长的拼图一开始至少显示这么宽，横向的是高度。
constexpr int kReadableSide = 160;
// 放大和缩小按钮依次跳到这些比例。第一个和最后一个也是缩放的范围。
constexpr std::array kZoomSteps{0.01, 0.02, 0.05, 0.1, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0, 8.0, 16.0, 32.0};
// 适合窗口的比例带小数。和相邻的常用比例相差不到这么多倍时，看不出变化，跳到再下一个。
constexpr double kSameZoom = 1.01;

// 四周比画布暗多少，100 是一样亮。
constexpr int kBackdropDarkness = 112;
constexpr int kCheckerCell = 8;
// 没有图片时的两行提示到正中的距离，和第二行的字号是第一行的多少倍。
constexpr int kHintSpacing = 3;
constexpr double kSmallerFont = 0.85;
constexpr int kSelectionBorder = 2;
// 正在换顺序的图片的不透明度。
constexpr double kLiftedOpacity = 0.7;

// 选中的图片四角的手柄，和能点到它的范围。
constexpr int kCornerSize = 8;
constexpr int kCornerReach = 14;
constexpr std::array kCorners{Qt::TopEdge | Qt::LeftEdge, Qt::TopEdge | Qt::RightEdge, Qt::BottomEdge | Qt::LeftEdge,
                              Qt::BottomEdge | Qt::RightEdge};

// 缝隙很小时，从正中往两边至少各有这么宽能点到。
constexpr double kGapReach = 5;
constexpr QSizeF kGapHandle(40, 6);
// 间距的数值到手柄的距离。
constexpr int kGapLabelDistance = 8;
constexpr double kSnapReach = 6;

// 以 rect 的一个角为正中，边长是 side。
QRectF cornerArea(const QRectF &rect, Qt::Edges corner, int side)
{
    const QPointF center(corner & Qt::LeftEdge ? rect.left() : rect.right(),
                         corner & Qt::TopEdge ? rect.top() : rect.bottom());
    return {center - QPointF(side, side) / 2, QSizeF(side, side)};
}

} // namespace

Canvas::Canvas(Document *document, QWidget *parent)
    : QAbstractScrollArea(parent)
    , m_document(document)
    , m_gapLabel(new QLabel(viewport()))
{
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::ClickFocus);
    viewport()->setMouseTracking(true);
    horizontalScrollBar()->setSingleStep(kScrollStep);
    verticalScrollBar()->setSingleStep(kScrollStep);
    m_gapLabel->setObjectName(QStringLiteral("gap"));
    m_gapLabel->hide();
    m_scrollTimer.setInterval(kEdgeScrollInterval);
    connect(&m_scrollTimer, &QTimer::timeout, this, &Canvas::scrollAtEdge);
    connect(document, &Document::changed, this, &Canvas::refresh);
    refresh();
}

bool Canvas::isVertical() const
{
    return m_document->collage().arrangement() == Arrangement::Vertical;
}

double Canvas::snapReach() const
{
    return m_snapping ? kSnapReach / scale() : -1;
}

void Canvas::setZoom(qreal zoom)
{
    zoomAt(QRectF(viewport()->rect()).center(), zoom);
}

void Canvas::zoomIn()
{
    const auto next = std::ranges::upper_bound(kZoomSteps, m_zoom * kSameZoom);
    setZoom(next == kZoomSteps.end() ? kZoomSteps.back() : *next);
}

void Canvas::zoomOut()
{
    const auto next = std::ranges::lower_bound(kZoomSteps, m_zoom / kSameZoom);
    setZoom(next == kZoomSteps.begin() ? kZoomSteps.front() : *std::prev(next));
}

void Canvas::zoomToFit()
{
    m_fit = Fit::Whole;
    arrange(topLeft());
}

void Canvas::zoomAt(const QPointF &pos, qreal zoom)
{
    const QPointF place = toPlace(pos);
    m_fit = Fit::Chosen;
    changeZoom(zoom);
    arrange(pos - (place + m_layout.origin) * scale());
}

void Canvas::changeZoom(qreal zoom)
{
    const qreal limited = std::clamp(zoom, kZoomSteps.front(), kZoomSteps.back());
    if (m_zoom == limited)
        return;
    m_zoom = limited;
    emit zoomChanged();
}

qreal Canvas::zoomThatFits() const
{
    // 没有图片时画布的尺寸是 0。
    const QSizeF canvas = m_layout.canvas.expandedTo({1, 1});
    const QSizeF room = (maximumViewportSize() - QSize(2 * kPadding, 2 * kPadding)).expandedTo({1, 1});
    const QSizeF scales(room.width() / canvas.width(), room.height() / canvas.height());
    const Arrangement arrangement = m_document->collage().arrangement();
    const bool isWide =
        arrangement == Arrangement::Free ? canvas.width() > canvas.height() : arrangement == Arrangement::Horizontal;
    const qreal readable = isWide ? std::min(scales.height(), kReadableSide / canvas.height())
                                  : std::min(scales.width(), kReadableSide / canvas.width());
    const qreal whole = std::min(scales.width(), scales.height());
    return std::min(1.0, (m_fit == Fit::Whole ? whole : std::max(whole, readable)) * devicePixelRatioF());
}

void Canvas::arrange(const QPointF &topLeft)
{
    if (m_fit != Fit::Chosen)
        changeZoom(zoomThatFits());
    const QSizeF canvas = QSizeF(m_layout.canvas) * scale();
    const auto setRange = [](QScrollBar *bar, qreal length, int room) {
        bar->setRange(0, std::max(0, qRound(length) + 2 * kPadding - room));
        bar->setPageStep(room);
    };
    // 显示或隐藏滚动条会改变视口的大小，每次都要重新读。
    setRange(horizontalScrollBar(), canvas.width(), viewport()->width());
    setRange(verticalScrollBar(), canvas.height(), viewport()->height());
    const auto start = [](QScrollBar *bar, qreal length, int room, qreal wanted) {
        bar->setValue(qRound(kPadding - wanted));
        return bar->maximum() > 0 ? kPadding - bar->value() : (room - length) / 2;
    };
    const qreal x = start(horizontalScrollBar(), canvas.width(), viewport()->width(), topLeft.x());
    const qreal y = start(verticalScrollBar(), canvas.height(), viewport()->height(), topLeft.y());
    m_origin = QPointF(x, y) + QPointF(m_layout.origin) * scale();
    updateCursor();
    viewport()->update();
}

void Canvas::refresh()
{
    // 拖到一半时按了撤销，或者从别处改了拼图，拖动到此为止。
    if (!m_document->isAdjusting())
        m_drag.reset();
    const QPointF before = topLeft();
    m_layout = m_document->collage().layOut();
    m_images.removeIf([&](const auto &entry) {
        return std::ranges::none_of(m_document->collage().items(),
                                    [&](const Item &item) { return item.image.cacheKey() == entry.key(); });
    });
    // 拖动时画布的大小会变。这时重新摆放，图片就不在鼠标下面了，所以等松手以后再摆放。
    if (m_drag) {
        viewport()->update();
        return;
    }
    m_gapLabel->hide();
    arrange(before);
}

bool Canvas::viewportEvent(QEvent *event)
{
    if (event->type() == QEvent::Leave)
        setMouse({});
    // 移到另一块屏幕，或者改了显示缩放。
    if (event->type() == QEvent::DevicePixelRatioChange)
        arrange(topLeft());
    if (event->type() == QEvent::NativeGesture) {
        const auto *gesture = static_cast<QNativeGestureEvent *>(event);
        if (gesture->gestureType() == Qt::ZoomNativeGesture)
            zoomAt(gesture->position(), m_zoom * (1 + gesture->value()));
    }
    return QAbstractScrollArea::viewportEvent(event);
}

void Canvas::resizeEvent(QResizeEvent *)
{
    arrange(topLeft());
}

void Canvas::scrollContentsBy(int dx, int dy)
{
    m_origin += QPointF(dx, dy);
    // 按住图片滚动，可以把它拖到现在看不见的地方。
    if (m_drag)
        updateDrag();
    updateCursor();
    viewport()->update();
}

void Canvas::wheelEvent(QWheelEvent *event)
{
    // macOS 上是 ⌘，Windows 上是 Ctrl。
    if (!event->modifiers().testFlag(Qt::ControlModifier)) {
        QAbstractScrollArea::wheelEvent(event);
        return;
    }
    const QPointF steps = QPointF(event->angleDelta()) / QWheelEvent::DefaultDeltasPerStep;
    zoomAt(event->position(), m_zoom * ui::wheelZoomFactor(steps.y()));
}

QRectF Canvas::shown(const QRectF &area) const
{
    const qreal ratio = devicePixelRatioF();
    const auto edge = [&](qreal origin, qreal pos) { return (qRound(origin * ratio) + qRound(pos * m_zoom)) / ratio; };
    return {QPointF(edge(m_origin.x(), area.left()), edge(m_origin.y(), area.top())),
            QPointF(edge(m_origin.x(), area.right()), edge(m_origin.y(), area.bottom()))};
}

QRectF Canvas::gapArea(int index) const
{
    // 横向排列时把 x 和 y 对调，按纵向排列计算，再对调回来。
    const auto turned = [this](const QRectF &rect) {
        return isVertical() ? rect : QRectF(rect.y(), rect.x(), rect.height(), rect.width());
    };
    const QRectF before = turned(shown(placeOf(index)));
    const QRectF after = turned(shown(placeOf(index + 1)));
    // 两张图片不一样宽时，按宽的那张算。
    const QRectF both = before | after;
    // 图片很小时，也要留出能点到图片的地方。
    const qreal reach = std::min({kGapReach, before.height() / 4, after.height() / 4});
    const qreal half = std::max((after.top() - before.bottom()) / 2, reach);
    const qreal center = (before.bottom() + after.top()) / 2;
    return turned(QRectF(both.left(), center - half, both.width(), 2 * half));
}

QRectF Canvas::gapHandle(int index) const
{
    const QSizeF size = isVertical() ? kGapHandle : kGapHandle.transposed();
    // 图片比窗口大时，放在看得见的部分的正中。
    const QPointF center = (gapArea(index) & QRectF(viewport()->rect())).center();
    return {center - QPointF(size.width(), size.height()) / 2, size};
}

std::optional<Canvas::Grip> Canvas::gripAt(const QPointF &pos) const
{
    const bool isFree = m_document->collage().arrangement() == Arrangement::Free;
    const int count = int(m_layout.places.size());
    const int selected = m_document->selected();
    if (isFree && selected >= 0) {
        for (const Qt::Edges corner : kCorners) {
            if (cornerArea(shown(placeOf(selected)), corner, kCornerReach).contains(pos))
                return Grip{Grip::Kind::Corner, selected, corner};
        }
    }
    for (int i = 0; !isFree && i + 1 < count; ++i) {
        if (gapArea(i).contains(pos))
            return Grip{Grip::Kind::Gap, i};
    }
    // 后面的图片在上面。超出画布的部分不显示，只有选中的图片看得到外框，还能拖回来。
    const bool onCanvas = shownCanvas().contains(pos);
    for (int i = count - 1; i >= 0; --i) {
        if ((onCanvas || i == selected) && shown(placeOf(i)).contains(pos))
            return Grip{isFree ? Grip::Kind::Place : Grip::Kind::Order, i};
    }
    return std::nullopt;
}

std::optional<Canvas::Grip> Canvas::activeGrip() const
{
    if (m_drag)
        return m_drag->grip;
    return m_mouse ? gripAt(*m_mouse) : std::nullopt;
}

void Canvas::setMouse(const std::optional<QPointF> &pos)
{
    const std::optional<Grip> before = activeGrip();
    m_mouse = pos;
    if (activeGrip() == before)
        return;
    updateCursor();
    viewport()->update();
}

void Canvas::updateCursor()
{
    const std::optional<Grip> grip = activeGrip();
    Qt::CursorShape shape = Qt::ArrowCursor;
    if (grip && grip->kind == Grip::Kind::Gap)
        shape = isVertical() ? Qt::SplitVCursor : Qt::SplitHCursor;
    if (grip && grip->kind == Grip::Kind::Corner) {
        const bool isDiagonal = grip->corner.testFlag(Qt::LeftEdge) == grip->corner.testFlag(Qt::TopEdge);
        shape = isDiagonal ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
    }
    viewport()->setCursor(shape);
}

void Canvas::mousePressEvent(QMouseEvent *event)
{
    setMouse(event->position());
    if (event->button() != Qt::LeftButton)
        return;
    const std::optional<Grip> grip = gripAt(event->position());
    if (!grip) {
        m_document->select(-1);
        return;
    }
    const bool isImage = grip->kind == Grip::Kind::Order || grip->kind == Grip::Kind::Place;
    if (isImage)
        m_document->select(grip->index);
    m_drag = Drag{.grip = *grip,
                  .press = toPlace(event->position()),
                  .start = event->position(),
                  .mouse = event->position(),
                  .moving = !isImage};
    m_scrollTimer.start();
    if (grip->kind == Grip::Kind::Gap)
        showGapLabel();
}

void Canvas::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Qt 只把双击的第二次按下作为双击事件发送，不当成普通的按下，点两下再拖就没有反应。
    mousePressEvent(event);
}

void Canvas::mouseMoveEvent(QMouseEvent *event)
{
    platform::refreshCursor();
    setMouse(event->position());
    if (!m_drag)
        return;
    m_drag->mouse = event->position();
    m_drag->stretching = event->modifiers().testFlag(Qt::ShiftModifier);
    updateDrag();
}

void Canvas::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    m_drag.reset();
    m_document->finishAdjusting();
    // 拖回原处时拼图没有变，也要擦掉参考线这些只在拖动时显示的内容。
    refresh();
}

void Canvas::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Shift && m_drag)
        setStretching(true);
    else
        QAbstractScrollArea::keyPressEvent(event);
}

void Canvas::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Shift && m_drag)
        setStretching(false);
    else
        QAbstractScrollArea::keyReleaseEvent(event);
}

void Canvas::setStretching(bool stretching)
{
    m_drag->stretching = stretching;
    updateDrag();
}

void Canvas::updateDrag()
{
    if (!m_drag->moving && (dragOffset() * scale()).manhattanLength() < QApplication::startDragDistance())
        return;
    m_drag->moving = true;
    switch (m_drag->grip.kind) {
    case Grip::Kind::Order:
        dragOrder();
        break;
    case Grip::Kind::Place:
    case Grip::Kind::Corner:
        dragPlace();
        break;
    case Grip::Kind::Gap:
        dragGap();
        break;
    }
}

void Canvas::scrollAtEdge()
{
    if (!m_drag) {
        m_scrollTimer.stop();
        return;
    }
    if (!m_drag->moving)
        return;
    const auto scroll = [](QScrollBar *bar, double start, double pos, int length) {
        bar->setValue(bar->value() + edgeScroll(start, pos, length));
    };
    const QPointF start = m_drag->start;
    const QPointF mouse = m_drag->mouse;
    // 换顺序和调间距只看一个方向，手偏一点时画布不会往旁边移。
    const Arrangement arrangement = m_document->collage().arrangement();
    if (arrangement != Arrangement::Vertical)
        scroll(horizontalScrollBar(), start.x(), mouse.x(), viewport()->width());
    if (arrangement != Arrangement::Horizontal)
        scroll(verticalScrollBar(), start.y(), mouse.y(), viewport()->height());
}

void Canvas::dragOrder()
{
    const QPointF pos = toPlace(m_drag->mouse);
    const Layout layout = m_document->beforeAdjusting().layOut();
    const int from = m_drag->grip.index;
    // 按开始拖动之前的位置比较。其他图片让位以后位置会变，按现在的比较会来回跳。
    int to = 0;
    for (int i = 0; i < layout.places.size(); ++i) {
        const QPointF distance = pos - QRectF(layout.places[i].translated(-layout.origin)).center();
        to += i != from && (isVertical() ? distance.y() : distance.x()) > 0;
    }
    m_document->adjust([from, to](Collage &collage) { collage.move(from, to); });
    m_document->select(to);
}

void Canvas::dragPlace()
{
    const Collage &before = m_document->beforeAdjusting();
    const Grip grip = m_drag->grip;
    const Placement placement = grip.kind == Grip::Kind::Corner
        ? resized(before, grip.index, grip.corner, dragOffset(), m_drag->stretching, snapReach())
        : moved(before, grip.index, dragOffset(), snapReach());
    m_drag->x = placement.x;
    m_drag->y = placement.y;
    m_document->adjust([&](Collage &collage) { collage.setPlace(grip.index, placement.place); });
}

void Canvas::dragGap()
{
    const Collage &before = m_document->beforeAdjusting();
    const int index = m_drag->grip.index;
    const QPointF offset = dragOffset();
    int gap = std::clamp(before.gapAfter(index) + qRound(isVertical() ? offset.y() : offset.x()), 0, kMaxSpacing);
    const int target = std::abs(gap - before.spacing()) < gap ? before.spacing() : 0;
    if (std::abs(gap - target) <= snapReach())
        gap = target;
    m_document->adjust([index, gap](Collage &collage) { collage.setGap(index, gap); });
    showGapLabel();
}

void Canvas::showGapLabel()
{
    const int index = m_drag->grip.index;
    // 样式表里的颜色不会跟着外观变，所以每次显示时按现在的外观设。
    m_gapLabel->setStyleSheet(QStringLiteral("color: white; background: %1; border-radius: 4px; padding: 2px 6px;")
                                  .arg(palette().color(QPalette::Accent).name()));
    m_gapLabel->setText(QStringLiteral("%1 px").arg(m_document->collage().gapAfter(index)));
    m_gapLabel->adjustSize();
    const QRectF handle = gapHandle(index);
    // 缝隙靠近窗口的右边时，也要看得到完整的数值。
    m_gapLabel->move(std::min(qRound(handle.right()) + kGapLabelDistance, viewport()->width() - m_gapLabel->width()),
                     qRound(handle.center().y()) - m_gapLabel->height() / 2);
    m_gapLabel->show();
}

void Canvas::paintEvent(QPaintEvent *)
{
    QPainter painter(viewport());
    const Collage &collage = m_document->collage();
    const QRect view = viewport()->rect();
    const QColor text = palette().color(QPalette::WindowText);
    const QColor accent = palette().color(QPalette::Accent);
    painter.fillRect(view, palette().color(QPalette::Window).darker(kBackdropDarkness));
    if (collage.items().isEmpty()) {
        paintHint(painter);
        return;
    }

    const QRectF canvas = shownCanvas();
    // 画布和四周的颜色接近时，比如深色外观下的黑色背景，靠边线才看得出画布到哪里。
    painter.fillRect(canvas.adjusted(-1, -1, 1, 1), ui::withOpacity(text, 0.3));
    painter.setBrushOrigin(canvas.topLeft());
    painter.fillRect(canvas, ui::checkerboard(kCheckerCell));
    painter.fillRect(canvas, ui::fromSRgb(collage.items().first().image.colorSpace()).map(collage.background()));

    const int selected = m_document->selected();
    const bool isOrdering = m_drag && m_drag->moving && m_drag->grip.kind == Grip::Kind::Order;
    painter.save();
    painter.setClipRect(canvas);
    for (int i = 0; i < collage.items().size(); ++i) {
        if (!isOrdering || i != selected)
            paintImage(painter, collage.items()[i].image, m_layout.places[i].size(), shown(placeOf(i)));
    }
    painter.restore();

    if (selected >= 0) {
        const QRectF place = shown(placeOf(selected));
        const qreal half = kSelectionBorder / 2.0;
        painter.setPen(QPen(accent, kSelectionBorder, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        painter.drawRect(place.adjusted(-half, -half, half, half));
        if (collage.arrangement() == Arrangement::Free) {
            painter.setBrush(Qt::white);
            for (const Qt::Edges corner : kCorners)
                painter.drawRect(cornerArea(place, corner, kCornerSize));
        }
    }
    if (isOrdering) {
        const Layout before = m_document->beforeAdjusting().layOut();
        const QRect place = before.places[m_drag->grip.index];
        painter.setOpacity(kLiftedOpacity);
        paintImage(painter, collage.items()[selected].image, place.size(),
                   shown(place.translated(-before.origin))
                       .translated(QPointF((dragOffset() * m_zoom).toPoint()) / devicePixelRatioF()));
        painter.setOpacity(1);
    }
    if (m_drag && m_drag->x)
        painter.fillRect(QRectF(shown({*m_drag->x, 0, 0, 0}).x(), canvas.top(), 1, canvas.height()), accent);
    if (m_drag && m_drag->y)
        painter.fillRect(QRectF(canvas.left(), shown({0, *m_drag->y, 0, 0}).y(), canvas.width(), 1), accent);
    if (const std::optional<Grip> grip = activeGrip(); grip && grip->kind == Grip::Kind::Gap) {
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(Qt::white, 1));
        painter.setBrush(accent);
        painter.drawRoundedRect(gapHandle(grip->index), kGapHandle.height() / 2, kGapHandle.height() / 2);
    }
}

void Canvas::paintHint(QPainter &painter) const
{
    // 两行分别贴着正中的上面和下面。
    const QRect view = viewport()->rect();
    const QRect upper = view.adjusted(kPadding, 0, -kPadding, -view.height() / 2 - kHintSpacing);
    const QRect lower = view.adjusted(kPadding, view.height() / 2 + kHintSpacing, -kPadding, 0);
    const QColor text = palette().color(QPalette::WindowText);
    painter.setPen(ui::withOpacity(text, 0.8));
    painter.drawText(upper, Qt::AlignHCenter | Qt::AlignBottom | Qt::TextWordWrap, tr("collage.empty"));
    QFont smaller = font();
    smaller.setPointSizeF(smaller.pointSizeF() * kSmallerFont);
    painter.setFont(smaller);
    painter.setPen(ui::withOpacity(text, 0.5));
    painter.drawText(lower, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                     tr("collage.empty.hint").arg(ui::shortcutText(QKeySequence::Paste)));
}

void Canvas::paintImage(QPainter &painter, const QImage &image, const QSize &size, const QRectF &target)
{
    const QRectF visible = target & QRectF(viewport()->rect());
    if (visible.isEmpty())
        return;
    // 放大时先缩放到画布上的大小，和导出的一样，再放大每个像素。
    const QSize pixels = (target.size() * devicePixelRatioF()).toSize().boundedTo(size);
    const QImage &scaled = m_images.tryEmplace(image.cacheKey(), image).iterator->scaledTo(pixels);
    // 只画看得见的部分。放大很多倍时，整张图片的坐标会超出绘图引擎的范围。
    const QTransform toImage = QTransform::fromTranslate(-target.x(), -target.y())
        * QTransform::fromScale(pixels.width() / target.width(), pixels.height() / target.height());
    const QRect part = toImage.mapRect(visible).toAlignedRect() & scaled.rect();
    painter.drawImage(toImage.inverted().mapRect(QRectF(part)), scaled, part);
}

} // namespace stasis::collage
