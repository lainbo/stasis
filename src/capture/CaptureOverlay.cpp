#include "capture/CaptureOverlay.h"

#include "capture/CaptureToolbar.h"
#include "capture/PanelLayout.h"
#include "capture/PropertyBar.h"
#include "capture/QrCodes.h"
#include "capture/ScrollPreview.h"
#include "capture/ScrollStitcher.h"
#include "capture/SizeBar.h"
#include "capture/TargetPicker.h"
#include "capture/ToolState.h"
#include "capture/ToolbarLayout.h"
#include "ui/PanelShadow.h"

#include <QColorSpace>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <array>
#include <utility>

namespace stasis {

namespace {

// 尺寸标签和选区、工具栏的间距。
constexpr int kLabelGap = 6;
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

// 鼠标在屏幕上的哪个像素。鼠标贴着屏幕边缘时坐标带小数，四舍五入会跑到屏幕外面。
QPoint mousePixel(const QSinglePointEvent *event)
{
    const QPointF pos = event->globalPosition();
    return {qFloor(pos.x()), qFloor(pos.y())};
}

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

CaptureOverlay::CaptureOverlay(const platform::ScreenFrame &frame, const QList<QList<QAction *>> &buttons,
                               ToolState *tools, TargetPicker *picker)
    : AnnotationView(frame.image, tools, Qt::Window | Qt::NoDropShadowWindowHint)
    , m_desktop(platform::placeOnDesktop(frame))
    , m_pointer(trimmed(frame.pointer, frame.image))
    , m_dimmed(dimmed(frame.image))
    , m_selector({})
    , m_picker(picker)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::CrossCursor);
    // 固定尺寸，否则在屏幕边缘按下鼠标时，macOS 会缩放这个窗口。
    setFixedSize(frame.geometry.size());
    move(frame.geometry.topLeft());
    setToolbarItems(
        arrangeToolbar(tools->toolbarItems() + QList<QList<QAction *>>{{m_undoAction}, {m_redoAction}} + buttons));

    m_labelFont = font();
    m_labelFont.setPixelSize(kLabelFontSize);

    m_preview = new ScrollPreview(this);
    m_preview->hide();
    connect(m_preview, &ScrollPreview::viewRequested, this,
            [this](qreal ratio) { setViewStart(qRound(ratio * lastViewStart())); });
    m_codes = new QrCodes(this);
    ui::addPanelShadows(this);
    connect(m_codes, &QrCodes::found, this, &CaptureOverlay::updatePanels);
    connect(m_codes, &QrCodes::copyRequested, this, &CaptureOverlay::copyTextRequested);
    connect(m_codes, &QrCodes::openRequested, this, &CaptureOverlay::openRequested);
    connect(picker, &TargetPicker::previewChanged, this, &CaptureOverlay::onPreviewChanged);
}

CaptureOverlay::~CaptureOverlay()
{
    // 窗口销毁时输入框会失去焦点，那时已经不能再改选区。
    delete m_sizeBar;
}

void CaptureOverlay::setDelayMenu(QAction *action, const QList<QList<QAction *>> &items)
{
    m_delayAction = action;
    m_delayMenu = new CaptureToolbar(items, this);
    m_delayMenu->setObjectName(QStringLiteral("delayMenu"));
    m_delayMenu->hide();
    ui::addPanelShadow(m_delayMenu);
    // 选了工具时菜单由工具决定，等它换好按钮再一起切换。
    connect(action, &QAction::toggled, this, [this] {
        if (!m_tools->tool())
            updatePanels();
    });
}

void CaptureOverlay::setRatios(const QActionGroup *ratios)
{
    m_sizeBar = new SizeBar(ratios, this);
    m_sizeBar->hide();
    // 工具栏展开的三级菜单可以盖住它。
    m_sizeBar->lower();
    connect(m_sizeBar, &SizeBar::resized, this, &CaptureOverlay::placeSizeBar);
    // 输入框拿走了按键，文字还留在编辑状态的话，之后按 Delete 会删掉正在编辑的文字。
    connect(m_sizeBar, &SizeBar::typingStarted, this, [this] { holder()->finishEditing(); });
    connect(m_sizeBar, &SizeBar::widthEntered, this, [this](int width) {
        resizeSelection([width](RegionSelector &selector) { selector.setPixelWidth(width); });
    });
    connect(m_sizeBar, &SizeBar::heightEntered, this, [this](int height) {
        resizeSelection([height](RegionSelector &selector) { selector.setPixelHeight(height); });
    });
}

void CaptureOverlay::setJoined(const QList<CaptureOverlay *> &overlays)
{
    m_joined = overlays;
    std::ranges::sort(m_joined, {}, [](const CaptureOverlay *overlay) {
        return std::pair(overlay->m_desktop.x(), overlay->m_desktop.y());
    });
    QList<RegionSelector::Screen> screens;
    // Windows 上缩放是 150% 时，窗口的大小是取整过的，选区不能超出画面。
    for (const CaptureOverlay *overlay : m_joined)
        screens.append(
            {{overlay->m_desktop.topLeft(), overlay->m_image.deviceIndependentSize()}, overlay->imageScale()});
    m_selector = RegionSelector(screens);
    m_textures = std::make_shared<annotation::MosaicTextures>(desktopPictures());
}

CaptureOverlay *CaptureOverlay::holder() const
{
    const auto it = std::ranges::find_if(m_joined, &CaptureOverlay::hasSelection);
    return it != m_joined.end() ? *it : nullptr;
}

AnnotationView *CaptureOverlay::annotationHolder()
{
    CaptureOverlay *owner = holder();
    return owner ? owner : this;
}

QRectF CaptureOverlay::shownSelection() const
{
    const CaptureOverlay *owner = holder();
    if (!owner || !owner->m_selector.rect().intersects(m_desktop))
        return {};
    return owner->m_selector.rect().translated(-m_desktop.topLeft());
}

QList<CaptureOverlay *> CaptureOverlay::covered() const
{
    QList<CaptureOverlay *> overlays = m_joined;
    overlays.removeIf([](const CaptureOverlay *overlay) { return overlay->shownSelection().isEmpty(); });
    return overlays;
}

const CaptureOverlay *CaptureOverlay::finest() const
{
    return std::ranges::max(covered(), {}, &CaptureOverlay::imageScale);
}

void CaptureOverlay::takeSelection()
{
    if (const QRectF shown = shownSelection(); !hasSelection() && !shown.isEmpty())
        takeSelection(shown);
}

void CaptureOverlay::resizeSelection(const std::function<void(RegionSelector &)> &resize)
{
    takeSelection();
    finishEditing();
    resize(m_selector);
    onSelectionUpdated();
    updateCursor(mapFromGlobal(QCursor::pos()));
    // 选区可能不再铺到这块屏幕。
    if (shownSelection().isEmpty())
        covered().first()->takeSelection();
}

void CaptureOverlay::applyRatio()
{
    resizeSelection(&RegionSelector::applyRatio);
}

QList<annotation::Picture> CaptureOverlay::desktopPictures() const
{
    QList<annotation::Picture> pictures;
    for (const CaptureOverlay *overlay : m_joined)
        pictures.append({overlay->m_long ? overlay->m_long->screen : overlay->m_image, overlay->m_desktop.topLeft()});
    return pictures;
}

void CaptureOverlay::setSelection(const QRectF &selection)
{
    if (m_long)
        return;
    m_selector.setRect(selection.translated(m_desktop.topLeft()));
    onSelectionUpdated();
    updateCursor(mapFromGlobal(QCursor::pos()));
}

void CaptureOverlay::takeSelection(const QRectF &selection)
{
    CaptureOverlay *owner = holder();
    owner->finishEditing();
    // 选了文字工具时点过这块屏幕，这里也在编辑看不见的文字。
    finishEditing();
    owner->m_selector.clear();
    m_selector.setRect(selection.translated(m_desktop.topLeft()));
    if (owner != this)
        swapAnnotations(owner);
    activateWindow();
    onSelectionUpdated();
    updateCursor(mapFromGlobal(QCursor::pos()));
}

void CaptureOverlay::selectTarget()
{
    const QPoint pos = mapFromGlobal(*m_picker->pos());
    pressSelection(toDesktop(pos));
    releaseSelection(pos);
}

void CaptureOverlay::clearSelection()
{
    finishEditing();
    m_pressedOutside = false;
    m_selector.clear();
    clearAnnotations();
    if (m_long) {
        m_image = m_long->screen;
        m_long.reset();
        // 原来的可能还用在以前的截图里，不能改。
        m_textures = std::make_shared<annotation::MosaicTextures>(desktopPictures());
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
    m_annotations.translate((m_long ? m_long->origin : canvasOffset()) - image.origin);
    const QImage screen = m_long ? m_long->screen : m_image;
    m_image = image.image;
    m_long = {image.direction, image.stitcher, image.origin, image.viewStart, screen};
    m_textures->setPictures({{m_image}});
    m_selector.setRect(image.selection.translated(m_desktop.topLeft()));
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
    for (CaptureOverlay *overlay : m_joined) {
        overlay->updateTextures();
        overlay->update();
    }
    updatePanels();
}

void CaptureOverlay::updateTextures()
{
    // 长图不是屏幕上的画面。
    if (m_long)
        return;
    QRegion pointers;
    for (const CaptureOverlay *overlay : m_joined)
        pointers |= overlay->pointerArea();
    // 同一次截图改过几回时共用一份纹理，有没有显示指针各不相同。
    m_textures->updatePictures(desktopPictures(), pointers);
}

QRect CaptureOverlay::pointerArea() const
{
    const qreal scale = m_image.devicePixelRatio();
    const QRectF area(QPointF(m_pointer.position) / scale, QSizeF(m_pointer.image.size()) / scale);
    return area.toAlignedRect().translated(m_desktop.topLeft());
}

CaptureOverlay::Content CaptureOverlay::takeContent()
{
    finishAnnotating();
    return {.geometry = geometry(),
            .image = m_image,
            .textures = m_textures,
            .selection = exactSelection(),
            .covered = !shownSelection().isEmpty(),
            .annotations = m_annotations,
            .longView = m_long,
            .pointer = m_pointer};
}

void CaptureOverlay::showContent(const Content &content)
{
    m_long = content.longView;
    m_pointer = content.pointer;
    m_dimmed = dimmed(content.screen());
    // 选区换成了另一张截图的，工具栏重新放在它旁边。
    m_toolbarPosition.reset();
    m_selector.setRect(content.selection.translated(m_desktop.topLeft()));
    replacePicture(content.image, content.textures, content.annotations);
    // 有长图时，updatePanels() 会再显示它。
    m_preview->hide();
    onSelectionUpdated();
    updateCursor(mapFromGlobal(QCursor::pos()));
    update();
}

QPointF CaptureOverlay::canvasOffset() const
{
    if (!m_long)
        return -m_desktop.topLeft();
    const QPoint start = m_long->direction == Qt::Vertical ? QPoint(0, m_long->start) : QPoint(m_long->start, 0);
    return exactSelection().topLeft() - start;
}

QRectF CaptureOverlay::exportedArea() const
{
    return m_long ? QRectF(QPointF(), m_image.deviceIndependentSize()) : m_selector.rect();
}

int CaptureOverlay::lastViewStart() const
{
    const QSizeF hidden = exportedArea().size() - m_selector.rect().size();
    // 不到一个逻辑像素的也要翻得到，减去的是浮点数的误差。
    return qCeil((m_long->direction == Qt::Vertical ? hidden.height() : hidden.width()) - 0.001);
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
    const QRect area = previewArea(ScrollPreview::minimumSpace(), selection(), panels, m_long->direction, size());
    const QSize shown = toPixels(exactSelection()).size();
    m_preview->showImage(*m_long->stitcher, m_long->direction, qRound(m_long->start * imageScale()),
                         m_long->direction == Qt::Vertical ? shown.height() : shown.width(), area.size());
    m_preview->move(nearestPosition(m_preview->size(), selection().topLeft(), area));
    m_preview->show();
}

RegionSelector::Handle CaptureOverlay::selectionHandleAt(const QPoint &pos) const
{
    using Handle = RegionSelector::Handle;
    // 长截图的范围在滚动时已经定好，不能再从边上调整。
    if (m_long)
        return selection().contains(pos) ? Handle::Move : Handle::None;
    return m_selector.handleAt(toDesktop(pos));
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
    finishReading();
    QImage image = exportedImage(m_annotations);
    // 和系统截图一样按缩放比例写入 DPI，Retina 截图在预览等应用里按屏幕上的大小显示。
    const int dotsPerMeter = qRound(image.devicePixelRatio() * kUnscaledDpi / 0.0254);
    image.setDotsPerMeterX(dotsPerMeter);
    image.setDotsPerMeterY(dotsPerMeter);
    return image;
}

QImage CaptureOverlay::exportedImage(const annotation::AnnotationLayer &annotations) const
{
    if (isWithinScreen())
        return AnnotationView::exportedImage(annotations);
    const QRectF area = m_selector.rect();
    const CaptureOverlay *target = finest();
    const QRect pixels = target->screenPixels(area);
    QImage image(pixels.size(), target->m_image.format());
    image.setColorSpace(target->m_image.colorSpace());
    image.fill(Qt::black);
    image.setDevicePixelRatio(target->imageScale());
    // 没有屏幕的地方也能画标注。
    target->annotate(image, area.topLeft(), annotations);
    image.setDevicePixelRatio(1);
    QPainter painter(&image);
    for (const CaptureOverlay *overlay : covered()) {
        // 两块屏幕的缩放比例不同时，按整数个逻辑像素放大，多出来的在图片外面。
        const QRect part = area.toAlignedRect() & overlay->m_desktop;
        QImage picture = overlay->annotatedImage(overlay->imagePixels(part), annotations);
        picture.applyColorTransform(picture.colorSpace().transformationToColorSpace(image.colorSpace()));
        painter.drawImage(target->screenPixels(part).translated(-pixels.topLeft()), picture);
    }
    painter.end();
    image.setDevicePixelRatio(target->imageScale());
    return image;
}

void CaptureOverlay::updateCanvas(const QRectF &area)
{
    for (CaptureOverlay *overlay : m_joined)
        overlay->AnnotationView::updateCanvas(area);
}

void CaptureOverlay::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    const QRect dirty = event->rect();
    painter.drawImage(dirty, m_dimmed, toPixels(dirty));
    if (!shownSelection().isEmpty())
        paintSelection(painter, dirty);
    else if (!m_shownPreview.frame.isEmpty())
        paintPreview(painter, dirty);
}

void CaptureOverlay::paintSelection(QPainter &painter, const QRect &dirty)
{
    const CaptureOverlay *owner = holder();
    // 和截出来的一样，按物理像素取整。
    const QRect pixels = toPixels(shownSelection());
    const QRectF selection(QPointF(pixels.topLeft()) / imageScale(), QSizeF(pixels.size()) / imageScale());
    if (const QRectF bright = selection & dirty; !bright.isEmpty()) {
        const QRectF area = bright.translated(-canvasOffset());
        painter.drawImage(bright, m_image, toPixels(area.translated(-imagePosition())));
        painter.save();
        painter.setClipRect(bright);
        painter.translate(canvasOffset());
        paintAnnotations(painter, area.toAlignedRect(), owner->m_annotations);
        painter.restore();
    }

    // 边框画在选区外侧，不盖住会被截进去的像素。
    painter.setPen(QPen(kAccent, 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(selection.adjusted(-0.5, -0.5, 0.5, 0.5));

    // 长截图的选区已经固定，不显示调整大小的方块。
    if (!m_long)
        paintResizeHandles(painter, m_shownSelection.frame);

    // 铺到几块屏幕时只在第一块上显示。
    if (covered().first() == this && m_sizeBar->isHidden())
        paintSizeLabel(painter, m_shownSelection.frame, owner->sizeLabelText());

    paintSkeleton(painter, owner->m_annotations);
}

void CaptureOverlay::paintPreview(QPainter &painter, const QRect &dirty)
{
    if (const QRect bright = m_shownPreview.frame & dirty; !bright.isEmpty())
        painter.drawImage(bright, m_image, toPixels(bright));
    // 边框画在内侧，窗口铺满屏幕时也看得到。
    QPen pen(kAccent, kPreviewBorder);
    pen.setJoinStyle(Qt::MiterJoin);
    painter.setPen(pen);
    constexpr qreal inset = kPreviewBorder / 2.0;
    painter.drawRect(QRectF(m_shownPreview.frame).adjusted(inset, inset, -inset, -inset));
    paintSizeLabel(painter, m_shownPreview.frame, m_previewLabel);
}

void CaptureOverlay::paintSizeLabel(QPainter &painter, const QRect &framed, const QString &text) const
{
    const QRect labelRect = sizeLabelRect(framed, sizeOfLabel(text));
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(kLabelBackground);
    painter.drawRoundedRect(labelRect, kLabelRadius, kLabelRadius);
    painter.setPen(Qt::white);
    painter.setFont(m_labelFont);
    painter.drawText(labelRect, Qt::AlignCenter, text);
}

void CaptureOverlay::pressFrame(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    if (isSelectionFixed())
        return;
    if (hasSelection() && selectionHandleAt(pos) == RegionSelector::Handle::None) {
        m_pressedOutside = true;
        return;
    }
    // 远程控制软件发出的点击可能没有先移动鼠标。
    if (!hasSelection())
        m_picker->pointAt(mousePixel(event));
    pressSelection(toDesktop(pos));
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

void CaptureOverlay::releaseSelection(const QPointF &pos)
{
    const QRectF picture(QPointF(), m_image.deviceIndependentSize());
    if (const QRectF preview = picture & onScreen(m_picker->target()); !preview.isEmpty()) {
        m_selector.setRect(preview.translated(m_desktop.topLeft()));
        m_selector.applyRatio();
    }
    m_selector.release();
    updateCursor(pos);
    onSelectionUpdated();
}

bool CaptureOverlay::dragFrame(QMouseEvent *event)
{
    if (m_pressedOutside) {
        if (isJitter(event))
            return true;
        m_pressedOutside = false;
        if (m_canReselect())
            pressSelection(toDesktop(m_pressPos + canvasOffset()));
    }
    if (m_selector.isDragging()) {
        if (!m_picker->target().isEmpty()) {
            if (isJitter(event))
                return true;
            m_picker->clear();
        }
        m_selector.move(toDesktop(event->position()));
        onSelectionUpdated();
        return true;
    }
    if (!hasSelection())
        m_picker->pointAt(mousePixel(event));
    return false;
}

void CaptureOverlay::releaseFrame(QMouseEvent *event)
{
    if (std::exchange(m_pressedOutside, false)) {
        m_selector.extendTo(toDesktop(event->position()));
        updateCursor(event->position());
        onSelectionUpdated();
        return;
    }
    if (!m_selector.isDragging())
        return;
    releaseSelection(event->position());
    if (!hasSelection())
        m_picker->pointAt(mousePixel(event));
}

void CaptureOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton)
        m_rightPressed = true;
    else
        takeSelection();
    if (event->button() != Qt::MiddleButton || isOnPanel(event->position())) {
        AnnotationView::mousePressEvent(event);
        return;
    }
    // 远程控制软件发出的点击可能没有先移动鼠标。按着左键时预览停在按下的地方，不能让它动。
    if (!m_selector.isDragging())
        m_picker->pointAt(mousePixel(event));
    if (hasSelection() || m_picker->pos())
        emit pinRequested();
}

void CaptureOverlay::mouseMoveEvent(QMouseEvent *event)
{
    // 写字或输入尺寸时鼠标经过另一块屏幕，不会打断。
    const auto isTyping = [](const CaptureOverlay *overlay) { return overlay->m_sizeBar->isTyping(); };
    if (const CaptureOverlay *owner = holder();
        owner && !owner->isEditing() && !event->buttons() && std::ranges::none_of(m_joined, isTyping))
        takeSelection();
    AnnotationView::mouseMoveEvent(event);
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    // 松开时才处理。按下就关闭的话，下面的程序会收到松开右键的事件。
    // 长截图滚动时在下面的程序上按右键，会在松开之前回到这个窗口，那次松开不算。
    if (event->button() == Qt::RightButton && std::exchange(m_rightPressed, false) && !isOnPanel(event->position()))
        emit backRequested(mousePixel(event));
    else
        AnnotationView::mouseReleaseEvent(event);
    if (event->button() != Qt::LeftButton || !hasSelection() || isEditing())
        return;
    // 拖动时事件都发给按下的窗口，松开时鼠标可能已经在另一块屏幕上，这块屏幕也可能不再有选区。
    const QPoint mouse = toDesktop(event->position());
    const auto distance = [&mouse](const CaptureOverlay *overlay) { return distanceTo(overlay->m_desktop, mouse); };
    std::ranges::min(covered(), {}, distance)->takeSelection();
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    // 选中标注工具时双击也是在画标注，双击已有的标注是在选中它。
    if (event->button() == Qt::LeftButton && !isOnPanel(event->position()) && !m_tools->tool()
        && targetAt(event->position() - canvasOffset()) == Target::Canvas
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

void CaptureOverlay::updatePanels()
{
    const CaptureOverlay *owner = holder();
    // 选区清除以后，工具栏重新放在下一个选区旁边。
    if (!owner)
        m_toolbarPosition.reset();
    const bool settled = owner && !owner->m_selector.isDragging();
    const QRect shown = settled ? shownSelection().toAlignedRect() : QRect();
    if (settled && owner == this)
        placePanels(panelPlaces(shown.translated(geometry().topLeft())));
    else
        hidePanels();
    // 每个窗口找自己屏幕上的二维码。
    if (!shown.isEmpty())
        m_codes->find(m_image, imagePixels(owner->exportedArea()));
    // 选了标注工具时不显示，不挡住要画的地方。
    m_codes->place((canvasOffset() + imagePosition()).toPoint(), m_tools->tool() ? QRect() : shown);
    if (m_long)
        updatePreview(openMenu() ? m_toolbar->geometry() | openMenu()->geometry() : m_toolbar->geometry());
    updateSizeBar();
}

void CaptureOverlay::updateSizeBar()
{
    const CaptureOverlay *owner = holder();
    // 长截图的范围在滚动时已经定好。
    if (!owner || owner->m_long || owner->m_selector.isDragging() || covered().first() != this) {
        m_sizeBar->hide();
        return;
    }
    m_sizeBar->setSizes(owner->m_selector.pixelSize(), owner->m_selector.maxPixelSize());
    placeSizeBar();
    m_sizeBar->show();
}

void CaptureOverlay::placeSizeBar()
{
    QRect panels;
    for (const QWidget *panel : std::initializer_list<const QWidget *>{m_toolbar, openMenu()}) {
        if (panel && !panel->isHidden())
            panels |= panel->geometry();
    }
    const QSize size = m_sizeBar->size();
    const QRect selection = m_shownSelection.frame & rect();
    const QRect usual = sizeLabelRect(m_shownSelection.frame, size);
    const QRect inside(selection.topLeft() + QPoint(kLabelGap, kLabelGap), size);
    const int sideY = std::min(selection.y(), height() - size.height());
    const QRect right({selection.right() + 1 + kLabelGap, sideY}, size);
    const QRect left({selection.x() - kLabelGap - size.width(), sideY}, size);
    const QRect above = usual.translated(0, panels.top() - kLabelGap - usual.bottom() - 1);
    const QRect below = usual.translated(0, panels.bottom() + 1 + kLabelGap - usual.top());
    const std::array places{usual, inside, right, left, above, below};
    // 选区很小时放在里面会盖住内容，也按不到选区的边。
    const QRect room = selection.adjusted(kLabelGap, kLabelGap, -kLabelGap, -kLabelGap);
    const auto isClear = [&](const QRect &place) {
        return rect().contains(place) && !place.intersects(panels)
            && (room.contains(place) || !place.intersects(selection));
    };
    // 前面的都不行时，工具栏在屏幕的上边，它下面一定放得下。
    m_sizeBar->move(std::find_if(places.begin(), places.end() - 1, isClear)->topLeft());
}

QWidget *CaptureOverlay::openMenu() const
{
    // 换到工具时，延时的按钮要等通知到了才弹起，这时已经该显示工具的菜单。
    return m_tools->tool() || !m_delayAction->isChecked() ? AnnotationView::openMenu() : m_delayMenu;
}

QRect CaptureOverlay::onScreen(const QRect &rect) const
{
    return rect.translated(-geometry().topLeft()) & this->rect();
}

QString CaptureOverlay::sizeLabelText() const
{
    const QSize size = m_long ? m_image.size() : m_selector.pixelSize();
    return QStringLiteral("%1 × %2").arg(size.width()).arg(size.height());
}

// 尺寸标签放在选区或预览框左上角的上方，上方放不下时放进里面。
QRect CaptureOverlay::sizeLabelRect(const QRect &framed, const QSize &size) const
{
    const QPoint corner = (framed & rect()).topLeft();
    QPoint topLeft(corner.x(), corner.y() - kLabelGap - size.height());
    if (topLeft.y() < 0)
        topLeft = corner + QPoint(kLabelGap, kLabelGap);
    topLeft.setX(std::min(topLeft.x(), width() - size.width()));
    return QRect(topLeft, size);
}

QSize CaptureOverlay::sizeOfLabel(const QString &text) const
{
    return QFontMetrics(m_labelFont).size(Qt::TextSingleLine, text) + kLabelPadding * 2;
}

void CaptureOverlay::changeHighlight(Highlight &shown, const Highlight &next)
{
    // 移动时每帧都会到这里。明暗没变的地方不重绘，范围很大时也跟得上刷新。
    update((QRegion(shown.frame) ^ next.frame) | shown.decoration | next.decoration);
    shown = next;
}

void CaptureOverlay::onPreviewChanged()
{
    const QRect frame = onScreen(m_picker->shown());
    Highlight next{frame, {}};
    if (!frame.isEmpty()) {
        const QRect pixels = toPixels(onScreen(m_picker->framed()));
        m_previewLabel = QStringLiteral("(%1, %2)  %3 × %4")
                             .arg(pixels.x())
                             .arg(pixels.y())
                             .arg(pixels.width())
                             .arg(pixels.height());
        next.decoration =
            QRegion(frame) - frame.adjusted(kPreviewBorder, kPreviewBorder, -kPreviewBorder, -kPreviewBorder);
        next.decoration |= sizeLabelRect(frame, sizeOfLabel(m_previewLabel));
    }
    changeHighlight(m_shownPreview, next);
}

void CaptureOverlay::onSelectionUpdated()
{
    m_textures->setSelection(exportedArea().toAlignedRect());
    for (CaptureOverlay *overlay : m_joined)
        overlay->showSelection();
    emit selectionChanged();
}

void CaptureOverlay::showSelection()
{
    const QRect selection = shownSelection().toAlignedRect();
    ui::keepPanelShadowsOff(this, selection);
    // 选中标注的骨架可以伸到选区外面，选区离开这块屏幕时一起消失，铺过来时一起出现。
    if (const CaptureOverlay *owner = holder();
        owner && owner->m_annotations.selected() && selection.isEmpty() != m_shownSelection.frame.isEmpty())
        update();
    Highlight next{selection, {}};
    if (!selection.isEmpty()) {
        constexpr int reach = kResizeHandleSize;
        next.decoration = QRegion(selection.adjusted(-reach, -reach, reach, reach))
            - selection.adjusted(reach, reach, -reach, -reach);
        next.decoration |= sizeLabelRect(selection, sizeOfLabel(holder()->sizeLabelText()));
        // 马赛克的纹理按选区铺到的最清晰的屏幕画，换了屏幕时整个选区都要重绘。
        if (const qreal scale = finest()->imageScale(); std::exchange(m_textureScale, scale) != scale)
            update(selection);
    }
    changeHighlight(m_shownSelection, next);
    updatePanels();
}

} // namespace stasis
