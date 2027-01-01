#include "capture/ScrollCapture.h"

#include "capture/CaptureToolbar.h"
#include "capture/FloatingWindow.h"
#include "capture/MouseKeys.h"
#include "capture/PanelLayout.h"
#include "capture/RegionSelector.h"
#include "capture/ScrollPreview.h"
#include "platform/Windowing.h"
#include "ui/PanelShadow.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTransform>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <functional>

namespace stasis {

namespace {

// 拖动两端时，选区沿滚动方向至少留这么长。再短就很难认出页面移动了多少。
constexpr int kMinLength = 40;
// 把手沿选区边和垂直于边的长度。
constexpr QSize kHandleSize(56, 14);

// 每帧都要用，一样大时不复制。
QImage croppedTo(const QImage &image, const QRect &area)
{
    return area == image.rect() ? image : image.copy(area);
}

} // namespace

// 选区外的遮罩和选区的边框。选区里面是空的，鼠标的点击和滚动都交给下面的程序。
class ScrollCapture::Frame : public QWidget {
public:
    explicit Frame(const QRect &screen)
    {
        makeFloating(this, Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        setGeometry(screen);
    }

    void setSelection(const QRectF &selection)
    {
        m_selection = selection;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        QPainterPath outside;
        outside.addRect(rect());
        outside.addRect(m_selection);
        painter.setClipPath(outside);
        painter.fillRect(rect(), kDim);
        painter.setPen(QPen(kAccent, 1));
        painter.drawRect(m_selection.adjusted(-0.5, -0.5, 0.5, 0.5));
    }

private:
    QRectF m_selection;
};

// 选区一端的把手，拖动它微调长图的这一端。
class ScrollCapture::EdgeHandle : public QWidget {
public:
    EdgeHandle(const QString &name, std::function<void()> onPress, std::function<void(QPoint)> onDrag)
        : m_onPress(std::move(onPress))
        , m_onDrag(std::move(onDrag))
    {
        makeFloating(this, Qt::WindowDoesNotAcceptFocus);
        setObjectName(name);
    }

    void setDirection(Qt::Orientation direction)
    {
        const bool vertical = direction == Qt::Vertical;
        setFixedSize(vertical ? kHandleSize : kHandleSize.transposed());
        setCursor(vertical ? Qt::SizeVerCursor : Qt::SizeHorCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(kAccent, 1.5));
        painter.setBrush(Qt::white);
        const QRectF pill = QRectF(rect()).adjusted(1, 1, -1, -1);
        const qreal radius = std::min(pill.width(), pill.height()) / 2;
        painter.drawRoundedRect(pill, radius, radius);
        // 两条短线，表示可以拖动。
        const QPointF along = width() > height() ? QPointF(8, 0) : QPointF(0, 8);
        const QPointF across = width() > height() ? QPointF(0, 1.75) : QPointF(1.75, 0);
        for (const QPointF &offset : {across, -across})
            painter.drawLine(pill.center() + offset - along, pill.center() + offset + along);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton)
            return;
        m_pressPos = onScreen(event);
        m_onPress();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons().testFlag(Qt::LeftButton))
            m_onDrag(onScreen(event) - m_pressPos);
    }

private:
    QPoint onScreen(const QMouseEvent *event) const
    {
        return platform::positionOn(event->globalPosition(), screen()).toPoint();
    }

    std::function<void()> m_onPress;
    std::function<void(QPoint)> m_onDrag;
    // 窗口跟着鼠标移动，所以按全局坐标计算拖了多远。
    QPoint m_pressPos;
};

ScrollCapture::ScrollCapture(const QRect &screen, const QRectF &selection, qreal scale, Qt::Orientation direction,
                             const QList<QList<QAction *>> &toolbarItems, const QList<QAction *> &shortcuts)
    : m_screen(screen)
    , m_selection(selection)
    , m_scale(scale)
    , m_direction(direction)
    , m_stitcher(createStitcher())
    , m_frame(std::make_unique<Frame>(screen))
    , m_toolbarWindow(createPanelWindow(QStringLiteral("scrollToolbar")))
    , m_toolbar(new CaptureToolbar(toolbarItems, m_toolbarWindow.get()))
    // 选区占满屏幕时缩略图放在选区里面，鼠标要能滚动它下面的页面。
    , m_previewWindow(createPanelWindow(QStringLiteral("scrollPreview"),
                                        Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus))
    , m_preview(new ScrollPreview(m_previewWindow.get()))
{
    const auto createHandle = [this](const QString &name, bool isStart) {
        return std::make_unique<EdgeHandle>(
            name, [this] { m_pressSelection = m_selection; },
            [this, isStart](const QPoint &offset) { dragEdge(isStart, offset); });
    };
    m_startHandle = createHandle(QStringLiteral("scrollStart"), true);
    m_endHandle = createHandle(QStringLiteral("scrollEnd"), false);
    m_toolbarWindow->addActions(shortcuts);
    MouseKeys::enableIn(m_toolbarWindow.get());
    ui::addWindowShadow(m_toolbar);
    ui::addWindowShadow(m_preview);
}

ScrollCapture::~ScrollCapture() = default;

void ScrollCapture::start()
{
    m_frame->setSelection(m_selection);
    placeHandles();
    updatePanels();
    // 遮罩先显示，其他窗口在它上面。
    showFloating(m_frame.get());
    showFloating(m_startHandle.get());
    showFloating(m_endHandle.get());
    showFloating(m_toolbarWindow.get());
    // 继续截取时已经有内容，第一次要等第一帧到了再显示。
    if (!m_stitcher->isEmpty())
        showFloating(m_previewWindow.get());
    m_outsideClicks = platform::watchOutsideClicks(
        [this](Qt::MouseButton button, const QPoint &pos) {
            if (!m_screen.contains(pos))
                return;
            if (button == Qt::RightButton)
                emit backRequested(pos);
            else if (button == Qt::MiddleButton)
                emit pinRequested();
        },
        m_screen);
    startStream();
}

void ScrollCapture::activate()
{
    m_toolbarWindow->activateWindow();
}

void ScrollCapture::stop()
{
    m_stream.reset();
    m_outsideClicks.reset();
}

QList<QWidget *> ScrollCapture::windows() const
{
    return {m_previewWindow.get(), m_toolbarWindow.get(), m_startHandle.get(), m_endHandle.get(), m_frame.get()};
}

void ScrollCapture::setDirection(Qt::Orientation direction)
{
    m_scrolled += isVertical() ? QPoint(0, m_stitcher->offset()) : QPoint(m_stitcher->offset(), 0);
    m_direction = direction;
    m_stitcher = createStitcher();
    m_previewWindow->hide();
    placeHandles();
    startStream();
}

std::optional<LongImage> ScrollCapture::result() const
{
    if (m_stitcher->isEmpty())
        return std::nullopt;
    QImage image = m_stitcher->image();
    if (!isVertical())
        image = image.transformed(QTransform().rotate(-90));
    const QPointF start = isVertical() ? QPointF(0, m_stitcher->start()) : QPointF(m_stitcher->start(), 0);
    const QPointF across = isVertical() ? QPointF(m_selection.x(), 0) : QPointF(0, m_selection.y());
    return LongImage{
        .image = std::move(image),
        .direction = m_direction,
        .origin = across + (start + m_scrolled) / m_scale,
        .selection = m_selection,
        .viewStart = int(m_stitcher->viewStart() / m_scale),
        .stitcher = m_stitcher,
    };
}

std::pair<int, int> ScrollCapture::selectedRows() const
{
    const QRect pixels = toPixels(m_selection, m_scale);
    return isVertical() ? std::pair(pixels.y(), pixels.y() + pixels.height())
                        : std::pair(pixels.x(), pixels.x() + pixels.width());
}

std::shared_ptr<ScrollStitcher> ScrollCapture::createStitcher() const
{
    const auto [first, last] = selectedRows();
    return std::make_shared<ScrollStitcher>(first, last);
}

void ScrollCapture::startStream()
{
    // 沿滚动方向截取整块屏幕，拖动两端时才有旁边的内容可以补。
    const QRect selected = m_selection.toAlignedRect();
    const QRect area = isVertical() ? QRect(selected.x(), 0, selected.width(), m_screen.height())
                                    : QRect(0, selected.y(), m_screen.width(), selected.height());
    m_stream = platform::startScreenStream(
        area.translated(m_screen.topLeft()), [this](const QImage &frame) { addFrame(frame); },
        [this](const QString &reason) {
            m_preview->setMessage(reason);
            updatePanels();
            showFloating(m_previewWindow.get());
        });
}

void ScrollCapture::addFrame(const QImage &frame)
{
    // 截到的是整数个逻辑像素，选区的边在一个逻辑像素的中间时，去掉外面多出来的。
    const QRect part =
        toPixels(m_selection, m_scale).translated(-toPixels(m_selection.toAlignedRect(), m_scale).topLeft());
    const QImage selected = isVertical()
        ? croppedTo(frame, QRect(part.x(), 0, part.width(), frame.height()))
        : croppedTo(frame, QRect(0, part.y(), frame.width(), part.height())).transformed(QTransform().rotate(90));
    const bool joined = m_stitcher->add(selected);
    m_preview->setMessage(joined ? QString() : tr("longCapture.tooFast"));
    updatePanels();
    if (!m_previewWindow->isVisible())
        showFloating(m_previewWindow.get());
}

void ScrollCapture::dragEdge(bool isStart, const QPoint &offset)
{
    qreal first = along(m_pressSelection.topLeft());
    qreal last = along(m_pressSelection.bottomRight());
    const qreal minLength = std::min<qreal>(kMinLength, last - first);
    if (isStart) {
        first = std::clamp(first + along(offset), 0.0, last - minLength);
    } else {
        const qreal limit = isVertical() ? m_screen.height() : m_screen.width();
        last = std::clamp(last + along(offset), first + minLength, limit);
    }
    m_selection = isVertical() ? QRectF(m_selection.x(), first, m_selection.width(), last - first)
                               : QRectF(first, m_selection.y(), last - first, m_selection.height());
    if (isStart)
        m_stitcher->setTop(selectedRows().first);
    else
        m_stitcher->setBottom(selectedRows().second);
    m_frame->setSelection(m_selection);
    placeHandles();
    updatePanels();
}

void ScrollCapture::updatePanels()
{
    const QRect selection = m_selection.toAlignedRect();
    const QRect toolbar(panelPosition(m_toolbar->size(), selection, m_screen.size()), m_toolbar->size());
    m_toolbarWindow->setGeometry(toolbar.translated(m_screen.topLeft()));
    const QRect area = previewArea(ScrollPreview::minimumSpace(), selection, toolbar, m_direction, m_screen.size());
    if (!m_stitcher->isEmpty()) {
        const auto [first, last] = selectedRows();
        m_preview->showImage(*m_stitcher, m_direction, m_stitcher->viewStart(), last - first, area.size());
    }
    const QPoint preview = nearestPosition(m_preview->size(), selection.topLeft(), area);
    m_previewWindow->setGeometry(QRect(m_screen.topLeft() + preview, m_preview->size()));
}

void ScrollCapture::placeHandles()
{
    const QRect selection = m_selection.toAlignedRect();
    for (EdgeHandle *handle : {m_startHandle.get(), m_endHandle.get()}) {
        handle->setDirection(m_direction);
        // 把手的中心在选区的边上，选区贴着屏幕边缘时整个留在屏幕里。
        QRect place(QPoint(), handle->size());
        place.moveCenter(selection.center());
        const bool isStart = handle == m_startHandle.get();
        if (isVertical())
            place.moveTop((isStart ? selection.y() : selection.y() + selection.height()) - place.height() / 2);
        else
            place.moveLeft((isStart ? selection.x() : selection.x() + selection.width()) - place.width() / 2);
        place.moveTopLeft({std::clamp(place.x(), 0, m_screen.width() - place.width()),
                           std::clamp(place.y(), 0, m_screen.height() - place.height())});
        handle->move(m_screen.topLeft() + place.topLeft());
    }
}

} // namespace stasis
