#include "capture/CaptureOverlay.h"

#include "capture/CaptureToolbar.h"

#include <QFontMetrics>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>

#include <algorithm>
#include <array>

namespace stasis {

namespace {

const QColor kAccent(0x0A, 0x84, 0xFF);
const QColor kDim(0, 0, 0, 110);
const QColor kLabelBackground(0, 0, 0, 180);
constexpr int kHandleSize = 7;
constexpr int kLabelGap = 6;
constexpr QSize kLabelPadding(6, 3);

std::array<QPoint, 8> handleCenters(const QRect &rect)
{
    const int left = rect.x();
    const int top = rect.y();
    const int right = rect.x() + rect.width();
    const int bottom = rect.y() + rect.height();
    const int midX = (left + right) / 2;
    const int midY = (top + bottom) / 2;
    return {QPoint(left, top), QPoint(midX, top), QPoint(right, top), QPoint(right, midY),
            QPoint(right, bottom), QPoint(midX, bottom), QPoint(left, bottom), QPoint(left, midY)};
}

} // namespace

CaptureOverlay::CaptureOverlay(const platform::ScreenFrame &frame, const QList<QAction *> &actions)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint)
    , m_image(frame.image)
    , m_dimmed(frame.image.copy())
    , m_selector(QRect(QPoint(0, 0), frame.geometry.size()))
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setGeometry(frame.geometry);
    addActions(actions);

    QPainter(&m_dimmed).fillRect(QRectF(QPointF(), m_dimmed.deviceIndependentSize()), kDim);

    m_labelFont = font();
    m_labelFont.setPixelSize(12);

    m_toolbar = new CaptureToolbar(actions, this);
    m_toolbar->hide();
}

void CaptureOverlay::clearSelection()
{
    m_selector.clear();
    onSelectionUpdated();
}

QImage CaptureOverlay::selectedImage() const
{
    QImage image = m_image.copy(toPixels(m_selector.rect()));
    // 和系统截图一样按缩放比例写入 DPI，Retina 截图在预览等应用里按屏幕上的大小显示。
    const int dotsPerMeter = qRound(m_image.devicePixelRatio() * 72 / 0.0254);
    image.setDotsPerMeterX(dotsPerMeter);
    image.setDotsPerMeterY(dotsPerMeter);
    return image;
}

void CaptureOverlay::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    const QRect dirty = event->rect();
    painter.drawImage(dirty, m_dimmed, toPixels(dirty));
    if (hasSelection())
        paintSelection(painter, dirty);
}

void CaptureOverlay::paintSelection(QPainter &painter, const QRect &dirty)
{
    const QRect selection = m_selector.rect();
    if (const QRect bright = selection & dirty; !bright.isEmpty())
        painter.drawImage(bright, m_image, toPixels(bright));

    // 边框画在选区外侧，不盖住会被截进去的像素。
    painter.setPen(QPen(kAccent, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(selection).adjusted(-0.5, -0.5, 0.5, 0.5));

    painter.setBrush(Qt::white);
    for (const QPoint &center : handleCenters(selection)) {
        painter.drawRect(QRectF(center.x() - kHandleSize / 2.0, center.y() - kHandleSize / 2.0,
                                kHandleSize, kHandleSize));
    }

    const QString text = sizeLabelText();
    const QRect labelRect = sizeLabelRect(text);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kLabelBackground);
    painter.drawRoundedRect(labelRect, 4, 4);
    painter.setPen(Qt::white);
    painter.setFont(m_labelFont);
    painter.drawText(labelRect, Qt::AlignCenter, text);
}

void CaptureOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        if (hasSelection())
            clearSelection();
        else
            emit cancelRequested();
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;

    m_selector.press(event->position().toPoint());
    if (!hasSelection())
        emit selectionStarted();
    onSelectionUpdated();
}

void CaptureOverlay::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    if (m_selector.isDragging()) {
        m_selector.move(pos);
        onSelectionUpdated();
        return;
    }
    if (const auto shape = RegionSelector::cursorFor(m_selector.handleAt(pos)); cursor().shape() != shape)
        setCursor(shape);
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || !m_selector.isDragging())
        return;
    m_selector.release();
    setCursor(RegionSelector::cursorFor(m_selector.handleAt(event->position().toPoint())));
    onSelectionUpdated();
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Qt 只把双击的第二次按下作为双击事件发送，不是确认的双击要按普通按下处理，否则快速连点会丢掉一次。
    if (event->button() == Qt::LeftButton
        && m_selector.handleAt(event->position().toPoint()) == RegionSelector::Handle::Move)
        emit confirmRequested();
    else
        mousePressEvent(event);
}

QRect CaptureOverlay::toPixels(const QRect &rect) const
{
    const qreal dpr = m_image.devicePixelRatio();
    const int left = qRound(rect.x() * dpr);
    const int top = qRound(rect.y() * dpr);
    const int right = qRound((rect.x() + rect.width()) * dpr);
    const int bottom = qRound((rect.y() + rect.height()) * dpr);
    return QRect(left, top, right - left, bottom - top);
}

QString CaptureOverlay::sizeLabelText() const
{
    const QSize size = toPixels(m_selector.rect()).size();
    return QStringLiteral("%1 × %2").arg(size.width()).arg(size.height());
}

// 尺寸标签放在选区左上角的上方，上方放不下时放进选区里。
QRect CaptureOverlay::sizeLabelRect(const QString &text) const
{
    const QRect selection = m_selector.rect();
    const QSize size = QFontMetrics(m_labelFont).size(Qt::TextSingleLine, text) + kLabelPadding * 2;
    QPoint topLeft(selection.x(), selection.y() - kLabelGap - size.height());
    if (topLeft.y() < 0)
        topLeft = selection.topLeft() + QPoint(kLabelGap, kLabelGap);
    topLeft.setX(std::min(topLeft.x(), width() - size.width()));
    return QRect(topLeft, size);
}

// 选区的边框、把手和尺寸标签占用的范围，选区变化时只重绘这一块。
QRect CaptureOverlay::decorationBounds() const
{
    if (!hasSelection())
        return {};
    return m_selector.rect().adjusted(-kHandleSize, -kHandleSize, kHandleSize, kHandleSize)
         | sizeLabelRect(sizeLabelText());
}

void CaptureOverlay::onSelectionUpdated()
{
    const QRect bounds = decorationBounds();
    update(m_decorationBounds | bounds);
    m_decorationBounds = bounds;

    const bool showToolbar = hasSelection() && !m_selector.isDragging();
    if (showToolbar)
        m_toolbar->placeNear(m_selector.rect());
    m_toolbar->setVisible(showToolbar);
    emit selectionChanged();
}

} // namespace stasis
