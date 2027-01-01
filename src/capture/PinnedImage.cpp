#include "capture/PinnedImage.h"

#include "capture/CaptureToolbar.h"
#include "capture/CopiedScreenshot.h"
#include "capture/PropertyBar.h"
#include "capture/Shortcuts.h"
#include "capture/ToolState.h"
#include "collage/CollageWindow.h"
#include "output/ImageOutput.h"
#include "platform/ScreenCapture.h"
#include "platform/Windowing.h"
#include "ui/Appearance.h"
#include "ui/Icon.h"
#include "ui/Panel.h"
#include "ui/PanelShadow.h"

#include <QAction>
#include <QColorSpace>
#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QTransform>
#include <QWindow>

#include <algorithm>

namespace stasis {

namespace {

// 离边缘这么近时，拖动的是边或角。
constexpr int kEdgeWidth = 8;
// 缩小时短边至少这么长，否则很难再找到和拖动。原图更小时不能再缩小。
constexpr int kMinSide = 24;
// 放大时长边最多这么长。macOS 能显示的画面最多 16384 个物理像素宽或高。
constexpr int kMaxSide = 8192;
// 不透明度的单位是百分比。太低时会找不到贴图。
constexpr int kMinOpacity = 10;
constexpr int kMaxOpacity = 100;
constexpr int kOpacityPerStep = 5;
// 触摸板滑动多少像素算一格。
constexpr int kTouchpadPixelsPerOpacityStep = 10;
constexpr int kTouchpadPixelsPerZoomStep = 30;
// 不透明度的数值停留多久，单位是毫秒。
constexpr int kOpacityShownTime = 2000;
// 不透明度的数值到贴图左上角的距离。
constexpr int kOpacityGap = 6;

// 和 image 共用像素，只有缩放比例不同。直接改比例会把整张图片复制一份。
QImage withScale(const QImage &image, qreal scale)
{
    auto *owner = new QImage(image);
    QImage shared(
        owner->constBits(), image.width(), image.height(), image.bytesPerLine(), image.format(),
        [](void *data) { delete static_cast<QImage *>(data); }, owner);
    // 保存和复制时要用的信息不会自动带过来。
    shared.setColorSpace(image.colorSpace());
    shared.setDotsPerMeterX(image.dotsPerMeterX());
    shared.setDotsPerMeterY(image.dotsPerMeterY());
    for (const QString &key : image.textKeys())
        shared.setText(key, image.text(key));
    shared.setDevicePixelRatio(scale);
    return shared;
}

Qt::CursorShape cursorFor(Qt::Edges edges)
{
    if (!edges)
        return Qt::ArrowCursor;
    if (edges == (Qt::TopEdge | Qt::LeftEdge) || edges == (Qt::BottomEdge | Qt::RightEdge))
        return Qt::SizeFDiagCursor;
    if (edges == (Qt::TopEdge | Qt::RightEdge) || edges == (Qt::BottomEdge | Qt::LeftEdge))
        return Qt::SizeBDiagCursor;
    return edges & (Qt::LeftEdge | Qt::RightEdge) ? Qt::SizeHorCursor : Qt::SizeVerCursor;
}

} // namespace

PinnedImage::PinnedImage(const QImage &image, const QPoint &topLeft, const QRect &screen)
    : PinnedImage(image, topLeft, screen, new ToolState)
{
}

PinnedImage *PinnedImage::createCentered(const QImage &source, const QPoint &center, QScreen *screen)
{
    // 标注和显示都按截图那样的图片处理，一个像素对应一个物理像素。
    QImage image = output::toScreenshotPixels(source, platform::screenColorSpace(screen));
    image.setDevicePixelRatio(screen->devicePixelRatio());
    // 比屏幕大时，贴图会缩小到放得下。
    const QSizeF size = image.deviceIndependentSize();
    const QSizeF shown = size.scaled(size.boundedTo(screen->size()), Qt::KeepAspectRatio);
    const QPointF topLeft = center - QPointF(shown.width(), shown.height()) / 2;
    return new PinnedImage(image, topLeft.toPoint(), screen->geometry());
}

PinnedImage::PinnedImage(const QImage &image, const QPoint &topLeft, const QRect &screen, ToolState *tools)
    : AnnotationView(image, tools, Qt::Tool | Qt::WindowDoesNotAcceptFocus)
    , m_original(image)
    , m_pixels(image.size())
    , m_stretched(image)
    , m_shown(image)
    , m_opacityWindow(this,
                      Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint
                          | Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus)
    , m_opacityLabel(&m_opacityWindow)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    tools->setParent(this);

    m_finishAction = new QAction(ui::createIcon(QStringLiteral(":/icons/check.svg")), tr("pin.finish"), this);
    m_finishAction->setShortcuts(kConfirmKeys + kLeaveKeys);
    showShortcutInToolTip(m_finishAction);
    connect(m_finishAction, &QAction::triggered, this, &PinnedImage::finish);
    setToolbarItems(m_tools->toolbarItems()
                    + QList<QList<QAction *>>{{}, {m_undoAction}, {m_redoAction}, {}, {m_finishAction}});
    setAnnotating(false);
    ui::addWindowShadows(this);
    ui::onLookChanged(this, [this] {
        if (!m_opacity)
            return;
        updateSystemShadow();
        // 改了窗口标志，层级要重新设。
        platform::preparePinnedWindow(this);
    });
    ui::applyPanelMenuStyle(&m_menu);

    const QSizeF natural = naturalSize();
    const QSize size = sizeAt(std::min({1.0, screen.width() / natural.width(), screen.height() / natural.height()}));
    const auto inside = [](int wanted, int low, int high) { return std::max(low, std::min(wanted, high)); };
    m_place = QRect(QPoint(inside(topLeft.x(), screen.x(), screen.x() + screen.width() - size.width()),
                           inside(topLeft.y(), screen.y(), screen.y() + screen.height() - size.height())),
                    size);
    updateImage();
    updatePanels();

    m_opacityWindow.setAttribute(Qt::WA_TranslucentBackground);
    m_opacityWindow.setAttribute(Qt::WA_ShowWithoutActivating);
    m_opacityLabel.setObjectName(QStringLiteral("opacity"));
    m_opacityLabel.setStyleSheet(QStringLiteral(
        "color: white; background: rgba(0, 0, 0, 180); border-radius: 4px; padding: 3px 6px; font-size: 12px;"));
    m_opacityTimer.setSingleShot(true);
    m_opacityTimer.setInterval(kOpacityShownTime);
    connect(&m_opacityTimer, &QTimer::timeout, &m_opacityWindow, &QWidget::hide);
}

void PinnedImage::fillMenu()
{
    m_menu.clear();
    if (m_opacity)
        m_menu.addAction(tr("pin.finish"), this, &PinnedImage::finish);
    else
        m_menu.addAction(tr("pin.annotate"), this, &PinnedImage::annotate);
    m_menu.addSeparator();
    m_menu.addAction(tr("pin.copy"), this, [this] { copyScreenshot(result(), m_place, this); });
    // 省略号表示会弹出对话框。
    m_menu.addAction(output::savesDirectly() ? tr("pin.save") : tr("pin.saveAs"), this,
                     [this] { output::saveImageFromBackground(result()); });
    m_menu.addAction(tr("pin.addToCollage"), this, [this] { collage::showCollage({result()}); });
    m_menu.addSeparator();
    m_menu.addAction(tr("pin.flipHorizontally"), this, [this] { transform(QTransform::fromScale(-1, 1)); });
    m_menu.addAction(tr("pin.flipVertically"), this, [this] { transform(QTransform::fromScale(1, -1)); });
    m_menu.addAction(tr("pin.rotateLeft"), this, [this] { transform(QTransform().rotate(-90)); });
    m_menu.addAction(tr("pin.rotateRight"), this, [this] { transform(QTransform().rotate(90)); });
    m_menu.addSeparator();
    m_menu.addAction(tr("pin.close"), this, [this] {
        // 标注时贴图接收键盘输入，先交还给原来的程序。
        if (m_opacity)
            setTakesKeyboard(false);
        close();
    });
}

void PinnedImage::showPinned()
{
    platform::preparePinnedWindow(this);
    show();
}

QRect PinnedImage::frame() const
{
    return (m_place & currentScreen()->geometry()).translated(-pos());
}

const QScreen *PinnedImage::screenFor(const QRect &place) const
{
    // 标注时窗口包括工具栏，按图片的中心判断。中心移出屏幕时用窗口所在的。
    const QScreen *screen = QGuiApplication::screenAt(place.center());
    return screen ? screen : this->screen();
}

QRect PinnedImage::panelArea() const
{
    return currentScreen()->availableGeometry();
}

void PinnedImage::updatePanels()
{
    if (!m_opacity) {
        hidePanels();
        clearMask();
        m_window = m_place;
        setGeometry(m_window);
        m_opacityWindow.move(pos() + frame().topLeft() + QPoint(kOpacityGap, kOpacityGap));
        return;
    }
    const PanelPlaces panels = panelPlaces(m_place);
    const QRegion handles = m_annotations.handleArea().translated(m_place.topLeft());
    m_window = panels.toolbar | panels.menu | m_place | handles.boundingRect();
    // 窗口的左上角变了以后，系统先把原来的画面显示在新的位置，等重画完图片才回到原处。
    // 拖动工具栏时每一步都这样，图片会不停地闪，所以窗口先占满屏幕，松开再缩小。
    if (m_draggingToolbar)
        m_window |= panelArea();
    if (m_window != geometry()) {
        setGeometry(m_window);
        update();
    }
    placePanels(panels);
    // 其余的地方是透明的，不接收鼠标。
    QRegion solid = (handles + m_place).translated(-m_window.topLeft());
    for (const QWidget *panel : std::initializer_list<const QWidget *>{m_toolbar, m_propertyBar}) {
        if (panel->isVisibleTo(this))
            solid += panel->geometry();
    }
    setMask(solid);
}

void PinnedImage::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    const QRect image = m_place.translated(-pos());
    painter.save();
    painter.setClipRect(image & event->rect());
    m_shown.paint(painter, image);
    painter.translate(image.topLeft());
    paintAnnotations(painter, (image & event->rect()).translated(-image.topLeft()), m_annotations);
    painter.restore();
    paintSkeleton(painter, m_annotations);
}

AnnotationView::Target PinnedImage::targetAt(const QPointF &pos) const
{
    // 不在标注时，画好的标注和图片是一个整体。
    return m_opacity ? AnnotationView::targetAt(pos) : Target::FrameEdge;
}

bool PinnedImage::isFrameEdge(const QPoint &pos) const
{
    // 选了工具时，从边上也能开始画。
    return !m_tools->tool() && edgesAt((pos - canvasOffset()).toPoint());
}

QCursor PinnedImage::frameCursor(const QPoint &pos) const
{
    return cursorFor(edgesAt(pos));
}

Qt::Edges PinnedImage::edgesAt(const QPoint &pos) const
{
    const int width = m_place.width();
    const int height = m_place.height();
    // 贴图很小时，中间也要留出可以移动它的地方。
    const int marginX = std::min(kEdgeWidth, width / 4);
    const int marginY = std::min(kEdgeWidth, height / 4);
    Qt::Edges edges;
    edges.setFlag(Qt::LeftEdge, pos.x() < marginX);
    edges.setFlag(Qt::RightEdge, pos.x() >= width - marginX);
    edges.setFlag(Qt::TopEdge, pos.y() < marginY);
    edges.setFlag(Qt::BottomEdge, pos.y() >= height - marginY);
    return edges;
}

QSize PinnedImage::sizeAt(qreal scale) const
{
    const QSizeF natural = naturalSize();
    const qreal largest = qreal(kMaxSide) / std::max(natural.width(), natural.height());
    const qreal smallest = std::min({1.0, kMinSide / std::min(natural.width(), natural.height()), largest});
    return (natural * std::clamp(scale, smallest, largest)).toSize();
}

void PinnedImage::zoomAt(const QPointF &pos, qreal scale)
{
    const QSize size = sizeAt(scale);
    if (m_drag || size == m_place.size())
        return;
    // 按取整和限制大小后的实际宽高计算鼠标在新贴图里的位置。
    const QSize change = m_place.size() - size;
    const QPoint offset(qRound(pos.x() * change.width() / m_place.width()),
                        qRound(pos.y() * change.height() / m_place.height()));
    setPlace({m_place.topLeft() + offset, size});
    updateImage();
    updateCursor(pos - offset);
}

QRect PinnedImage::resized(const Drag &drag, const QPoint &offset) const
{
    const QRect &from = drag.place;
    const bool left = drag.edges & Qt::LeftEdge;
    const bool right = drag.edges & Qt::RightEdge;
    const bool top = drag.edges & Qt::TopEdge;
    const bool bottom = drag.edges & Qt::BottomEdge;
    const int width = from.width() + (left ? -offset.x() : right ? offset.x() : 0);
    const int height = from.height() + (top ? -offset.y() : bottom ? offset.y() : 0);

    QSize size;
    if (drag.stretching) {
        const auto limited = [](int wanted, int old) { return std::clamp(wanted, std::min(kMinSide, old), kMaxSide); };
        size = QSize(limited(width, from.width()), limited(height, from.height()));
    } else {
        const QSizeF natural = naturalSize();
        const qreal scaleX = left || right ? width / natural.width() : 0;
        const qreal scaleY = top || bottom ? height / natural.height() : 0;
        size = sizeAt(std::max(scaleX, scaleY));
    }
    // 对面的边或角不动。只拖一条边时，另一个方向从中间向两边变。
    const QSize change = from.size() - size;
    const int x = left ? change.width() : right ? 0 : change.width() / 2;
    const int y = top ? change.height() : bottom ? 0 : change.height() / 2;
    return QRect(from.topLeft() + QPoint(x, y), size);
}

QRect PinnedImage::moved(const Drag &drag, const QPointF &mouse) const
{
    const auto placeOn = [&](const QScreen *screen) {
        return drag.place.translated(platform::positionOn(mouse, screen).toPoint() - drag.pos);
    };
    const auto isInside = [](const QRect &place, const QScreen *screen) {
        return screen->geometry().contains(place.center());
    };
    const QScreen *current = currentScreen();
    QRect place = placeOn(current);
    if (isInside(place, current))
        return place;
    // 换到另一块屏幕以后坐标和大小会变，中心可能又回到原来的屏幕。只换到能停住的屏幕上，否则会来回跳。
    for (const QScreen *screen : QGuiApplication::screens()) {
        if (isInside(placeOn(screen), screen))
            return placeOn(screen);
    }
    // 放在哪块屏幕上，中心都会落到另一块。先停在缩放较大的屏幕边上，等鼠标再走远一点。那时图片更大，鼠标还在它里面。
    if (const QScreen *next = QGuiApplication::screenAt(place.center())) {
        const QScreen *larger = next->devicePixelRatio() > current->devicePixelRatio() ? next : current;
        const QRect bounds = larger->geometry();
        place = placeOn(larger);
        const QPoint center = place.center();
        place.moveCenter({std::clamp(center.x(), bounds.left(), bounds.right()),
                          std::clamp(center.y(), bounds.top(), bounds.bottom())});
    }
    return place;
}

void PinnedImage::pressFrame(QMouseEvent *event)
{
    const QPoint pos = platform::positionOn(event->globalPosition(), currentScreen()).toPoint();
    m_drag = Drag{pos, m_place, edgesAt(pos - m_place.topLeft())};
    if (!m_opacity)
        setTakesKeyboard(true);
}

bool PinnedImage::dragFrame(QMouseEvent *event)
{
    if (!m_drag)
        return false;
    // 窗口跟着鼠标移动，所以按全局坐标计算拖了多远。
    if (!m_drag->edges) {
        const QRect place = moved(*m_drag, event->globalPosition());
        // 拖动过的工具栏跟着图片移动。
        if (m_toolbarPosition)
            *m_toolbarPosition += place.topLeft() - m_place.topLeft();
        setPlace(place);
        return true;
    }
    m_drag->stretching = event->modifiers().testFlag(Qt::ShiftModifier);
    const QPointF mouse = platform::positionOn(event->globalPosition(), screenFor(m_drag->place));
    setPlace(resized(*m_drag, mouse.toPoint() - m_drag->pos));
    return true;
}

void PinnedImage::releaseFrame(QMouseEvent *)
{
    if (m_drag && m_drag->stretching) {
        // 按新的形状放大或缩小其中一个方向，另一个方向的像素不变。两个方向一起放大或缩小的部分不算。
        const QSizeF natural = m_original.deviceIndependentSize();
        const qreal x = m_place.width() / natural.width();
        const qreal y = m_place.height() / natural.height();
        const qreal scale = std::clamp(1.0, std::min(x, y), std::max(x, y));
        const QSizeF pixels(m_original.width() * x / scale, m_original.height() * y / scale);
        m_pixels = pixels.toSize().expandedTo({1, 1});
        stretch();
    }
    if (m_drag && m_drag->edges)
        updateImage();
    if (m_drag && !m_opacity)
        setTakesKeyboard(false);
    m_drag.reset();
}

void PinnedImage::setPlace(const QRect &place)
{
    m_annotations.transform(
        QTransform::fromScale(qreal(place.width()) / m_place.width(), qreal(place.height()) / m_place.height()));
    m_place = place;
    // 窗口的位置、正在编辑的文字和手柄都跟着更新。
    updateAnnotations({});
    update();
}

bool PinnedImage::event(QEvent *event)
{
    // 改显示缩放时，Qt 只更新 windowHandle() 的位置和大小，不通知控件。
    const auto type = event->type();
    if (type == QEvent::Move || type == QEvent::Resize || type == QEvent::DevicePixelRatioChange)
        followWindow();
    return AnnotationView::event(event);
}

void PinnedImage::followWindow()
{
    if (windowHandle()->geometry() == m_window)
        return;
    // 位置和大小分两次通知，等两次都结束再处理。
    QMetaObject::invokeMethod(
        this,
        [this] {
            const QRect now = windowHandle()->geometry();
            if (now == m_window)
                return;
            const auto change = QTransform::fromTranslate(-m_window.x(), -m_window.y())
                * QTransform::fromScale(qreal(now.width()) / m_window.width(), qreal(now.height()) / m_window.height())
                * QTransform::fromTranslate(now.x(), now.y());
            setPlace(change.mapRect(QRectF(m_place)).toRect());
            updateImage();
        },
        Qt::QueuedConnection);
}

void PinnedImage::stretch()
{
    m_stretched = m_pixels == m_original.size()
        ? m_original
        : m_original.scaled(m_pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

void PinnedImage::updateImage()
{
    // 让图片的一个逻辑像素等于屏幕上的一个逻辑像素。贴图缩放过时，标注仍然画在鼠标的位置，粗细也和看到的一样。
    // 宽和高取整后比例可能略有不同，取较小的，图片的坐标范围才盖得住整个贴图。
    m_image = withScale(
        m_stretched, std::min(qreal(m_pixels.width()) / m_place.width(), qreal(m_pixels.height()) / m_place.height()));
    m_textures = std::make_shared<annotation::MosaicTextures>(QList<annotation::Picture>{{m_image}});
    m_textures->setSelection(exportedArea().toAlignedRect());
}

void PinnedImage::mousePressEvent(QMouseEvent *event)
{
    if (!m_opacity && event->button() == Qt::MiddleButton) {
        zoomAt(event->position(), 1.0);
        setWindowOpacity(1.0);
        m_opacityWindow.hide();
        m_wheel.reset();
        m_opacityWheel.reset();
        return;
    }
    AnnotationView::mousePressEvent(event);
}

void PinnedImage::mouseMoveEvent(QMouseEvent *event)
{
    // 工具栏旁边透明的地方属于下面的程序，指针由它决定。
    if (!event->buttons() && !mask().isEmpty() && !mask().contains(event->position().toPoint()))
        return;
    AnnotationView::mouseMoveEvent(event);
}

void PinnedImage::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_opacity)
        AnnotationView::mouseDoubleClickEvent(event);
    else if (event->button() == Qt::LeftButton)
        close();
}

void PinnedImage::wheelEvent(QWheelEvent *event)
{
    if (m_opacity) {
        AnnotationView::wheelEvent(event);
        return;
    }
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        const int steps = m_opacityWheel.add(event, kTouchpadPixelsPerOpacityStep);
        if (steps == 0)
            return;
        const int opacity = qRound(windowOpacity() * 100) + steps * kOpacityPerStep;
        setWindowOpacity(std::clamp(opacity, kMinOpacity, kMaxOpacity) / 100.0);
        showOpacity();
        return;
    }
    const int steps = m_wheel.add(event, kTouchpadPixelsPerZoomStep);
    if (steps == 0)
        return;
    // 用长边计算当前比例，短边取整的误差对长截图影响很大。
    const QSizeF natural = naturalSize();
    const qreal scale = std::max(m_place.width(), m_place.height()) / std::max(natural.width(), natural.height());
    zoomAt(event->position(), scale * ui::wheelZoomFactor(steps));
}

void PinnedImage::showOpacity()
{
    m_opacityLabel.setText(tr("pin.opacity").arg(qRound(windowOpacity() * 100)));
    m_opacityLabel.adjustSize();
    m_opacityWindow.resize(m_opacityLabel.size());
    platform::prepareOverlayWindow(&m_opacityWindow);
    m_opacityWindow.show();
    m_opacityTimer.start();
}

void PinnedImage::contextMenuEvent(QContextMenuEvent *event)
{
    if (!isOnPanel(event->pos())) {
        fillMenu();
        platform::preparePopupWindow(&m_menu);
        m_menu.popup(event->globalPos());
    }
}

void PinnedImage::transform(const QTransform &transform)
{
    m_original = m_original.transformed(transform);
    m_pixels = transform.mapRect(QRect(QPoint(), m_pixels)).size();
    stretch();
    m_shown = ui::ScaledImage(m_original);

    // 变换以后图片的左上角仍然是原点。
    const QRectF turned = transform.mapRect(QRectF(QPointF(), m_place.size()));
    m_annotations.transform(transform * QTransform::fromTranslate(-turned.x(), -turned.y()));
    // 旋转后宽和高互换，中心不动。
    const QSize size = turned.size().toSize();
    const QSize change = m_place.size() - size;
    m_place = QRect(m_place.topLeft() + QPoint(change.width() / 2, change.height() / 2), size);
    updateImage();
    updateAnnotations({});
    update();
}

void PinnedImage::setTakesKeyboard(bool takes)
{
    windowHandle()->setFlag(Qt::WindowDoesNotAcceptFocus, !takes);
    platform::preparePinnedWindow(this);
    if (takes)
        activateWindow();
    else
        platform::releaseKeyboard(this);
}

void PinnedImage::updateSystemShadow()
{
    windowHandle()->setFlag(Qt::NoDropShadowWindowHint, m_opacity && ui::hasPanelShadow(m_toolbar));
}

void PinnedImage::setAnnotating(bool annotating)
{
    m_tools->setEnabled(annotating);
    m_finishAction->setEnabled(annotating);
}

void PinnedImage::annotate()
{
    m_opacity = windowOpacity();
    setWindowOpacity(1);
    m_opacityWindow.hide();
    setAnnotating(true);
    updatePanels();
    updateSystemShadow();
    setTakesKeyboard(true);
}

void PinnedImage::finish()
{
    finishAnnotating();
    setWindowOpacity(*m_opacity);
    m_opacity.reset();
    m_toolbarPosition.reset();
    m_draggingToolbar = false;
    setAnnotating(false);
    updatePanels();
    updateSystemShadow();
    setTakesKeyboard(false);
}

QImage PinnedImage::result() const
{
    finishReading();
    QImage image = annotatedImage(m_image.rect(), m_annotations);
    image.setDevicePixelRatio(m_original.devicePixelRatio());
    return image;
}

} // namespace stasis
