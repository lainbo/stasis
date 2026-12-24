#include "capture/CaptureOverlay.h"

#include "capture/CaptureToolbar.h"
#include "capture/PanelLayout.h"
#include "capture/PropertyBar.h"
#include "capture/QrCodes.h"
#include "capture/ScrollPreview.h"
#include "capture/ScrollStitcher.h"
#include "capture/TargetPicker.h"
#include "capture/ToolState.h"

#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <utility>

namespace stasis {

namespace {

const QColor kLabelBackground(0, 0, 0, 180);
constexpr int kLabelGap = 6;
constexpr QSize kLabelPadding(6, 3);
// 触摸板每滑动这么多像素，预览的范围扩大或缩小一层。
constexpr int kTouchpadPixelsPerLevel = 30;
// 预览框的粗细。
constexpr int kPreviewBorder = 2;
// 鼠标滚轮每滚一格，长图翻过这么多逻辑像素。
constexpr int kScrollPerStep = 60;
// 显示比例是 100% 时，系统把多少像素算作一英寸。
#ifdef Q_OS_WIN
constexpr int kUnscaledDpi = 96;
#else
constexpr int kUnscaledDpi = 72;
#endif

// 选区外面看到的画面。
QImage dimmed(const QImage &screen)
{
    QImage image = screen.copy();
    QPainter(&image).fillRect(QRectF(QPointF(), image.deviceIndependentSize()), kDim);
    return image;
}

// patch 里和 screen 不同的部分。截图是 32 位像素。
platform::ImagePatch trimmed(const platform::ImagePatch &patch, const QImage &screen)
{
    QRect changed;
    for (int y = 0; y < patch.image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(patch.image.constScanLine(y));
        const auto *shown =
            reinterpret_cast<const QRgb *>(screen.constScanLine(patch.position.y() + y)) + patch.position.x();
        for (int x = 0; x < patch.image.width(); ++x) {
            if (line[x] != shown[x])
                changed |= QRect(x, y, 1, 1);
        }
    }
    if (changed.isEmpty())
        return {};
    return {patch.image.copy(changed), patch.position + changed.topLeft()};
}

} // namespace

CaptureOverlay::CaptureOverlay(const platform::ScreenFrame &frame, const QList<QList<QAction *>> &toolbarItems,
                               ToolState *tools, TargetPicker *picker)
    : AnnotationView(frame.image, tools, Qt::Window | Qt::NoDropShadowWindowHint)
    , m_pointer(trimmed(frame.pointer, frame.image))
    , m_dimmed(dimmed(frame.image))
    , m_selector(QRect(QPoint(0, 0), frame.geometry.size()))
    , m_picker(picker)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::CrossCursor);
    // 固定尺寸，否则在屏幕边缘按下鼠标时，macOS 会缩放这个窗口。
    setFixedSize(frame.geometry.size());
    move(frame.geometry.topLeft());
    setToolbarItems(toolbarItems);

    m_labelFont = font();
    m_labelFont.setPixelSize(12);

    m_preview = new ScrollPreview(this);
    m_preview->hide();
    connect(m_preview, &ScrollPreview::viewRequested, this,
            [this](qreal ratio) { setViewStart(qRound(ratio * lastViewStart())); });
    m_codes = new QrCodes(this);
    connect(m_codes, &QrCodes::found, this, &CaptureOverlay::updatePanels);
    connect(m_codes, &QrCodes::copyRequested, this, &CaptureOverlay::copyTextRequested);
    connect(m_codes, &QrCodes::openRequested, this, &CaptureOverlay::openRequested);
    connect(picker, &TargetPicker::previewChanged, this, &CaptureOverlay::onPreviewChanged);
}

CaptureOverlay::~CaptureOverlay() = default;

void CaptureOverlay::setSelection(const QRect &selection)
{
    if (m_long)
        return;
    m_selector.setRect(selection);
    onSelectionUpdated();
    updateCursor(mapFromGlobal(QCursor::pos()));
}

void CaptureOverlay::clearSelection()
{
    finishEditing();
    m_pressedOutside = false;
    m_selector.clear();
    clearAnnotations();
    if (m_long) {
        m_image = m_long->screen;
        // 原来的可能还用在以前的截图里，不能改。
        m_textures = std::make_shared<annotation::MosaicTextures>(m_image);
        m_long.reset();
        m_preview->hide();
        update();
    }
    onSelectionUpdated();
    updateCursor(mapFromGlobal(QCursor::pos()));
}

void CaptureOverlay::showLongImage(const LongImage &image)
{
    // 正在编辑的文字放开以后才能移动。
    finishEditing();
    m_annotations.translate((m_long ? m_long->origin : QPointF()) - image.origin);
    const QImage screen = m_long ? m_long->screen : m_image;
    m_image = image.image;
    m_long = {image.direction, image.stitcher, image.origin, image.viewStart, screen};
    m_textures->setSource(m_image);
    m_selector.setRect(image.selection);
    onSelectionUpdated();
    update();
}

void CaptureOverlay::togglePointer()
{
    if (m_pointer.image.isNull())
        return;
    for (int y = 0; y < m_pointer.image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(m_pointer.image.scanLine(y));
        auto *shown = reinterpret_cast<QRgb *>(m_image.scanLine(m_pointer.position.y() + y)) + m_pointer.position.x();
        std::swap_ranges(line, line + m_pointer.image.width(), shown);
    }
    m_dimmed = dimmed(m_image);
    m_textures->updateSource(m_image, pointerArea());
    updatePanels();
    update();
}

QRect CaptureOverlay::pointerArea() const
{
    const qreal scale = m_image.devicePixelRatio();
    return QRectF(QPointF(m_pointer.position) / scale, QSizeF(m_pointer.image.size()) / scale).toAlignedRect();
}

CaptureOverlay::Content CaptureOverlay::takeContent()
{
    finishAnnotating();
    return {geometry(), m_image, m_textures, m_selector.rect(), m_annotations, m_long, m_pointer};
}

void CaptureOverlay::showContent(const Content &content)
{
    m_long = content.longView;
    m_pointer = content.pointer;
    m_dimmed = dimmed(content.screen());
    m_selector.setRect(content.selection);
    replacePicture(content.image, content.textures, content.annotations);
    // 同一次截图改过几回时共用一份纹理，有没有显示指针各不相同。
    m_textures->updateSource(m_image, pointerArea());
    // 有长图时，updatePanels() 会再显示它。
    m_preview->hide();
    onSelectionUpdated();
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
}

QPoint CaptureOverlay::imageOffset() const
{
    if (!m_long)
        return {};
    const QPoint start = m_long->direction == Qt::Vertical ? QPoint(0, m_long->start) : QPoint(m_long->start, 0);
    return m_selector.rect().topLeft() - start;
}

QRect CaptureOverlay::exportedArea() const
{
    return m_long ? QRectF(QPointF(), m_image.deviceIndependentSize()).toAlignedRect() : m_selector.rect();
}

int CaptureOverlay::lastViewStart() const
{
    const QSize hidden = exportedArea().size() - m_selector.rect().size();
    return m_long->direction == Qt::Vertical ? hidden.height() : hidden.width();
}

void CaptureOverlay::setViewStart(int start)
{
    start = std::clamp(start, 0, lastViewStart());
    if (start == m_long->start)
        return;
    // 输入框不会被选区的边缘裁掉，翻走之前先结束编辑。
    finishEditing();
    m_long->start = start;
    updatePanels();
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
}

void CaptureOverlay::scrollLongImage(const QWheelEvent *event)
{
    // 触摸板给出滑动的像素数。鼠标滚轮只有上下，横向的长图也用它翻看。
    QPointF delta = event->pixelDelta();
    if (delta.isNull())
        delta = QPointF(event->angleDelta()) * kScrollPerStep / QWheelEvent::DefaultDeltasPerStep;
    const bool useX = m_long->direction == Qt::Horizontal && delta.x() != 0;
    setViewStart(m_long->start - qRound(useX ? delta.x() : delta.y()));
}

void CaptureOverlay::updatePreview(const QRect &panels)
{
    const QRect area = previewArea(ScrollPreview::minimumSpace(), m_selector.rect(), panels, m_long->direction, size());
    const QSize shown = toPixels(m_selector.rect()).size();
    m_preview->showImage(*m_long->stitcher, m_long->direction, qRound(m_long->start * imageScale()),
                         m_long->direction == Qt::Vertical ? shown.height() : shown.width(), area.size());
    m_preview->move(previewPosition(m_preview->size(), m_selector.rect(), area));
    m_preview->show();
}

RegionSelector::Handle CaptureOverlay::selectionHandleAt(const QPoint &pos) const
{
    using Handle = RegionSelector::Handle;
    // 长截图的范围在滚动时已经定好，不能再从边上调整。
    if (m_long)
        return m_selector.rect().contains(pos) ? Handle::Move : Handle::None;
    return m_selector.handleAt(pos);
}

bool CaptureOverlay::isFrameEdge(const QPoint &pos) const
{
    using Handle = RegionSelector::Handle;
    const Handle handle = selectionHandleAt(pos);
    return handle != Handle::None && handle != Handle::Move;
}

QCursor CaptureOverlay::frameCursor(const QPoint &pos) const
{
    return isSelectionFixed() ? Qt::ArrowCursor : RegionSelector::cursorFor(m_selector.handleAt(pos));
}

bool CaptureOverlay::isSelectionFixed() const
{
    // 长截图的范围在滚动时已经定好。
    return m_long || (!hasSelection() && !m_canReselect());
}

QImage CaptureOverlay::selectedImage() const
{
    QImage image = annotatedImage(toPixels(exportedArea()) & m_image.rect());
    // 和系统截图一样按缩放比例写入 DPI，Retina 截图在预览等应用里按屏幕上的大小显示。
    const int dotsPerMeter = qRound(m_image.devicePixelRatio() * kUnscaledDpi / 0.0254);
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
    else if (!m_previewFrame.isEmpty())
        paintPreview(painter, dirty);
}

void CaptureOverlay::paintSelection(QPainter &painter, const QRect &dirty)
{
    const QRect selection = m_selector.rect();
    if (const QRect bright = selection & dirty; !bright.isEmpty()) {
        const QRect area = bright.translated(-imageOffset());
        painter.drawImage(bright, m_image, toPixels(area));
        painter.save();
        painter.setClipRect(bright);
        painter.translate(imageOffset());
        paintAnnotations(painter, area);
        painter.restore();
    }

    // 边框画在选区外侧，不盖住会被截进去的像素。
    painter.setPen(QPen(kAccent, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(selection).adjusted(-0.5, -0.5, 0.5, 0.5));

    // 长截图的选区已经固定，不显示调整大小的方块。
    if (!m_long)
        paintResizeHandles(painter, selection);

    paintSizeLabel(painter, selection, sizeLabelText());

    paintSkeleton(painter);
}

void CaptureOverlay::paintPreview(QPainter &painter, const QRect &dirty)
{
    if (const QRect bright = m_previewFrame & dirty; !bright.isEmpty())
        painter.drawImage(bright, m_image, toPixels(bright));
    // 边框画在内侧，窗口铺满屏幕时也看得到。
    QPen pen(kAccent, kPreviewBorder);
    pen.setJoinStyle(Qt::MiterJoin);
    painter.setPen(pen);
    constexpr qreal inset = kPreviewBorder / 2.0;
    painter.drawRect(QRectF(m_previewFrame).adjusted(inset, inset, -inset, -inset));
    paintSizeLabel(painter, m_previewFrame, m_previewLabel);
}

void CaptureOverlay::paintSizeLabel(QPainter &painter, const QRect &framed, const QString &text) const
{
    const QRect labelRect = sizeLabelRect(framed, text);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kLabelBackground);
    painter.drawRoundedRect(labelRect, 4, 4);
    painter.setPen(Qt::white);
    painter.setFont(m_labelFont);
    painter.drawText(labelRect, Qt::AlignCenter, text);
}

void CaptureOverlay::pressFrame(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    if (isSelectionFixed())
        return;
    if (hasSelection() && m_selector.handleAt(pos) == RegionSelector::Handle::None) {
        m_pressedOutside = true;
        return;
    }
    // 远程控制软件发出的点击可能没有先移动鼠标。
    if (!hasSelection())
        m_picker->pointAt(event->globalPosition().toPoint());
    pressSelection(pos);
}

void CaptureOverlay::pressSelection(const QPoint &pos)
{
    // 松开时选中的就是按下时看到的范围。
    m_picker->freeze();
    m_selector.press(pos);
    if (!hasSelection()) {
        // 选区在另一块屏幕上时，也能在这里画出看不见的标注，不能带进新的选区。
        clearAnnotations();
        emit selectionStarted();
    }
    onSelectionUpdated();
}

bool CaptureOverlay::dragFrame(QMouseEvent *event)
{
    if (m_pressedOutside) {
        if (isJitter(event))
            return true;
        m_pressedOutside = false;
        if (m_canReselect())
            pressSelection(m_pressPos.toPoint());
    }
    if (m_selector.isDragging()) {
        if (!m_picker->target().isEmpty()) {
            if (isJitter(event))
                return true;
            m_picker->clear();
        }
        m_selector.move(event->position().toPoint());
        onSelectionUpdated();
        return true;
    }
    if (!hasSelection())
        m_picker->pointAt(event->globalPosition().toPoint());
    return false;
}

void CaptureOverlay::releaseFrame(QMouseEvent *event)
{
    if (std::exchange(m_pressedOutside, false)) {
        m_selector.extendTo(event->position().toPoint());
        updateCursor(event->position());
        onSelectionUpdated();
        return;
    }
    if (!m_selector.isDragging())
        return;
    if (const QRect preview = onScreen(m_picker->target()); !preview.isEmpty())
        m_selector.setRect(preview);
    m_selector.release();
    updateCursor(event->position());
    onSelectionUpdated();
    if (!hasSelection())
        m_picker->pointAt(event->globalPosition().toPoint());
}

void CaptureOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton)
        m_rightPressed = true;
    if (event->button() == Qt::MiddleButton && hasSelection() && !isOnPanel(event->position()))
        emit pinRequested();
    else
        AnnotationView::mousePressEvent(event);
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    // 松开时才处理。按下就关闭的话，下面的程序会收到松开右键的事件。
    // 长截图滚动时在下面的程序上按右键，会在松开之前回到这个窗口，那次松开不算。
    if (event->button() == Qt::RightButton && std::exchange(m_rightPressed, false) && !isOnPanel(event->position()))
        emit backRequested(event->globalPosition().toPoint());
    else
        AnnotationView::mouseReleaseEvent(event);
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    // 选中标注工具时双击也是在画标注，双击已有的标注是在选中它。
    if (event->button() == Qt::LeftButton && !isOnPanel(event->position()) && !m_tools->tool()
        && targetAt(event->position() - imageOffset()) == Target::Canvas
        && selectionHandleAt(event->position().toPoint()) == RegionSelector::Handle::Move)
        emit confirmRequested();
    else
        AnnotationView::mouseDoubleClickEvent(event);
}

void CaptureOverlay::wheelEvent(QWheelEvent *event)
{
    if (m_long)
        scrollLongImage(event);
    else if (!m_picker->target().isEmpty())
        m_picker->changeLevel(m_wheel.add(event, kTouchpadPixelsPerLevel));
    else
        AnnotationView::wheelEvent(event);
}

void CaptureOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Tab && !m_picker->target().isEmpty())
        m_picker->toggleElements();
    else
        AnnotationView::keyPressEvent(event);
}

void CaptureOverlay::updatePanels()
{
    const bool settled = hasSelection() && !m_selector.isDragging();
    if (settled) {
        placePanels(panelPosition(panelsSize(), frame(), size()));
        m_codes->find(m_image, toPixels(exportedArea()) & m_image.rect());
    } else {
        hidePanels();
    }
    // 选了标注工具时不显示，不挡住要画的地方。
    m_codes->place(imageOffset(), settled && !m_tools->tool() ? frame() : QRect());
    if (m_long)
        updatePreview(m_tools->tool() ? m_toolbar->geometry() | m_propertyBar->geometry() : m_toolbar->geometry());
}

QRect CaptureOverlay::onScreen(const QRect &rect) const
{
    return rect.translated(-geometry().topLeft()) & this->rect();
}

QString CaptureOverlay::sizeLabelText() const
{
    const QSize size = m_long ? m_image.size() : toPixels(m_selector.rect()).size();
    return QStringLiteral("%1 × %2").arg(size.width()).arg(size.height());
}

// 尺寸标签放在选区或预览框左上角的上方，上方放不下时放进里面。
QRect CaptureOverlay::sizeLabelRect(const QRect &framed, const QString &text) const
{
    const QSize size = QFontMetrics(m_labelFont).size(Qt::TextSingleLine, text) + kLabelPadding * 2;
    QPoint topLeft(framed.x(), framed.y() - kLabelGap - size.height());
    if (topLeft.y() < 0)
        topLeft = framed.topLeft() + QPoint(kLabelGap, kLabelGap);
    topLeft.setX(std::min(topLeft.x(), width() - size.width()));
    return QRect(topLeft, size);
}

// 选区的边框、把手和尺寸标签占用的范围，选区变化时只重绘这一块。
QRect CaptureOverlay::decorationBounds() const
{
    if (!hasSelection())
        return {};
    return m_selector.rect().adjusted(-kResizeHandleSize, -kResizeHandleSize, kResizeHandleSize, kResizeHandleSize)
        | sizeLabelRect(m_selector.rect(), sizeLabelText());
}

void CaptureOverlay::onPreviewChanged()
{
    const QRect frame = onScreen(m_picker->shown());
    QRegion decoration;
    if (!frame.isEmpty()) {
        const QRect pixels = toPixels(onScreen(m_picker->framed()));
        m_previewLabel = QStringLiteral("(%1, %2)  %3 × %4")
                             .arg(pixels.x())
                             .arg(pixels.y())
                             .arg(pixels.width())
                             .arg(pixels.height());
        decoration = QRegion(frame) - frame.adjusted(kPreviewBorder, kPreviewBorder, -kPreviewBorder, -kPreviewBorder);
        decoration |= sizeLabelRect(frame, m_previewLabel);
    }
    // 移动时每帧都会到这里。明暗没变的地方不重绘，框住整块屏幕时也跟得上刷新。
    update((QRegion(m_previewFrame) ^ frame) | m_previewDecoration | decoration);
    m_previewFrame = frame;
    m_previewDecoration = decoration;
}

void CaptureOverlay::onSelectionUpdated()
{
    m_textures->setSelection(exportedArea());
    const QRect bounds = decorationBounds();
    update(m_decorationBounds | bounds);
    m_decorationBounds = bounds;
    updatePanels();
    emit selectionChanged();
}

} // namespace stasis
