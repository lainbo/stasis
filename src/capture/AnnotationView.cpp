#include "capture/AnnotationView.h"

#include "annotation/TextAnnotation.h"
#include "capture/CaptureToolbar.h"
#include "capture/DrawingCursor.h"
#include "capture/MosaicRules.h"
#include "capture/MouseKeys.h"
#include "capture/PanelLayout.h"
#include "capture/PrivateContent.h"
#include "capture/PropertyBar.h"
#include "capture/RegionSelector.h"
#include "capture/Shortcuts.h"
#include "capture/ToolState.h"
#include "capture/ToolbarLayout.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"
#include "ui/Icon.h"
#include "ui/Motion.h"
#include "ui/TextEditor.h"

#include <QAction>
#include <QApplication>
#include <QColorSpace>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QWheelEvent>
#include <QtConcurrentRun>

#include <algorithm>
#include <array>
#include <optional>

namespace stasis {

namespace {

// 工具栏和下面二级菜单的间距。
constexpr int kMenuGap = 4;
// 触摸板每滑动这么多像素，粗细改变 1。
constexpr int kTouchpadPixelsPerWidth = 10;
// 滚轮每滚一格，遮罩的深浅改变这么多。
constexpr int kDimmingPerStep = 5;
// 滚轮、按键和拖动滑杆时，两次变化相隔不到这么久算连续的调整，单位是毫秒。
constexpr int kAdjustingPause = 500;
// 绘图引擎一次最多画 32767 像素宽或高的图片，更大的长图分块画。
constexpr int kPaintBlock = 8192;
// 识别像素马赛克盖住的文字时，四周多看这么宽，边上只盖住一部分的文字才认得出来。
constexpr int kReadingMargin = 16;

} // namespace

AnnotationView::AnnotationView(const QImage &image, ToolState *tools, Qt::WindowFlags windowType)
    : QWidget(nullptr, windowType | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint)
    , m_image(image)
    , m_textures(std::make_shared<annotation::MosaicTextures>(QList<annotation::Picture>{{image}}))
    , m_tools(tools)
    , m_displayScale(image.devicePixelRatio())
    , m_toDisplay(ui::fromSRgb(image.colorSpace()))
{
    setMouseTracking(true);
    MouseKeys::enableIn(this);
    qApp->installEventFilter(this);

    // 只有快捷键，不放进工具栏。
    auto *deleteAction = new QAction(tr("command.deleteAnnotation"), this);
    deleteAction->setShortcuts(kDeleteKeys);
    connect(deleteAction, &QAction::triggered, this, &AnnotationView::deleteSelectedAnnotation);
    addAction(deleteAction);

    const auto createAction = [this](const ToolbarButton &button, QKeySequence::StandardKey shortcut) {
        auto *action = new QAction(ui::createIcon(button.icon), button.name, this);
        action->setObjectName(button.id);
        action->setShortcuts(shortcut);
        showShortcutInToolTip(action);
        action->setEnabled(false);
        return action;
    };
    m_undoAction = createAction(undoButton(), QKeySequence::Undo);
    m_redoAction = createAction(redoButton(), QKeySequence::Redo);
    connect(m_undoAction, &QAction::triggered, this, &AnnotationView::undo);
    connect(m_redoAction, &QAction::triggered, this, &AnnotationView::redo);

    m_adjusting.setSingleShot(true);
    m_adjusting.setInterval(kAdjustingPause);
    connect(&m_adjusting, &QTimer::timeout, this, [this] {
        // 按住滑杆停一会儿再拖，仍然是同一次调整。
        if (QApplication::mouseButtons() != Qt::NoButton)
            m_adjusting.start();
    });

    // 先于工具栏和二级菜单创建，重叠时它们在上面。
    m_editor = std::make_unique<ui::TextEditor>(this);
    connect(m_editor.get(), &ui::TextEditor::edited, this, [this] {
        m_adjusting.stop();
        refreshAnnotations(m_annotations.layoutSelectedText(visibleArea()));
    });
    connect(m_editor.get(), &ui::TextEditor::finishRequested, this, &AnnotationView::finishEditing);

    // 二级菜单先于本窗口连接工具切换的信号：换好按钮、算好尺寸后，本窗口再摆放它。
    m_propertyBar = new PropertyBar(tools, m_toDisplay, this);
    m_propertyBar->hide();
    connect(m_propertyBar, &PropertyBar::smartMosaicRequested, this, &AnnotationView::startSmartMosaic);
    connect(tools, &ToolState::toolChanged, this, &AnnotationView::onToolChanged);
    connect(tools, &ToolState::styleChanged, this, &AnnotationView::onStyleChanged);
    connect(tools, &ToolState::brushChanged, this, [this] {
        if (m_tools->isBrush())
            updateAnnotations(m_annotations.deselect());
        m_wheel.reset();
        updateCursor(mapFromGlobal(QCursor::pos()));
        updatePanels();
    });
    connect(tools, &ToolState::nextNumberChanged, this, [this] { m_annotations.setNextNumber(m_tools->nextNumber()); });
    m_annotations.setDimming(tools->dimming());
    connect(tools, &ToolState::dimmingChanged, this, [this] {
        m_annotations.setDimming(m_tools->dimming());
        recordAdjustment();
        refreshAnnotations({});
        update();
    });
}

AnnotationView::~AnnotationView() = default;

void AnnotationView::setToolbarItems(const QList<QList<QAction *>> &items)
{
    addActions(m_tools->actions());
    addActions({m_undoAction, m_redoAction});
    for (const QList<QAction *> &item : items)
        addActions(item);
    m_toolbar = new CaptureToolbar(items, this);
    m_toolbar->hide();
    const auto *drag = m_toolbar->addDragHandle();
    connect(drag, &ToolbarDrag::dragged, this, [this](const QPoint &position) {
        platform::refreshCursor();
        m_toolbarPosition = position;
        m_draggingToolbar = true;
        updatePanels();
    });
    connect(drag, &ToolbarDrag::finished, this, [this] {
        m_draggingToolbar = false;
        updatePanels();
    });
}

void AnnotationView::paintSkeleton(QPainter &painter, const annotation::AnnotationLayer &annotations) const
{
    painter.save();
    painter.translate(canvasOffset());
    annotations.paintSkeleton(painter, kAccent);
    painter.restore();
}

bool AnnotationView::eventFilter(QObject *object, QEvent *event)
{
    if (object == this || !object->isWidgetType())
        return false;
    const auto *control = static_cast<const QWidget *>(object);
    switch (event->type()) {
    case QEvent::Enter:
        // 鼠标在面板上移动时，这个窗口收不到移动的事件，只知道它进了面板。
        if (control->window() == this)
            updateCursor(mapFromGlobal(static_cast<QEnterEvent *>(event)->globalPosition()));
        return false;
    case QEvent::ContextMenu:
        // 右键菜单只属于这个窗口自己。弹出的菜单要先用 platform::preparePopupWindow() 提到这个窗口上面才看得见。
        // 控件自带的菜单没有这一步，比如输入框的剪切和粘贴，弹出来以后看不见，却接走之后的点击和按键。
        // 从控件弹出的面板是另一个窗口，它的父控件在这个窗口里。
        for (; control; control = control->window()->parentWidget()) {
            if (control->window() == this)
                return true;
        }
        return false;
    default:
        return false;
    }
}

bool AnnotationView::event(QEvent *event)
{
    const auto type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonDblClick && type != QEvent::MouseButtonRelease)
        return QWidget::event(event);
    // 面板里按钮之间的空白、分隔线和禁用的控件不处理鼠标，按键的事件会传到这个窗口。
    // 按在面板上的这一下属于面板，直到松开都不当成点在图片上。
    const auto *mouse = static_cast<QMouseEvent *>(event);
    const bool onPanel =
        type == QEvent::MouseButtonRelease ? m_pressedOnPanel.testFlag(mouse->button()) : isOnPanel(mouse->position());
    m_pressedOnPanel.setFlag(mouse->button(), onPanel && type != QEvent::MouseButtonRelease);
    return onPanel || QWidget::event(event);
}

void AnnotationView::mouseDoubleClickEvent(QMouseEvent *event)
{
    // Qt 只把双击的第二次按下作为双击事件发送，要按普通按下处理，否则快速连点会丢掉一次。
    mousePressEvent(event);
}

bool AnnotationView::isJitter(const QMouseEvent *event) const
{
    const QPointF pos = event->position() - canvasOffset();
    return event->source() != Qt::MouseEventSynthesizedByApplication
        && (pos - m_pressPos).manhattanLength() < QApplication::startDragDistance();
}

bool AnnotationView::isOnPanel(const QPointF &pos) const
{
    return childAt(pos.toPoint());
}

AnnotationView::Target AnnotationView::targetAt(const QPointF &pos) const
{
    const auto annotationHandle = m_annotations.handleAt(pos);
    if (annotationHandle && annotationHandle->kind != annotation::Handle::Kind::Rotate)
        return Target::AnnotationHandle;
    // 标注可以从别处拖动或旋转，和图片范围的边重叠的地方留给边。
    if (isFrameEdge((pos + canvasOffset()).toPoint()))
        return Target::FrameEdge;
    // 用画笔和涂抹时，从已有的标注上起笔也是画新的一笔。
    if (m_tools->tool() == Tool::Pen || m_tools->isBrush())
        return Target::Canvas;
    if (annotationHandle)
        return Target::AnnotationHandle;
    return m_annotations.hasItemAt(pos, visibleArea()) ? Target::AnnotationBody : Target::Canvas;
}

void AnnotationView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const QPointF pos = event->position() - canvasOffset();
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
    // 二级菜单里的输入框或滑杆正在接收按键时，点图片后按键回到这个窗口。
    if (QWidget *control = focusWidget(); control && !m_editor->isActive())
        control->clearFocus();

    if (target == Target::AnnotationHandle || target == Target::AnnotationBody) {
        // 正在编辑时，之前输入的内容和接下来的拖动分成两步。
        updateAnnotations({});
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
        // 只是要结束编辑，不做别的。
        if (wasEditing)
            return;
    }
    pressFrame(event);
}

void AnnotationView::mouseMoveEvent(QMouseEvent *event)
{
    platform::refreshCursor();
    const QPointF pos = event->position() - canvasOffset();
    if (m_annotations.isDragging()) {
        // 点选中的文字时，手抖了一两个像素不算拖动。
        if (m_editOnRelease && !m_annotations.isDrawing()) {
            if (isJitter(event))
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
    if (dragFrame(event))
        return;
    updateCursor(event->position());
}

void AnnotationView::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    if (m_annotations.isDragging()) {
        if (m_tools->isBrush())
            updateAnnotations(m_annotations.dragTo(event->position() - canvasOffset(), false));
        const bool drawing = m_annotations.isDrawing();
        updateAnnotations(m_annotations.finish(visibleArea()));
        if (m_editOnRelease && drawing && m_clickDeselects && m_annotations.selectedText()->hasAutoWidth())
            deleteSelectedAnnotation();
        else if (m_editOnRelease)
            startEditing();
        else if (drawing && m_tools->tool() == Tool::Mosaic && !m_annotations.selected())
            coverTextLine(m_pressPos);
        // 上面的操作可能移动了贴图的窗口。
        updateCursor(mapFromGlobal(event->globalPosition()));
        return;
    }
    releaseFrame(event);
}

void AnnotationView::wheelEvent(QWheelEvent *event)
{
    if (!m_tools->tool())
        return;
    const int steps = m_wheel.add(event, kTouchpadPixelsPerWidth);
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

void AnnotationView::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Shift && m_annotations.isDragging())
        updateAnnotations(m_annotations.setConstrained(true));
    else
        QWidget::keyPressEvent(event);
}

void AnnotationView::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Shift && m_annotations.isDragging())
        updateAnnotations(m_annotations.setConstrained(false));
    else
        QWidget::keyReleaseEvent(event);
}

void AnnotationView::updateCursor(const QPointF &windowPos)
{
    // 面板各有自己的指针。从面板弹出菜单时，系统认为鼠标离开了面板，显示的是这个窗口的指针。
    if (isOnPanel(windowPos)) {
        if (cursor() != Qt::ArrowCursor)
            setCursor(Qt::ArrowCursor);
        return;
    }
    const QPointF pos = windowPos - canvasOffset();
    const Target target = targetAt(pos);
    // 选了标注工具时，在图片内外都可以开始画。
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
        case Target::FrameEdge:
            break;
        }
        return frameCursor(pos.toPoint());
    }();
    if (cursor() != wanted)
        setCursor(wanted);
}

QCursor AnnotationView::handleCursor(const annotation::Handle &handle) const
{
    using Kind = annotation::Handle::Kind;
    switch (handle.kind) {
    case Kind::Endpoint:
    case Kind::CornerRadius:
        return Qt::PointingHandCursor;
    case Kind::Rotate:
        return rotateCursor(handle.angle, m_displayScale);
    case Kind::Resize:
        break;
    }
    // 系统只有四种双箭头，取方向最接近的。从水平开始，每 45° 换一种，相反的方向是同一种。
    constexpr std::array shapes{Qt::SizeHorCursor, Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor};
    const int count = int(shapes.size());
    return shapes[(qRound(handle.angle / 45) % count + count) % count];
}

// 把鼠标指针换成准星。只在选中了工具时调用。
void AnnotationView::showDrawingCursor()
{
    if (m_tools->tool() == Tool::Text) {
        if (cursor() != Qt::IBeamCursor)
            setCursor(Qt::IBeamCursor);
        return;
    }
    // 画形状时要看清从哪个点拖起，放序号时要看清正中在哪里，用和框选截图区域时一样的十字。
    if (m_tools->drawsShape() || m_tools->tool() == Tool::Number) {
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

    const int radius = drawingCursorRadius(style.width);
    QImage image(QSize(radius, radius) * 2 * m_displayScale, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(m_displayScale);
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

QWidget *AnnotationView::openMenu() const
{
    return m_tools->tool() ? m_propertyBar : nullptr;
}

QSize AnnotationView::panelsSize() const
{
    const QSize bar = m_toolbar->size();
    const QWidget *menu = openMenu();
    if (!menu)
        return bar;
    return {std::max(bar.width(), menu->width()), bar.height() + kMenuGap + menu->height()};
}

AnnotationView::PanelPlaces AnnotationView::panelPlaces(const QRect &framed) const
{
    const QRect area = panelArea();
    const QSize bar = m_toolbar->size();
    const QSize all = panelsSize();
    // 二级菜单和工具栏的右边对齐。
    const QPoint beside = area.topLeft() + QPoint(all.width() - bar.width(), 0)
        + panelPosition(all, (framed & area).translated(-area.topLeft()), area.size());
    const QRect toolbar(nearestPosition(bar, m_toolbarPosition.value_or(beside), area), bar);
    const QWidget *menu = openMenu();
    if (!menu)
        return {toolbar, {}};
    QPoint menuPos(toolbar.x() + bar.width() - menu->width(), toolbar.y() + bar.height() + kMenuGap);
    // 工具栏拖到了屏幕下边，二级菜单放在它上面。
    if (menuPos.y() + menu->height() > area.y() + area.height())
        menuPos.setY(toolbar.y() - kMenuGap - menu->height());
    return {toolbar, QRect(nearestPosition(menu->size(), menuPos, area), menu->size())};
}

void AnnotationView::placePanels(const PanelPlaces &places)
{
    m_toolbar->move(places.toolbar.topLeft() - geometry().topLeft());
    ui::fadeIn(m_toolbar, 120);
    QWidget *menu = openMenu();
    if (menu)
        menu->move(places.menu.topLeft() - geometry().topLeft());
    showMenu(menu);
}

void AnnotationView::hidePanels()
{
    m_toolbar->hide();
    if (QWidget *shown = std::exchange(m_shownMenu, nullptr))
        shown->hide();
    m_propertyBar->takePreviousSnapshot();
    ui::stopSlidePanel(this, ui::PanelLayer::Secondary);
    ui::stopSlidePanel(this, ui::PanelLayer::Tertiary);
}

void AnnotationView::showMenu(QWidget *menu)
{
    QWidget *shown = std::exchange(m_shownMenu, menu);
    std::optional<ui::Snapshot> outgoing = m_propertyBar->takePreviousSnapshot();
    if (shown == menu) {
        if (outgoing)
            ui::slidePanel(this, ui::PanelLayer::Secondary, *outgoing, menu);
        else if (m_draggingToolbar)
            ui::stopSlidePanel(this, ui::PanelLayer::Secondary);
        return;
    }
    if (shown) {
        outgoing = ui::captureSnapshot(shown);
        shown->hide();
    }
    if (menu)
        menu->show();
    ui::slidePanel(this, ui::PanelLayer::Secondary, outgoing.value_or(ui::Snapshot{}), menu);
}

void AnnotationView::startEditing()
{
    if (m_editor->isActive())
        return;
    m_editor->start(&m_annotations.selectedText()->document());
    m_propertyBar->setEditor(m_editor.get());
    updateAnnotations({});
}

void AnnotationView::finishEditing()
{
    if (!m_editor->isActive())
        return;
    m_propertyBar->setEditor(nullptr);
    m_editor->stop();
    if (m_annotations.selectedText()->isBlank())
        deleteSelectedAnnotation();
    else
        updateAnnotations({});
}

bool AnnotationView::isEditing() const
{
    return m_editor->isActive();
}

void AnnotationView::undo()
{
    if (m_annotations.isDragging())
        return;
    if (m_editor->isActive()) {
        if (m_editor->document()->isUndoAvailable()) {
            m_editor->undo();
            return;
        }
        // 还没有写内容的框，收起来就是撤销了它。
        const bool blank = m_annotations.selectedText()->isBlank();
        finishEditing();
        if (blank)
            return;
    }
    showRestored(m_annotations.undo());
}

void AnnotationView::redo()
{
    if (m_annotations.isDragging())
        return;
    if (m_editor->isActive()) {
        if (m_editor->document()->isRedoAvailable()) {
            m_editor->redo();
            return;
        }
        finishEditing();
    }
    showRestored(m_annotations.redo());
}

void AnnotationView::showRestored(const QRectF &area)
{
    updateAnnotations(area);
    m_tools->setDimming(m_annotations.dimming());
    updateCursor(mapFromGlobal(QCursor::pos()));
}

void AnnotationView::clearAnnotations()
{
    m_annotations.clear();
    m_annotations.setNextNumber(m_tools->nextNumber());
    m_propertyBar->setSmartMosaicStatus({});
    updateAnnotations({});
}

void AnnotationView::replacePicture(const QImage &image, const std::shared_ptr<annotation::MosaicTextures> &textures,
                                    const annotation::AnnotationLayer &annotations)
{
    m_image = image;
    m_textures = textures;
    m_annotations.replaceWith(annotations);
    m_propertyBar->setSmartMosaicStatus({});
    updateAnnotations({});
}

void AnnotationView::swapAnnotations(AnnotationView *other)
{
    std::swap(m_annotations, other->m_annotations);
    std::swap(m_textures, other->m_textures);
    const QString status = m_propertyBar->smartMosaicStatus();
    m_propertyBar->setSmartMosaicStatus(other->m_propertyBar->smartMosaicStatus());
    other->m_propertyBar->setSmartMosaicStatus(status);
    for (AnnotationView *view : {this, other}) {
        // 上一步是在另一个窗口里调整的，接着调整算新的一步。
        view->m_adjusting.stop();
        view->refreshAnnotations({});
    }
}

void AnnotationView::startSmartMosaic()
{
    // 盖住的地方要能选中和调整，漏掉的要能点一下补上，用画笔时都做不到。
    m_tools->setBrush(false);
    m_propertyBar->setSmartMosaicEnabled(false);
    m_propertyBar->setSmartMosaicStatus(tr("options.mosaic.smart.running"));
    updatePanels();

    const QImage image = exportedImage({});
    const auto showContent = [this, exported = exportedArea(), bounds = image.rect(), scale = image.devicePixelRatio(),
                              style = m_tools->style(),
                              version = m_annotations.canvasVersion()](const PrivateContent &content) {
        m_propertyBar->setSmartMosaicEnabled(true);
        // 识别时鼠标可能移到了另一块屏幕。
        AnnotationView *holder = annotationHolder();
        annotation::AnnotationLayer &annotations = holder->m_annotations;
        PropertyBar *bar = holder->m_propertyBar;
        if (version != annotations.canvasVersion()) {
            m_propertyBar->setSmartMosaicStatus({});
            updatePanels();
            return;
        }
        const auto toCanvas = [&](const QRect &found) {
            const QRect rect = found & bounds;
            return QRectF(exported.topLeft() + QPointF(rect.topLeft()) / scale, QSizeF(rect.size()) / scale);
        };
        QList<QRectF> lines;
        for (const QRect &line : content.lines)
            lines.append(toCanvas(line));
        annotations.setTextLines(lines);
        QList<QRect> certainLines;
        for (const QRect &line : content.certainLines)
            certainLines.append(toCanvas(line).toAlignedRect());
        holder->m_textures->setText(exported.toAlignedRect(), certainLines);
        for (const QRect &secret : content.secrets) {
            // 之前已经盖住的不再叠一层。
            if (const QRectF area = toCanvas(secret); !annotations.hasMosaicAt(area.center()))
                annotations.add(holder->createMosaic(style, area));
        }
        if (!content.secrets.isEmpty())
            bar->setSmartMosaicStatus(tr("options.mosaic.smart.found").arg(content.secrets.size()));
        else if (!lines.isEmpty())
            bar->setSmartMosaicStatus(tr("options.mosaic.smart.nothing"));
        else
            bar->setSmartMosaicStatus(tr("options.mosaic.smart.noText"));
        holder->updateAnnotations(holder->visibleArea());
        holder->updatePanels();
    };
    QtConcurrent::run(findPrivateContent, image, mosaicPatterns()).then(this, showContent).onFailed(this, [this] {
        m_propertyBar->setSmartMosaicEnabled(true);
        AnnotationView *holder = annotationHolder();
        holder->m_propertyBar->setSmartMosaicStatus(tr("options.mosaic.smart.failed"));
        holder->updatePanels();
    });
}

void AnnotationView::startReading()
{
    const auto mosaics = m_annotations.unreadMosaics();
    if (mosaics.isEmpty() || m_reading.isRunning())
        return;
    m_reading = readCovered(mosaics);
    m_reading.then(this, [this](const QList<CoveredText> &texts) {
        showCovered(texts);
        // 识别时鼠标可能移到了另一块屏幕，也可能又画了新的。
        AnnotationView *holder = annotationHolder();
        holder->refreshAnnotations(holder->visibleArea());
    });
}

void AnnotationView::finishReading() const
{
    for (auto mosaics = m_annotations.unreadMosaics(); !mosaics.isEmpty(); mosaics = m_annotations.unreadMosaics()) {
        // 还没开始的识别会直接在这里运行，运行完马上开始下一次，换掉 m_reading。留一份，等的这次才不会被释放。
        const auto reading = m_reading.isRunning() ? m_reading : readCovered(mosaics);
        showCovered(reading.result());
    }
}

QFuture<QList<AnnotationView::CoveredText>>
AnnotationView::readCovered(const QList<const annotation::Mosaic *> &mosaics)
{
    QList<CoveredText> texts;
    QList<QList<annotation::Picture>> pictures;
    for (const annotation::Mosaic *mosaic : mosaics) {
        const auto &textures = mosaic->textures();
        const QRect area = mosaic->pixelArea();
        texts.append({textures, textures->version(), area, {}});
        pictures.append(
            textures->picturesIn(area.adjusted(-kReadingMargin, -kReadingMargin, kReadingMargin, kReadingMargin)));
    }
    return QtConcurrent::run([texts, pictures]() mutable {
        for (qsizetype i = 0; i < texts.size(); ++i) {
            for (const auto &[image, position] : pictures[i]) {
                const qreal scale = image.devicePixelRatio();
                for (const QRect &line : findTextLines(image)) {
                    const QRectF place(QPointF(line.topLeft()) / scale, QSizeF(line.size()) / scale);
                    texts[i].lines.append(place.translated(position).toAlignedRect());
                }
            }
        }
        return texts;
    });
}

void AnnotationView::showCovered(const QList<CoveredText> &texts)
{
    for (const auto &[textures, version, area, lines] : texts) {
        if (version == textures->version())
            textures->setText(area, lines);
    }
}

void AnnotationView::coverTextLine(const QPointF &pos)
{
    const auto line = m_annotations.textLineAt(pos);
    if (!line)
        return;
    const QRectF changed = m_annotations.begin(createMosaic(m_tools->style(), *line), pos);
    updateAnnotations(changed | m_annotations.finish(visibleArea()));
}

std::unique_ptr<annotation::Annotation> AnnotationView::createMosaic(const annotation::Style &style,
                                                                     const QRectF &area) const
{
    auto mosaic = createAnnotation(Tool::Mosaic, style, area.topLeft(), m_textures);
    mosaic->dragTo(area.bottomRight(), false);
    return mosaic;
}

void AnnotationView::finishAnnotating()
{
    finishEditing();
    updateAnnotations(m_annotations.deselect());
    m_tools->setTool(std::nullopt);
}

void AnnotationView::updateAnnotations(const QRectF &area)
{
    m_adjusting.stop();
    if (!m_annotations.isDragging())
        m_annotations.record();
    refreshAnnotations(area);
}

void AnnotationView::recordAdjustment()
{
    if (m_annotations.isDragging())
        return;
    if (m_annotations.record(m_adjusting.isActive()))
        m_adjusting.start();
    else
        m_adjusting.stop();
}

void AnnotationView::refreshAnnotations(const QRectF &area)
{
    // 贴图的窗口可能因此改变位置，后面的坐标要在这之后算。
    if (!m_annotations.isDragging()) {
        handlesChanged();
        startReading();
    }
    updateCanvas(area);
    // 正在编辑的文字移动、换行或改了颜色，输入框跟着变。
    if (m_editor->isActive()) {
        const annotation::TextAnnotation *text = m_annotations.selectedText();
        const QPointF offset = canvasOffset();
        m_editor->place(text->textRect(), text->placement() * QTransform::fromTranslate(offset.x(), offset.y()));
        m_editor->setCaretColor(m_toDisplay.map(text->style().color));
    }
    // 没有选区的屏幕上也能放下看不见的序号，不占用数字。
    if (!frame().isEmpty())
        m_tools->setNextNumber(m_annotations.nextNumber());
    m_undoAction->setEnabled(m_annotations.canUndo());
    m_redoAction->setEnabled(m_annotations.canRedo() || m_editor->document()->isRedoAvailable());
}

void AnnotationView::onToolChanged()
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
    m_wheel.reset();
    updateCursor(mapFromGlobal(QCursor::pos()));
    updatePanels();
}

void AnnotationView::onStyleChanged()
{
    // 正在编辑时，之前输入的内容和样式的改动分成两步。
    if (!m_adjusting.isActive())
        updateAnnotations({});
    // 工具的样式同时作用于选中的标注。刚画完的标注就是选中的。
    const QRectF area = m_annotations.setSelectedStyle(m_tools->style(), visibleArea());
    recordAdjustment();
    refreshAnnotations(area);
    if (m_tools->tool() == Tool::Mosaic)
        updatePanels();
    if (cursor() == m_drawingCursor)
        showDrawingCursor();
}

void AnnotationView::updateCanvas(const QRectF &area)
{
    update(area.translated(canvasOffset()).toAlignedRect());
}

void AnnotationView::paintAnnotations(QPainter &painter, const QRect &area,
                                      const annotation::AnnotationLayer &annotations) const
{
    annotations.paintMask(painter, area);
    annotations.paint(painter, m_toDisplay);
}

void AnnotationView::deleteSelectedAnnotation()
{
    updateAnnotations(m_annotations.removeSelected());
}

QRect AnnotationView::toPixels(const QRectF &rect) const
{
    return stasis::toPixels(rect, m_image.devicePixelRatio());
}

QRect AnnotationView::imagePixels(const QRectF &area) const
{
    return toPixels(area.translated(-imagePosition())) & m_image.rect();
}

QImage AnnotationView::exportedImage(const annotation::AnnotationLayer &annotations) const
{
    return annotatedImage(imagePixels(exportedArea()), annotations);
}

QImage AnnotationView::annotatedImage(const QRect &pixels, const annotation::AnnotationLayer &annotations) const
{
    QImage image = m_image.copy(pixels);
    annotate(image, imagePosition() + QPointF(pixels.topLeft()) / image.devicePixelRatio(), annotations);
    return image;
}

void AnnotationView::annotate(QImage &image, const QPointF &start, const annotation::AnnotationLayer &annotations) const
{
    const qreal dpr = image.devicePixelRatio();
    for (int y = 0; y < image.height(); y += kPaintBlock) {
        for (int x = 0; x < image.width(); x += kPaintBlock) {
            const QSize size = QSize(kPaintBlock, kPaintBlock).boundedTo(image.size() - QSize(x, y));
            QImage block(image.scanLine(y) + qsizetype(x) * image.depth() / 8, size.width(), size.height(),
                         image.bytesPerLine(), image.format());
            block.setDevicePixelRatio(dpr);
            // 这一块在画布上从 origin 开始。
            const QPointF origin = start + QPointF(x, y) / dpr;
            QPainter painter(&block);
            painter.translate(-origin);
            paintAnnotations(painter, QRectF(origin, QSizeF(size) / dpr).toAlignedRect(), annotations);
        }
    }
}

} // namespace stasis
