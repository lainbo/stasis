#include "capture/CaptureOverlay.h"

#include "capture/CaptureToolbar.h"
#include "capture/PropertyBar.h"
#include "capture/ToolState.h"
#include "ui/Colors.h"

#include <QColorSpace>
#include <QCursor>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QWheelEvent>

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
// 工具栏和选区、屏幕边缘的间距。
constexpr int kPanelGap = 8;
// 工具栏和下面二级菜单的间距。
constexpr int kPropertyBarGap = 4;
// 触摸板每滑动这么多像素，粗细改变 1。
constexpr int kTouchpadPixelsPerWidth = 10;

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

// 工具栏（连同二级菜单）优先放在选区下方并与右边对齐；下方放不下就放到上方，上下都放不下就放进选区里。
QPoint panelPosition(const QSize &size, const QRect &selection, const QRect &area)
{
    const int selectionRight = selection.x() + selection.width();
    const int selectionBottom = selection.y() + selection.height();

    const int x = std::clamp(selectionRight - size.width(), kPanelGap, area.width() - kPanelGap - size.width());
    int y = selectionBottom + kPanelGap;
    if (y + size.height() > area.height()) {
        y = selection.y() - kPanelGap - size.height();
        if (y < 0)
            y = selectionBottom - kPanelGap - size.height();
    }
    return {x, y};
}

} // namespace

CaptureOverlay::CaptureOverlay(const platform::ScreenFrame &frame, const QList<QList<QAction *>> &toolbarItems,
                               ToolState *tools)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint)
    , m_image(frame.image)
    , m_dimmed(frame.image.copy())
    , m_toDisplay(ui::fromSRgb(frame.image.colorSpace()))
    , m_selector(QRect(QPoint(0, 0), frame.geometry.size()))
    , m_tools(tools)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setGeometry(frame.geometry);
    for (const QList<QAction *> &item : toolbarItems)
        addActions(item);

    QPainter(&m_dimmed).fillRect(QRectF(QPointF(), m_dimmed.deviceIndependentSize()), kDim);

    m_labelFont = font();
    m_labelFont.setPixelSize(12);

    m_toolbar = new CaptureToolbar(toolbarItems, this);
    m_toolbar->hide();
    // 二级菜单先于本窗口连接工具切换的信号：换好按钮、算好尺寸后，本窗口再摆放它。
    m_propertyBar = new PropertyBar(tools, m_toDisplay, this);
    m_propertyBar->hide();
    connect(tools, &ToolState::toolChanged, this, &CaptureOverlay::onToolChanged);
    connect(tools, &ToolState::styleChanged, this, &CaptureOverlay::onStyleChanged);
}

void CaptureOverlay::clearSelection()
{
    m_selector.clear();
    m_annotations.clear();
    onSelectionUpdated();
}

QImage CaptureOverlay::selectedImage() const
{
    const QRect pixels = toPixels(m_selector.rect());
    QImage image = m_image.copy(pixels);
    {
        // 图片从选区左上角开始，标注的坐标是整个窗口的逻辑像素。
        QPainter painter(&image);
        painter.translate(-QPointF(pixels.topLeft()) / image.devicePixelRatio());
        m_annotations.paint(painter, m_toDisplay);
    }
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
    if (const QRect bright = selection & dirty; !bright.isEmpty()) {
        painter.drawImage(bright, m_image, toPixels(bright));
        painter.save();
        painter.setClipRect(bright);
        m_annotations.paint(painter, m_toDisplay);
        painter.restore();
    }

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

    if (const auto tool = m_tools->tool()) {
        updateAnnotations(m_annotations.begin(createAnnotation(*tool, m_tools->style(), event->position())));
        return;
    }

    m_selector.press(event->position().toPoint());
    if (!hasSelection()) {
        // 开始框选新的区域，原来选区上的标注一起作废。
        m_annotations.clear();
        emit selectionStarted();
    }
    onSelectionUpdated();
}

void CaptureOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (m_annotations.isDrawing()) {
        updateAnnotations(m_annotations.dragTo(event->position()));
        return;
    }
    const QPoint pos = event->position().toPoint();
    if (m_selector.isDragging()) {
        m_selector.move(pos);
        onSelectionUpdated();
        return;
    }
    updateCursor(pos);
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_annotations.isDrawing()) {
        updateAnnotations(m_annotations.finish());
        return;
    }
    if (!m_selector.isDragging())
        return;
    m_selector.release();
    updateCursor(event->position().toPoint());
    onSelectionUpdated();
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Qt 只把双击的第二次按下作为双击事件发送，不是确认的双击要按普通按下处理，否则快速连点会丢掉一次。
    // 选中标注工具时，双击也是在画标注。
    if (event->button() == Qt::LeftButton && !m_tools->tool()
        && m_selector.handleAt(event->position().toPoint()) == RegionSelector::Handle::Move)
        emit confirmRequested();
    else
        mousePressEvent(event);
}

void CaptureOverlay::wheelEvent(QWheelEvent *event)
{
    // 惯性滚动是手指离开触摸板后系统补发的，不算用户的调整。
    if (!m_tools->tool() || event->phase() == Qt::ScrollMomentum)
        return;

    // 触摸板的滑动带有滚动阶段，按滑动的像素计算；鼠标滚轮每格固定是 120。
    const bool touchpad = event->phase() != Qt::NoScrollPhase;
    int delta = touchpad ? event->pixelDelta().y() : event->angleDelta().y();
    // 打开“自然滚动”时系统把方向反了过来，这里还原成手指和滚轮的实际方向：向上变粗，向下变细。
    if (event->inverted())
        delta = -delta;
    const int unit = touchpad ? kTouchpadPixelsPerWidth : QWheelEvent::DefaultDeltasPerStep;
    m_wheelRemainder += delta;
    const int steps = m_wheelRemainder / unit;
    m_wheelRemainder -= steps * unit;
    if (steps != 0)
        m_tools->setWidth(m_tools->style().width + steps);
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

// 选中标注工具时整个窗口都用十字指针画标注，否则按指针下的选区部位显示。
void CaptureOverlay::updateCursor(const QPoint &pos)
{
    const auto shape = m_tools->tool() ? Qt::CrossCursor : RegionSelector::cursorFor(m_selector.handleAt(pos));
    if (cursor().shape() != shape)
        setCursor(shape);
}

void CaptureOverlay::updatePanels()
{
    const bool showToolbar = hasSelection() && !m_selector.isDragging();
    const bool showProperties = showToolbar && m_tools->tool().has_value();
    if (showToolbar) {
        QSize size = m_toolbar->size();
        if (showProperties) {
            size = QSize(std::max(size.width(), m_propertyBar->width()),
                         size.height() + kPropertyBarGap + m_propertyBar->height());
        }
        const QPoint topLeft = panelPosition(size, m_selector.rect(), rect());
        const int right = topLeft.x() + size.width();
        m_toolbar->move(right - m_toolbar->width(), topLeft.y());
        m_propertyBar->move(right - m_propertyBar->width(), topLeft.y() + m_toolbar->height() + kPropertyBarGap);
    }
    m_toolbar->setVisible(showToolbar);
    m_propertyBar->setVisible(showProperties);
}

// 标注只显示在选区里，重绘范围也限制在选区内。
void CaptureOverlay::updateAnnotations(const QRectF &area)
{
    update(area.toAlignedRect() & m_selector.rect());
}

void CaptureOverlay::onSelectionUpdated()
{
    const QRect bounds = decorationBounds();
    update(m_decorationBounds | bounds);
    m_decorationBounds = bounds;
    updatePanels();
    emit selectionChanged();
}

void CaptureOverlay::onToolChanged()
{
    // 换了工具或者收起工具后，滚轮不再调整刚画的标注。
    m_annotations.releaseCurrent();
    m_wheelRemainder = 0;
    updateCursor(mapFromGlobal(QCursor::pos()));
    updatePanels();
}

void CaptureOverlay::onStyleChanged()
{
    // 粗细的设置同时作用于刚画的标注，所以画完后用滚轮或滑块都能调整它。
    updateAnnotations(m_annotations.setCurrentWidth(m_tools->style().width));
}

} // namespace stasis
