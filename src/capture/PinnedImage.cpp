#include "capture/PinnedImage.h"

#include "capture/CaptureToolbar.h"
#include "capture/CopiedScreenshot.h"
#include "capture/PanelLayout.h"
#include "capture/PropertyBar.h"
#include "capture/Shortcuts.h"
#include "capture/ToolState.h"
#include "output/ImageOutput.h"
#include "platform/Windowing.h"
#include "ui/Icon.h"

#include <QAction>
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
// 触摸板每滑动这么多像素，不透明度改变一格。
constexpr int kTouchpadPixelsPerStep = 10;
// 不透明度的数值停留多久，单位是毫秒。
constexpr int kOpacityShownTime = 2000;
// 不透明度的数值到贴图左上角的距离。
constexpr int kOpacityGap = 6;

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

PinnedImage::PinnedImage(const QImage &image, const QPoint &topLeft, const QRect &screen, ToolState *tools)
    : AnnotationView(image, tools, Qt::Tool | Qt::WindowDoesNotAcceptFocus)
    , m_original(image)
    , m_pixels(image.size())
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

    m_finishAction = new QAction(ui::createIcon(QStringLiteral(":/icons/check.svg")), tr("完成标注"), this);
    m_finishAction->setShortcuts(kConfirmKeys + kLeaveKeys);
    showShortcutInToolTip(m_finishAction);
    connect(m_finishAction, &QAction::triggered, this, &PinnedImage::finish);
    setToolbarItems({{}, {m_finishAction}});
    setAnnotating(false);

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

    QAction *annotateAction = m_menu.addAction(tr("标注"), this, &PinnedImage::annotate);
    QAction *leaveAction = m_menu.addAction(tr("完成标注"), this, &PinnedImage::finish);
    m_menu.addSeparator();
    m_menu.addAction(tr("复制图片"), this, [this] { copyScreenshot(result(), m_place, this); });
    QAction *saveAction = m_menu.addAction({}, this, &PinnedImage::save);
    m_menu.addSeparator();
    m_menu.addAction(tr("水平翻转"), this, [this] { transform(QTransform::fromScale(-1, 1)); });
    m_menu.addAction(tr("垂直翻转"), this, [this] { transform(QTransform::fromScale(1, -1)); });
    m_menu.addAction(tr("向左旋转 90°"), this, [this] { transform(QTransform().rotate(-90)); });
    m_menu.addAction(tr("向右旋转 90°"), this, [this] { transform(QTransform().rotate(90)); });
    connect(&m_menu, &QMenu::aboutToShow, this, [this, annotateAction, leaveAction, saveAction] {
        // 省略号表示会弹出对话框。
        saveAction->setText(output::savesDirectly() ? tr("保存图片") : tr("保存图片…"));
        annotateAction->setVisible(!m_opacity);
        leaveAction->setVisible(m_opacity.has_value());
        platform::preparePopupWindow(&m_menu);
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
    // 贴图在菜单栏和程序坞下面，工具栏要避开它们。
    const QRect usable = currentScreen()->availableGeometry();
    const QPoint panels =
        usable.topLeft() + panelPosition(panelsSize(), (m_place & usable).translated(-usable.topLeft()), usable.size());

    const QRegion handles = m_annotations.handleArea().translated(m_place.topLeft());
    m_window = QRect(panels, panelsSize()) | m_place | handles.boundingRect();
    if (m_window != geometry()) {
        setGeometry(m_window);
        update();
    }
    placePanels(panels - m_window.topLeft());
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
    const QRect image(canvasOffset(), m_place.size());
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
    return !m_tools->tool() && edgesAt(pos - canvasOffset());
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
        setPlace(moved(*m_drag, event->globalPosition()));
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

void PinnedImage::updateImage()
{
    m_image = m_pixels == m_original.size()
        ? m_original
        : m_original.scaled(m_pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    // 让图片的一个逻辑像素等于屏幕上的一个逻辑像素。贴图缩放过时，标注仍然画在鼠标的位置，粗细也和看到的一样。
    // 宽和高取整后比例可能略有不同，取较小的，图片的坐标范围才盖得住整个贴图。
    m_image.setDevicePixelRatio(
        std::min(qreal(m_pixels.width()) / m_place.width(), qreal(m_pixels.height()) / m_place.height()));
    m_textures = std::make_shared<annotation::MosaicTextures>(QList<annotation::Picture>{{m_image}});
    m_textures->setSelection(exportedArea());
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
    const int steps = m_wheel.add(event, kTouchpadPixelsPerStep);
    const int opacity = qRound(windowOpacity() * 100) + steps * kOpacityPerStep;
    setWindowOpacity(std::clamp(opacity, kMinOpacity, kMaxOpacity) / 100.0);
    if (steps != 0)
        showOpacity();
}

void PinnedImage::showOpacity()
{
    m_opacityLabel.setText(tr("不透明度：%1%").arg(qRound(windowOpacity() * 100)));
    m_opacityLabel.adjustSize();
    m_opacityWindow.resize(m_opacityLabel.size());
    platform::prepareOverlayWindow(&m_opacityWindow);
    m_opacityWindow.show();
    m_opacityTimer.start();
}

void PinnedImage::contextMenuEvent(QContextMenuEvent *event)
{
    if (!isOnPanel(event->pos()))
        m_menu.popup(event->globalPos());
}

void PinnedImage::transform(const QTransform &transform)
{
    m_original = m_original.transformed(transform);
    m_pixels = transform.mapRect(QRect(QPoint(), m_pixels)).size();
    m_shown = ScaledImage(m_original);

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
    setTakesKeyboard(true);
}

void PinnedImage::finish()
{
    finishAnnotating();
    setWindowOpacity(*m_opacity);
    m_opacity.reset();
    setAnnotating(false);
    updatePanels();
    setTakesKeyboard(false);
}

QImage PinnedImage::result() const
{
    finishReading();
    QImage image = annotatedImage(m_image.rect(), m_annotations);
    image.setDevicePixelRatio(m_original.devicePixelRatio());
    return image;
}

void PinnedImage::save()
{
    // 弹出对话框时才要到前台。
    const bool asks = !output::savesDirectly();
    if (asks)
        platform::activateApp();
    output::saveImage(result());
    if (asks)
        platform::restorePreviousApp();
}

} // namespace stasis
