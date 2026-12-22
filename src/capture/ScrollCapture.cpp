#include "capture/ScrollCapture.h"

#include "capture/CaptureToolbar.h"
#include "capture/MouseKeys.h"
#include "capture/PanelLayout.h"
#include "capture/ScrollPreview.h"
#include "platform/Windowing.h"

#include <QMouseEvent>
#include <QPainter>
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

// 浮在屏幕最上层、没有标题栏的透明窗口。
void makeFloating(QWidget *window, Qt::WindowFlags flags = {})
{
    window->setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint
                           | flags);
    window->setAttribute(Qt::WA_TranslucentBackground);
}

// 装面板的窗口。半透明的顶层窗口不画样式表背景，所以面板是里面的子控件，窗口只露出圆角外的透明部分。
std::unique_ptr<QWidget> createPanelWindow(const QString &name, Qt::WindowFlags flags = {})
{
    auto window = std::make_unique<QWidget>();
    makeFloating(window.get(), flags);
    window->setObjectName(name);
    return window;
}

void showFloating(QWidget *window)
{
    platform::prepareOverlayWindow(window);
    window->show();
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

    void setSelection(const QRect &selection)
    {
        m_selection = selection;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setClipRegion(QRegion(rect()) - m_selection);
        painter.fillRect(rect(), kDim);
        painter.setPen(QPen(kAccent, 1));
        painter.drawRect(QRectF(m_selection).adjusted(-0.5, -0.5, 0.5, 0.5));
    }

private:
    QRect m_selection;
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
        m_pressPos = event->globalPosition().toPoint();
        m_onPress();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons().testFlag(Qt::LeftButton))
            m_onDrag(event->globalPosition().toPoint() - m_pressPos);
    }

private:
    std::function<void()> m_onPress;
    std::function<void(QPoint)> m_onDrag;
    // 窗口跟着鼠标移动，所以按全局坐标计算拖了多远。
    QPoint m_pressPos;
};

ScrollCapture::ScrollCapture(const QRect &screen, const QRect &selection, qreal scale, Qt::Orientation direction,
                             const QList<QList<QAction *>> &toolbarItems)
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
    MouseKeys::enableIn(m_toolbarWindow.get());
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
    m_outsideClicks = platform::watchOutsideClicks([this](Qt::MouseButton button, const QPoint &pos) {
        if (!m_screen.contains(pos))
            return;
        if (button == Qt::RightButton)
            emit backRequested(pos);
        else
            emit pinRequested();
    });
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
    for (QWidget *window : std::initializer_list<QWidget *>{m_previewWindow.get(), m_toolbarWindow.get(),
                                                            m_startHandle.get(), m_endHandle.get(), m_frame.get()})
        window->hide();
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

std::shared_ptr<ScrollStitcher> ScrollCapture::createStitcher() const
{
    const int first = along(m_selection.topLeft());
    const int length = isVertical() ? m_selection.height() : m_selection.width();
    return std::make_shared<ScrollStitcher>(toPixels(first), toPixels(first + length));
}

void ScrollCapture::startStream()
{
    // 沿滚动方向截取整块屏幕，拖动两端时才有旁边的内容可以补。
    const QRect area = isVertical() ? QRect(m_selection.x(), 0, m_selection.width(), m_screen.height())
                                    : QRect(0, m_selection.y(), m_screen.width(), m_selection.height());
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
    const bool joined = m_stitcher->add(isVertical() ? frame : frame.transformed(QTransform().rotate(90)));
    m_preview->setMessage(joined ? QString() : tr("滚得太快，接不上了。往回滚一点，再慢慢滚"));
    updatePanels();
    if (!m_previewWindow->isVisible())
        showFloating(m_previewWindow.get());
}

void ScrollCapture::dragEdge(bool isStart, const QPoint &offset)
{
    int first = along(m_pressSelection.topLeft());
    int last = first + (isVertical() ? m_pressSelection.height() : m_pressSelection.width());
    const int minLength = std::min(kMinLength, last - first);
    if (isStart) {
        first = std::clamp(first + along(offset), 0, last - minLength);
        m_stitcher->setTop(toPixels(first));
    } else {
        const int limit = isVertical() ? m_screen.height() : m_screen.width();
        last = std::clamp(last + along(offset), first + minLength, limit);
        m_stitcher->setBottom(toPixels(last));
    }
    m_selection = isVertical() ? QRect(m_selection.x(), first, m_selection.width(), last - first)
                               : QRect(first, m_selection.y(), last - first, m_selection.height());
    m_frame->setSelection(m_selection);
    placeHandles();
    updatePanels();
}

void ScrollCapture::updatePanels()
{
    const QRect toolbar(panelPosition(m_toolbar->size(), m_selection, m_screen.size()), m_toolbar->size());
    m_toolbarWindow->setGeometry(toolbar.translated(m_screen.topLeft()));
    const QRect area = previewArea(ScrollPreview::minimumSpace(), m_selection, toolbar, m_direction, m_screen.size());
    if (!m_stitcher->isEmpty()) {
        const int length = toPixels(isVertical() ? m_selection.height() : m_selection.width());
        m_preview->showImage(*m_stitcher, m_direction, m_stitcher->viewStart(), length, area.size());
    }
    const QPoint preview = previewPosition(m_preview->size(), m_selection, area);
    m_previewWindow->setGeometry(QRect(m_screen.topLeft() + preview, m_preview->size()));
}

void ScrollCapture::placeHandles()
{
    for (EdgeHandle *handle : {m_startHandle.get(), m_endHandle.get()}) {
        handle->setDirection(m_direction);
        // 把手的中心在选区的边上，选区贴着屏幕边缘时整个留在屏幕里。
        QRect place(QPoint(), handle->size());
        place.moveCenter(m_selection.center());
        const bool isStart = handle == m_startHandle.get();
        if (isVertical())
            place.moveTop((isStart ? m_selection.y() : m_selection.y() + m_selection.height()) - place.height() / 2);
        else
            place.moveLeft((isStart ? m_selection.x() : m_selection.x() + m_selection.width()) - place.width() / 2);
        place.moveTopLeft({std::clamp(place.x(), 0, m_screen.width() - place.width()),
                           std::clamp(place.y(), 0, m_screen.height() - place.height())});
        handle->move(m_screen.topLeft() + place.topLeft());
    }
}

} // namespace stasis
