#include "capture/CaptureOverlay.h"

#include "annotation/TextAnnotation.h"
#include "capture/CaptureToolbar.h"
#include "capture/DrawingCursor.h"
#include "capture/PanelLayout.h"
#include "capture/PropertyBar.h"
#include "capture/ScrollPreview.h"
#include "capture/ScrollStitcher.h"
#include "capture/TargetPicker.h"
#include "capture/ToolState.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"
#include "ui/TextEditor.h"

#include <QApplication>
#include <QColorSpace>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPixmap>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <optional>

namespace stasis {

namespace {

const QColor kLabelBackground(0, 0, 0, 180);
constexpr int kHandleSize = 7;
constexpr int kLabelGap = 6;
constexpr QSize kLabelPadding(6, 3);
// 工具栏和下面二级菜单的间距。
constexpr int kPropertyBarGap = 4;
// 触摸板每滑动这么多像素，粗细改变 1。
constexpr int kTouchpadPixelsPerWidth = 10;
// 触摸板每滑动这么多像素，预览的范围扩大或缩小一层。
constexpr int kTouchpadPixelsPerLevel = 30;
// 预览框的粗细。
constexpr int kPreviewBorder = 2;
// 滚轮每滚一格，遮罩的深浅改变这么多。
constexpr int kDimmingPerStep = 5;
// 鼠标滚轮每滚一格，长图翻过这么多逻辑像素。
constexpr int kScrollPerStep = 60;
// 绘图引擎一次最多画 32767 像素宽或高的图片，更大的长图分块画。
constexpr int kPaintBlock = 8192;

std::array<QPoint, 8> handleCenters(const QRect &rect)
{
    const int left = rect.x();
    const int top = rect.y();
    const int right = rect.x() + rect.width();
    const int bottom = rect.y() + rect.height();
    const int midX = (left + right) / 2;
    const int midY = (top + bottom) / 2;
    return {QPoint(left, top),     QPoint(midX, top),    QPoint(right, top),   QPoint(right, midY),
            QPoint(right, bottom), QPoint(midX, bottom), QPoint(left, bottom), QPoint(left, midY)};
}

} // namespace

CaptureOverlay::CaptureOverlay(const platform::ScreenFrame &frame, const QList<QList<QAction *>> &toolbarItems,
                               ToolState *tools, TargetPicker *picker)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint)
    , m_image(frame.image)
    , m_dimmed(frame.image.copy())
    , m_toDisplay(ui::fromSRgb(frame.image.colorSpace()))
    , m_selector(QRect(QPoint(0, 0), frame.geometry.size()))
    , m_textures(frame.image)
    , m_tools(tools)
    , m_picker(picker)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    // 固定尺寸，否则在屏幕边缘按下鼠标时，macOS 会缩放这个窗口。
    setFixedSize(frame.geometry.size());
    move(frame.geometry.topLeft());
    for (const QList<QAction *> &item : toolbarItems)
        addActions(item);

    QPainter(&m_dimmed).fillRect(QRectF(QPointF(), m_dimmed.deviceIndependentSize()), kDim);

    m_labelFont = font();
    m_labelFont.setPixelSize(12);

    // 先于工具栏和二级菜单创建，重叠时它们在上面。
    m_editor = std::make_unique<ui::TextEditor>(this);
    connect(m_editor.get(), &ui::TextEditor::edited, this,
            [this] { updateAnnotations(m_annotations.layoutSelectedText(visibleArea())); });
    connect(m_editor.get(), &ui::TextEditor::finishRequested, this, &CaptureOverlay::finishEditing);

    m_toolbar = new CaptureToolbar(toolbarItems, this);
    m_toolbar->hide();
    // 二级菜单先于本窗口连接工具切换的信号：换好按钮、算好尺寸后，本窗口再摆放它。
    m_propertyBar = new PropertyBar(tools, m_toDisplay, this);
    m_propertyBar->hide();
    m_preview = new ScrollPreview(this);
    m_preview->hide();
    connect(m_preview, &ScrollPreview::viewRequested, this,
            [this](qreal ratio) { setViewStart(qRound(ratio * lastViewStart())); });
    connect(tools, &ToolState::toolChanged, this, &CaptureOverlay::onToolChanged);
    connect(tools, &ToolState::styleChanged, this, &CaptureOverlay::onStyleChanged);
    connect(tools, &ToolState::brushChanged, this, [this] {
        if (m_tools->isBrush())
            updateAnnotations(m_annotations.deselect());
        m_wheelRemainder = 0;
        updateCursor(mapFromGlobal(QCursor::pos()));
        updatePanels();
    });
    connect(tools, &ToolState::dimmingChanged, this, qOverload<>(&QWidget::update));
    connect(picker, &TargetPicker::previewChanged, this, &CaptureOverlay::onPreviewChanged);
}

CaptureOverlay::~CaptureOverlay() = default;

void CaptureOverlay::clearSelection()
{
    finishEditing();
    m_selector.clear();
    m_annotations.clear();
    onSelectionUpdated();
}

void CaptureOverlay::deleteSelectedAnnotation()
{
    updateAnnotations(m_annotations.removeSelected());
}

void CaptureOverlay::showLongImage(const LongImage &image)
{
    // 正在编辑的文字放开以后才能移动。
    finishEditing();
    m_annotations.translate((m_long ? m_long->origin : QPointF()) - image.origin);
    m_image = image.image;
    m_long = {image.direction, image.stitcher, image.origin, image.viewStart};
    m_textures.setSource(m_image);
    m_selector.setRect(image.selection);
    onSelectionUpdated();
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

QImage CaptureOverlay::selectedImage() const
{
    const QRect pixels = toPixels(exportedArea()) & m_image.rect();
    QImage image = m_image.copy(pixels);
    const qreal dpr = image.devicePixelRatio();
    for (int y = 0; y < image.height(); y += kPaintBlock) {
        for (int x = 0; x < image.width(); x += kPaintBlock) {
            const QSize size = QSize(kPaintBlock, kPaintBlock).boundedTo(image.size() - QSize(x, y));
            QImage block(image.scanLine(y) + qsizetype(x) * image.depth() / 8, size.width(), size.height(),
                         image.bytesPerLine(), image.format());
            block.setDevicePixelRatio(dpr);
            // 这一块从 origin 开始，标注的坐标从截图画面的左上角算起。
            const QPointF origin = QPointF(pixels.topLeft() + QPoint(x, y)) / dpr;
            QPainter painter(&block);
            painter.translate(-origin);
            paintAnnotations(painter, QRectF(origin, QSizeF(size) / dpr).toAlignedRect());
        }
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
    if (!m_long) {
        painter.setBrush(Qt::white);
        for (const QPoint &center : handleCenters(selection)) {
            painter.drawRect(
                QRectF(center.x() - kHandleSize / 2.0, center.y() - kHandleSize / 2.0, kHandleSize, kHandleSize));
        }
    }

    paintSizeLabel(painter, selection, sizeLabelText());

    // 骨架在选区外也显示，标注的端点落在选区外时仍然可以拖动。
    painter.translate(imageOffset());
    m_annotations.paintSkeleton(painter, kAccent);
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

void CaptureOverlay::paintAnnotations(QPainter &painter, const QRect &area) const
{
    m_annotations.paintMask(painter, area, m_tools->dimming());
    m_annotations.paint(painter, m_toDisplay);
}

bool CaptureOverlay::isOnPanel(const QPointF &pos) const
{
    return childAt(pos.toPoint());
}

CaptureOverlay::Target CaptureOverlay::targetAt(const QPointF &pos) const
{
    using Handle = RegionSelector::Handle;

    const auto annotationHandle = m_annotations.handleAt(pos);
    if (annotationHandle && annotationHandle->kind != annotation::Handle::Kind::Rotate)
        return Target::AnnotationHandle;
    // 标注可以从别处拖动或旋转，和选区的边重叠的地方留给选区。
    const Handle handle = selectionHandleAt(pos.toPoint() + imageOffset());
    if (handle != Handle::None && handle != Handle::Move)
        return Target::SelectionEdge;
    // 涂抹时即使从已有标注上起笔，也要画出新的一笔。
    if (m_tools->isBrush())
        return Target::Canvas;
    if (annotationHandle)
        return Target::AnnotationHandle;
    return m_annotations.hasItemAt(pos, visibleArea()) ? Target::AnnotationBody : Target::Canvas;
}

void CaptureOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || isOnPanel(event->position()))
        return;
    const QPointF pos = event->position() - imageOffset();
    const auto tool = m_tools->tool();
    const Target target = targetAt(pos);
    const bool onSelected = m_annotations.isSelectedAt(pos, visibleArea());
    m_pressPos = pos;
    m_clickDeselects = m_annotations.selected();
    m_editOnRelease = target == Target::AnnotationBody && onSelected && m_annotations.selectedText();
    // 拖动正在编辑的框或它的手柄时继续编辑，点别的地方就结束。
    const bool wasEditing = m_editor->isActive();
    if (target != Target::AnnotationHandle && !m_editOnRelease)
        finishEditing();
    // 二级菜单里的输入框或滑杆正在接收按键时，点截图后按键回到截图窗口。
    if (QWidget *control = focusWidget(); control && !m_editor->isActive())
        control->clearFocus();

    if (target == Target::AnnotationHandle || target == Target::AnnotationBody) {
        updateAnnotations(m_annotations.press(pos, visibleArea()));
        // 工具换成选中标注的类型和样式，二级菜单显示的就是它，之后的调整也从它现在的样式开始。
        if (tool) {
            m_tools->setTool(toolOf(*m_annotations.selected()));
            m_tools->setStyle(m_annotations.selected()->style());
        }
        return;
    }
    if (target == Target::Canvas) {
        if (tool) {
            if (m_tools->isBrush()) {
                auto stroke = std::make_unique<annotation::MosaicStroke>(m_tools->style(), pos, m_textures);
                updateAnnotations(m_annotations.beginStroke(std::move(stroke), pos));
            } else {
                updateAnnotations(m_annotations.begin(createAnnotation(*tool, m_tools->style(), pos, m_textures), pos));
                m_editOnRelease = tool == Tool::Text;
            }
            showDrawingCursor();
            return;
        }
        updateAnnotations(m_annotations.deselect());
        // 只是要结束编辑，或者选区已经固定，不移动选区，也不重新框选。
        if (wasEditing || m_long)
            return;
    }

    // 远程控制软件发出的点击可能没有先移动鼠标。
    if (!hasSelection())
        m_picker->pointAt(event->globalPosition().toPoint());
    // 松开时选中的就是按下时看到的范围。
    m_picker->freeze();
    m_selector.press(pos.toPoint());
    if (!hasSelection()) {
        // 开始框选新的区域，原来选区上的标注一起作废。
        m_annotations.clear();
        emit selectionStarted();
    }
    onSelectionUpdated();
}

void CaptureOverlay::mouseMoveEvent(QMouseEvent *event)
{
    platform::refreshCursor();
    const QPointF pos = event->position() - imageOffset();
    if (m_annotations.isDragging()) {
        // 点选中的文字时，手抖了一两个像素不算拖动。
        if (m_editOnRelease && !m_annotations.isDrawing()) {
            if ((pos - m_pressPos).manhattanLength() < QApplication::startDragDistance())
                return;
            m_editOnRelease = false;
        }
        updateAnnotations(m_annotations.dragTo(pos, event->modifiers().testFlag(Qt::ShiftModifier)));
        if (const auto handle = m_annotations.rotatingHandle())
            setCursor(handleCursor(*handle));
        // 拖动手柄改了圆角时，二级菜单里的数值跟着变。
        if (m_tools->tool() && m_annotations.selected())
            m_tools->setStyle(m_annotations.selected()->style());
        return;
    }
    if (m_selector.isDragging()) {
        // 点选预览的范围时，手抖了几个像素不算拖动。
        if (!m_picker->target().isEmpty()) {
            if ((pos - m_pressPos).manhattanLength() < QApplication::startDragDistance())
                return;
            m_picker->clear();
        }
        m_selector.move(pos.toPoint());
        onSelectionUpdated();
        return;
    }
    if (!hasSelection())
        m_picker->pointAt(event->globalPosition().toPoint());
    updateCursor(event->position());
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_annotations.isDragging()) {
        if (m_tools->isBrush())
            updateAnnotations(m_annotations.dragTo(event->position() - imageOffset(), false));
        const bool drawing = m_annotations.isDrawing();
        updateAnnotations(m_annotations.finish(visibleArea()));
        if (m_editOnRelease && drawing && m_clickDeselects && m_annotations.selectedText()->hasAutoWidth())
            deleteSelectedAnnotation();
        else if (m_editOnRelease)
            startEditing();
        updateCursor(event->position());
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

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (isOnPanel(event->position()))
        return;
    // Qt 只把双击的第二次按下作为双击事件发送，不是确认的双击要按普通按下处理，否则快速连点会丢掉一次。
    // 选中标注工具时双击也是在画标注，双击已有的标注是在选中它。
    if (event->button() == Qt::LeftButton && !m_tools->tool()
        && targetAt(event->position() - imageOffset()) == Target::Canvas
        && selectionHandleAt(event->position().toPoint()) == RegionSelector::Handle::Move)
        emit confirmRequested();
    else
        mousePressEvent(event);
}

void CaptureOverlay::wheelEvent(QWheelEvent *event)
{
    if (m_long) {
        scrollLongImage(event);
        return;
    }
    if (!m_picker->target().isEmpty()) {
        m_picker->changeLevel(wheelSteps(event, kTouchpadPixelsPerLevel));
        return;
    }
    if (!m_tools->tool())
        return;
    const int steps = wheelSteps(event, kTouchpadPixelsPerWidth);
    if (steps == 0)
        return;
    if (m_tools->tool() == Tool::Spotlight)
        m_tools->setDimming(m_tools->dimming() + steps * kDimmingPerStep);
    else if (m_tools->hasBlockSize() && !m_tools->isBrush())
        m_tools->setBlockSize(m_tools->style().blockSize + steps);
    else
        m_tools->setWidth(m_tools->style().width + steps);
    // 滚轮调的就是滑杆的数值，接着也可以用方向键微调。正在编辑文字时，滑杆会把焦点让给输入框。
    m_propertyBar->focusSlider();
}

int CaptureOverlay::wheelSteps(const QWheelEvent *event, int touchpadPixels)
{
    // 惯性滚动是手指离开触摸板后系统补发的，不算用户的调整。
    if (event->phase() == Qt::ScrollMomentum)
        return 0;
    // 触摸板的滑动带有滚动阶段，按滑动的像素计算；鼠标滚轮每格固定是 120。
    const bool touchpad = event->phase() != Qt::NoScrollPhase;
    int delta = touchpad ? event->pixelDelta().y() : event->angleDelta().y();
    // 打开“自然滚动”时系统把方向反了过来，这里还原成手指和滚轮的实际方向：向上是增加，向下是减少。
    if (event->inverted())
        delta = -delta;
    const int unit = touchpad ? touchpadPixels : QWheelEvent::DefaultDeltasPerStep;
    m_wheelRemainder += delta;
    const int steps = m_wheelRemainder / unit;
    m_wheelRemainder -= steps * unit;
    return steps;
}

void CaptureOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Shift && m_annotations.isDragging())
        updateAnnotations(m_annotations.setConstrained(true));
    else if (event->key() == Qt::Key_Tab && !m_picker->target().isEmpty())
        m_picker->toggleElements();
    else
        QWidget::keyPressEvent(event);
}

void CaptureOverlay::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Shift && m_annotations.isDragging())
        updateAnnotations(m_annotations.setConstrained(false));
    else
        QWidget::keyReleaseEvent(event);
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
    return m_selector.rect().adjusted(-kHandleSize, -kHandleSize, kHandleSize, kHandleSize)
        | sizeLabelRect(m_selector.rect(), sizeLabelText());
}

void CaptureOverlay::updateCursor(const QPointF &windowPos)
{
    const QPointF pos = windowPos - imageOffset();
    const Target target = targetAt(pos);
    // 选了标注工具时，在选区内外都可以开始画。
    if (target == Target::Canvas && m_tools->tool()) {
        showDrawingCursor();
        return;
    }
    const QCursor wanted = [&]() -> QCursor {
        switch (target) {
        case Target::AnnotationHandle:
            return handleCursor(*m_annotations.handleAt(pos));
        case Target::AnnotationBody:
            return Qt::SizeAllCursor;
        case Target::Canvas:
        case Target::SelectionEdge:
            break;
        }
        return m_long ? Qt::ArrowCursor : RegionSelector::cursorFor(m_selector.handleAt(pos.toPoint()));
    }();
    if (cursor() != wanted)
        setCursor(wanted);
}

QCursor CaptureOverlay::handleCursor(const annotation::Handle &handle) const
{
    using Kind = annotation::Handle::Kind;
    switch (handle.kind) {
    case Kind::Endpoint:
    case Kind::CornerRadius:
        return Qt::PointingHandCursor;
    case Kind::Rotate:
        return rotateCursor(handle.angle, m_image.devicePixelRatio());
    case Kind::Resize:
        break;
    }
    // 系统只有四种双箭头，取方向最接近的。从水平开始，每 45° 换一种，相反的方向是同一种。
    constexpr std::array shapes{Qt::SizeHorCursor, Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor};
    const int count = int(shapes.size());
    return shapes[(qRound(handle.angle / 45) % count + count) % count];
}

// 把鼠标指针换成准星。只在选中了工具时调用。
void CaptureOverlay::showDrawingCursor()
{
    if (m_tools->tool() == Tool::Text) {
        if (cursor() != Qt::IBeamCursor)
            setCursor(Qt::IBeamCursor);
        return;
    }
    // 画形状时要看清从哪个点拖起，用和框选截图区域时一样的十字。
    if (m_tools->drawsShape()) {
        if (cursor() != Qt::CrossCursor)
            setCursor(Qt::CrossCursor);
        return;
    }
    const annotation::Style &style = m_tools->style();
    std::optional<QColor> dotColor;
    // 正在画的线条已经显示了粗细和颜色，圆点会盖住它的末端，这时只显示短线。
    if (const ToolSpec &spec = toolSpec(*m_tools->tool()); m_tools->hasColor() && !m_annotations.isDragging()) {
        dotColor = m_toDisplay.map(style.color);
        dotColor->setAlphaF(spec.cursorDotOpacity);
    }

    const qreal dpr = m_image.devicePixelRatio();
    const int radius = drawingCursorRadius(style.width);
    QImage image(QSize(radius, radius) * 2 * dpr, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.setColorSpace(m_image.colorSpace());
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.translate(radius, radius);
    paintDrawingCursor(painter, style.width, dotColor);
    if (m_tools->isBrush() && !dotColor) {
        // 空心圆标出笔触边界，不挡住待遮盖的内容。
        painter.setBrush(Qt::NoBrush);
        for (const auto &[color, thickness] : {std::pair(Qt::white, 3), std::pair(Qt::black, 1)}) {
            painter.setPen(QPen(color, thickness));
            painter.drawEllipse(QPointF(), style.width / 2.0, style.width / 2.0);
        }
    }
    painter.end();

    if (image != m_drawingCursorImage) {
        m_drawingCursorImage = image;
        m_drawingCursor = QCursor(QPixmap::fromImage(image), radius, radius);
    }
    // 鼠标每移动一次都会到这里，已经是准星就不用再交给系统。
    if (cursor() != m_drawingCursor)
        setCursor(m_drawingCursor);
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
        const QPoint topLeft = panelPosition(size, m_selector.rect(), this->size());
        const int right = topLeft.x() + size.width();
        m_toolbar->move(right - m_toolbar->width(), topLeft.y());
        m_propertyBar->move(right - m_propertyBar->width(), topLeft.y() + m_toolbar->height() + kPropertyBarGap);
    }
    if (m_long) {
        const QRect panels = showProperties ? m_toolbar->geometry() | m_propertyBar->geometry() : m_toolbar->geometry();
        updatePreview(panels);
    }
    m_toolbar->setVisible(showToolbar);
    m_propertyBar->setVisible(showProperties);
}

void CaptureOverlay::startEditing()
{
    if (m_editor->isActive())
        return;
    m_editor->start(&m_annotations.selectedText()->document());
    m_propertyBar->setEditor(m_editor.get());
    updateAnnotations({});
}

void CaptureOverlay::finishEditing()
{
    if (!m_editor->isActive())
        return;
    m_propertyBar->setEditor(nullptr);
    m_editor->stop();
    if (m_annotations.selectedText()->isBlank())
        deleteSelectedAnnotation();
}

void CaptureOverlay::updateAnnotations(const QRectF &area)
{
    update(area.translated(imageOffset()).toAlignedRect());
    // 正在编辑的文字移动、换行或改了颜色，输入框跟着变。
    if (m_editor->isActive()) {
        m_editor->setGeometry(m_annotations.selectedText()->textRect().translated(imageOffset()));
        m_editor->setCaretColor(m_toDisplay.map(m_annotations.selected()->style().color));
    }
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
    m_textures.setSelection(exportedArea());
    const QRect bounds = decorationBounds();
    update(m_decorationBounds | bounds);
    m_decorationBounds = bounds;
    updatePanels();
    emit selectionChanged();
}

void CaptureOverlay::onToolChanged()
{
    // 选了工具时，选中的标注要和工具的类型、样式一致。类型不同或者收起了工具就取消选中。
    if (const auto *selected = m_annotations.selected(); selected && m_tools->tool() == toolOf(*selected)) {
        // 即使上次用的是画笔，重新选中马赛克矩形后也要显示矩形的编辑选项。
        if (m_tools->isBrush())
            m_tools->setBrush(false);
        m_tools->setStyle(selected->style());
    } else {
        finishEditing();
        updateAnnotations(m_annotations.deselect());
    }
    m_annotations.setSpotlightActive(m_tools->tool() == Tool::Spotlight);
    m_wheelRemainder = 0;
    updateCursor(mapFromGlobal(QCursor::pos()));
    updatePanels();
}

void CaptureOverlay::onStyleChanged()
{
    // 工具的样式同时作用于选中的标注。刚画完的标注就是选中的。
    updateAnnotations(m_annotations.setSelectedStyle(m_tools->style(), visibleArea()));
    if (m_tools->tool() == Tool::Mosaic)
        updatePanels();
    if (cursor() == m_drawingCursor)
        showDrawingCursor();
}

} // namespace stasis
