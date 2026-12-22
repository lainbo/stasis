#include "capture/CaptureOverlay.h"

#include "annotation/TextAnnotation.h"
#include "capture/CaptureToolbar.h"
#include "capture/DrawingCursor.h"
#include "capture/PropertyBar.h"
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
// 滚轮每滚一格，遮罩的深浅改变这么多。
constexpr int kDimmingPerStep = 5;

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
    , m_textures(frame.image)
    , m_tools(tools)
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
            [this] { updateAnnotations(m_annotations.layoutSelectedText(m_selector.rect())); });
    connect(m_editor.get(), &ui::TextEditor::finishRequested, this, &CaptureOverlay::finishEditing);

    m_toolbar = new CaptureToolbar(toolbarItems, this);
    m_toolbar->hide();
    // 二级菜单先于本窗口连接工具切换的信号：换好按钮、算好尺寸后，本窗口再摆放它。
    m_propertyBar = new PropertyBar(tools, m_toDisplay, this);
    m_propertyBar->hide();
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

QImage CaptureOverlay::selectedImage() const
{
    const QRect pixels = toPixels(m_selector.rect());
    QImage image = m_image.copy(pixels);
    {
        // 图片从选区左上角开始，标注的坐标是整个窗口的逻辑像素。
        QPainter painter(&image);
        painter.translate(-QPointF(pixels.topLeft()) / image.devicePixelRatio());
        paintAnnotations(painter, m_selector.rect());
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
        paintAnnotations(painter, bright);
        painter.restore();
    }

    // 边框画在选区外侧，不盖住会被截进去的像素。
    painter.setPen(QPen(kAccent, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(selection).adjusted(-0.5, -0.5, 0.5, 0.5));

    painter.setBrush(Qt::white);
    for (const QPoint &center : handleCenters(selection)) {
        painter.drawRect(
            QRectF(center.x() - kHandleSize / 2.0, center.y() - kHandleSize / 2.0, kHandleSize, kHandleSize));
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

    // 骨架在选区外也显示，标注的端点落在选区外时仍然可以拖动。
    m_annotations.paintSkeleton(painter, kAccent);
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
    const Handle handle = m_selector.handleAt(pos.toPoint());
    if (handle != Handle::None && handle != Handle::Move)
        return Target::SelectionEdge;
    // 涂抹时即使从已有标注上起笔，也要画出新的一笔。
    if (m_tools->isBrush())
        return Target::Canvas;
    if (annotationHandle)
        return Target::AnnotationHandle;
    return m_annotations.hasItemAt(pos, m_selector.rect()) ? Target::AnnotationBody : Target::Canvas;
}

void CaptureOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || isOnPanel(event->position()))
        return;
    const QPointF pos = event->position();
    const auto tool = m_tools->tool();
    const Target target = targetAt(pos);
    const bool onSelected = m_annotations.isSelectedAt(pos, m_selector.rect());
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
        updateAnnotations(m_annotations.press(pos, m_selector.rect()));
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
        // 只是要结束编辑，不移动选区，也不重新框选。
        if (wasEditing)
            return;
    }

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
    const QPointF pos = event->position();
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
        m_selector.move(pos.toPoint());
        onSelectionUpdated();
        return;
    }
    updateCursor(pos);
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_annotations.isDragging()) {
        if (m_tools->isBrush())
            updateAnnotations(m_annotations.dragTo(event->position(), false));
        const bool drawing = m_annotations.isDrawing();
        updateAnnotations(m_annotations.finish(m_selector.rect()));
        if (m_editOnRelease && drawing && m_clickDeselects && m_annotations.selectedText()->hasAutoWidth())
            deleteSelectedAnnotation();
        else if (m_editOnRelease)
            startEditing();
        updateCursor(event->position());
        return;
    }
    if (!m_selector.isDragging())
        return;
    m_selector.release();
    updateCursor(event->position());
    onSelectionUpdated();
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (isOnPanel(event->position()))
        return;
    // Qt 只把双击的第二次按下作为双击事件发送，不是确认的双击要按普通按下处理，否则快速连点会丢掉一次。
    // 选中标注工具时双击也是在画标注，双击已有的标注是在选中它。
    if (event->button() == Qt::LeftButton && !m_tools->tool() && targetAt(event->position()) == Target::Canvas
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

void CaptureOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Shift && m_annotations.isDragging())
        updateAnnotations(m_annotations.setConstrained(true));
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

void CaptureOverlay::updateCursor(const QPointF &pos)
{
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
        return RegionSelector::cursorFor(m_selector.handleAt(pos.toPoint()));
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
        const QPoint topLeft = panelPosition(size, m_selector.rect(), rect());
        const int right = topLeft.x() + size.width();
        m_toolbar->move(right - m_toolbar->width(), topLeft.y());
        m_propertyBar->move(right - m_propertyBar->width(), topLeft.y() + m_toolbar->height() + kPropertyBarGap);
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
    update(area.toAlignedRect());
    // 正在编辑的文字移动、换行或改了颜色，输入框跟着变。
    if (m_editor->isActive()) {
        m_editor->setGeometry(m_annotations.selectedText()->textRect());
        m_editor->setCaretColor(m_toDisplay.map(m_annotations.selected()->style().color));
    }
}

void CaptureOverlay::onSelectionUpdated()
{
    m_textures.setSelection(m_selector.rect());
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
    updateAnnotations(m_annotations.setSelectedStyle(m_tools->style(), m_selector.rect()));
    if (m_tools->tool() == Tool::Mosaic)
        updatePanels();
    if (cursor() == m_drawingCursor)
        showDrawingCursor();
}

} // namespace stasis
