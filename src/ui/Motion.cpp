#include "ui/Motion.h"

#include "platform/ScreenRefresh.h"
#include "ui/Colors.h"
#include "ui/Panel.h"
#include "ui/PanelShadow.h"
#include "ui/Style.h"

#include <QAnimationDriver>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointer>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QWidget>

#include <algorithm>
#include <memory>
#include <utility>

namespace stasis::ui {

namespace {

const QString kFadeName = QStringLiteral("stasisFade");
const QString kWindowFadeName = QStringLiteral("stasisWindowFade");
const QString kMotionName = QStringLiteral("stasisMotion");
const QString kCrossfadeName = QStringLiteral("stasisCrossfade");

constexpr qreal kCrossfadeOffset = 16.0;
constexpr qreal kCrossfadeOutEnd = 0.45;

constexpr qreal kSlideOffset = 8.0;
constexpr int kSlideInDuration = 160;
constexpr int kSlideOutDuration = 120;
constexpr int kSlideSwitchDuration = 220;
// 交叠式向左切换：旧内容在 [0, kOutEnd] 向左轻退，新内容在 [kInStart, 1] 从右向左轻入；
// 相邻或重叠的面板在切换期间共用一块 100% 实心的圆角底板平滑形变，在深色遮罩上不会透底闪动。
constexpr qreal kOutEnd = 0.56;
constexpr qreal kInStart = 0.18;

class SmoothAnimationDriver : public QAnimationDriver {
public:
    using QAnimationDriver::QAnimationDriver;
    ~SmoothAnimationDriver() override { stop(); }

    qint64 elapsed() const override { return m_clock.elapsed() - m_skipped; }

    void play(QVariantAnimation *animation)
    {
        animation->start();
        // 别的动画正在播时，Qt 也是先排队，之后才让新的跟着走。
        QMetaObject::invokeMethod(this, [this] { m_isStarting = true; }, Qt::QueuedConnection);
    }

protected:
    void start() override
    {
        m_clock.start();
        m_lastRefresh = 0;
        m_skipped = 0;
        m_isStarting = true;
        m_watcher = platform::watchScreenRefresh([this](int interval) { refresh(interval); });
        QAnimationDriver::start();
    }

    void stop() override
    {
        m_watcher.reset();
        QAnimationDriver::stop();
    }

private:
    void refresh(int interval)
    {
        const qint64 now = m_clock.elapsed();
        // 动画启动时还要布局和画第一帧，这段时间最多算一帧，否则画面一出来就已经走了一大截。
        if (std::exchange(m_isStarting, false))
            m_skipped += std::max(now - m_lastRefresh - interval, qint64(0));
        m_lastRefresh = now;
        advance();
    }

    // 只在有动画时监听，平时不占用资源。
    std::unique_ptr<platform::ScreenRefreshWatcher> m_watcher;
    QElapsedTimer m_clock;
    qint64 m_lastRefresh = 0;
    // 动画的时间比 m_clock 少走了多少。
    qint64 m_skipped = 0;
    // 上次刷新以后有动画启动。
    bool m_isStarting = false;
};

SmoothAnimationDriver *driver = nullptr;

QEasingCurve cubicBezier(qreal x1, qreal y1, qreal x2, qreal y2)
{
    QEasingCurve curve(QEasingCurve::BezierSpline);
    curve.addCubicBezierSegment(QPointF(x1, y1), QPointF(x2, y2), QPointF(1.0, 1.0));
    return curve;
}

// 交叠切换进行到 progress 时，旧画面退出了多少，在 end 时完全退出。
qreal exited(qreal progress, qreal end)
{
    return easeExit().valueForProgress(std::min(progress / end, 1.0));
}

// 交叠切换进行到 progress 时，新画面进入了多少。
qreal entered(qreal progress)
{
    return easeOut().valueForProgress(std::max(progress - kInStart, 0.0) / (1.0 - kInStart));
}

QString slideOverlayName(PanelLayer layer)
{
    return QStringLiteral("stasisSlide%1").arg(int(layer));
}

QVariantAnimation *findAnimation(QWidget *widget, const QString &name)
{
    return widget->findChild<QVariantAnimation *>(name, Qt::FindDirectChildrenOnly);
}

QVariantAnimation *createAnimation(QWidget *widget, const QString &name, qreal from, qreal to, int duration,
                                   const QEasingCurve &curve)
{
    delete findAnimation(widget, name);
    auto *animation = new QVariantAnimation(widget);
    animation->setObjectName(name);
    animation->setDuration(duration);
    animation->setEasingCurve(curve);
    animation->setStartValue(from);
    animation->setEndValue(to);
    return animation;
}

// 盖在最上面用快照画过渡的一层，不接收鼠标，播完自己销毁。
class SnapshotOverlay : public QWidget {
public:
    // 马上结束，露出下面真实的控件。
    virtual void finish()
    {
        setObjectName({});
        m_motion.stop();
        hide();
        deleteLater();
    }

protected:
    SnapshotOverlay(QWidget *parent, const QString &name)
        : QWidget(parent)
        , m_motion(this, 0.0, [this] { showProgress(); })
    {
        setObjectName(name);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        connect(&m_motion, &QVariantAnimation::finished, this, [this] { finish(); });
    }

    qreal progress() const { return m_motion.value(); }
    // 进度变了以后重画。
    virtual void showProgress() { update(); }

    void start(int duration, const QEasingCurve &curve)
    {
        show();
        raise();
        m_motion.play(1.0, duration, curve);
    }

private:
    Motion m_motion;
};

// 盖在 QStackedWidget 上层的整页快照交叉淡入淡出层：绕过子滚动区与嵌套透明效果无法整体淡入的限制。
class CrossfadeOverlay : public SnapshotOverlay {
public:
    CrossfadeOverlay(QStackedWidget *stack, QPixmap before, QPixmap after, int duration)
        : SnapshotOverlay(stack, kCrossfadeName)
        , m_before(std::move(before))
        , m_after(std::move(after))
    {
        // 整页过渡层自己画满不透明背景，避免每帧重绘时把底下滚动页里的几十个控件全部重画一遍。
        setAttribute(Qt::WA_OpaquePaintEvent);
        setGeometry(stack->rect());
        stack->installEventFilter(this);
        start(duration, QEasingCurve::Linear);
    }

protected:
    // 快照是按原来的大小抓的，大小变了就对不上下面的页面，马上结束。
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            finish();
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), palette().color(QPalette::Window));
        // 和截图工具栏一致的左右交叠衔接：旧页先向左轻退，新页从右向左平滑滑入。
        const qreal out = exited(progress(), kCrossfadeOutEnd);
        painter.setOpacity(1.0 - out);
        painter.drawPixmap(QPointF(-kCrossfadeOffset * out, 0), m_before);
        const qreal in = entered(progress());
        painter.setOpacity(in);
        painter.drawPixmap(QPointF(kCrossfadeOffset * (1.0 - in), 0), m_after);
    }

private:
    QPixmap m_before;
    QPixmap m_after;
};

// 用快照绘制二级、三级面板的向左滑入、滑出和交叠切换；真实的面板始终停在最终位置，可立即响应操作。
class SlideOverlay : public SnapshotOverlay {
public:
    SlideOverlay(QWidget *container, PanelLayer layer, Snapshot outgoing, QWidget *incoming, Snapshot incomingShot)
        : SnapshotOverlay(container, slideOverlayName(layer))
        , m_outgoing(std::move(outgoing))
        , m_incoming(incoming)
        , m_incomingShot(std::move(incomingShot))
    {
        if (m_outgoing.isValid())
            m_outRect = localRect(container, m_outgoing.globalRect);
        if (m_incomingShot.isValid())
            m_inRect = localRect(container, m_incomingShot.globalRect);
        m_morph = m_outgoing.isValid() && m_incomingShot.isValid() && m_outRect.intersects(m_inRect);

        QRect bounds;
        if (m_morph) {
            bounds = m_outRect | m_inRect;
        } else {
            if (m_outgoing.isValid())
                bounds |= m_outRect.adjusted(-int(kSlideOffset), 0, 0, 0);
            if (m_incomingShot.isValid())
                bounds |= m_inRect.adjusted(0, 0, int(kSlideOffset), 0);
        }
        setGeometry(bounds & container->rect());

        if (m_incoming) {
            auto *effect = new QGraphicsOpacityEffect(m_incoming);
            effect->setOpacity(0.0);
            m_incoming->setGraphicsEffect(effect);
            m_incoming->installEventFilter(this);
            updatePanelShadow(m_incoming);
        }
        if (m_outgoing.hasShadow || m_incomingShot.hasShadow) {
            m_shadow = new PanelShadowLayer(container, [this](QPainter &painter) { paintShadows(painter); });
            m_shadow->cover(bounds);
            m_shadow->show();
        }

        if (m_outgoing.isValid() && m_incomingShot.isValid())
            start(kSlideSwitchDuration, QEasingCurve::Linear);
        else if (m_incomingShot.isValid())
            start(kSlideInDuration, easeOut());
        else
            start(kSlideOutDuration, easeExit());
    }

    ~SlideOverlay() override
    {
        restoreIncoming();
        delete m_shadow;
    }

    // 只在退场动画时把旧快照交出去，让紧随其后的入场衔接为交叠切换。
    Snapshot takeOutgoingIfClosing() { return m_incoming ? Snapshot{} : std::exchange(m_outgoing, {}); }

    void finish() override
    {
        restoreIncoming();
        delete m_shadow;
        SnapshotOverlay::finish();
    }

protected:
    void showProgress() override
    {
        update();
        if (m_shadow)
            m_shadow->refresh();
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Hide)
            finish();
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        if (m_morph) {
            paintMorph(painter);
            return;
        }
        if (m_outgoing.isValid())
            paintOutgoing(painter, outgoingProgress());
        if (m_incomingShot.isValid())
            paintIncoming(painter, incomingProgress());
    }

private:
    static QRect localRect(const QWidget *container, const QRect &globalRect)
    {
        return {container->mapFromGlobal(globalRect.topLeft()), globalRect.size()};
    }

    static void drawCropped(QPainter &painter, const QPixmap &pixmap, const QPointF &topLeft, qreal opacity)
    {
        const qreal dpr = pixmap.devicePixelRatioF();
        const QSizeF logical = QSizeF(pixmap.size()) / dpr;
        // 裁掉外圈 1 像素边框，由实心圆角外框统一描边，避免内部出现重影竖线。
        const QRectF source(dpr, dpr, (logical.width() - 2.0) * dpr, (logical.height() - 2.0) * dpr);
        const QRectF target(topLeft + QPointF(1.0, 1.0), logical - QSizeF(2.0, 2.0));
        painter.setOpacity(opacity);
        painter.drawPixmap(target, pixmap, source);
    }

    // 旧面板退出了多少，新面板进入了多少。两块都有时交叠着切换。
    qreal outgoingProgress() const { return m_incomingShot.isValid() ? exited(progress(), kOutEnd) : progress(); }
    qreal incomingProgress() const { return m_outgoing.isValid() ? entered(progress()) : progress(); }

    // 交叠切换时底板现在的位置，container 的坐标。
    QRectF shellRect() const
    {
        const qreal shellE = easeInOut().valueForProgress(progress());
        const QRectF from(m_outRect);
        const QRectF to(m_inRect);
        return {from.x() + (to.x() - from.x()) * shellE, from.y() + (to.y() - from.y()) * shellE,
                from.width() + (to.width() - from.width()) * shellE,
                from.height() + (to.height() - from.height()) * shellE};
    }

    // 阴影和快照一起移动、一起淡入淡出。
    void paintShadows(QPainter &painter) const
    {
        if (m_morph) {
            paintPanelShadow(painter, parentWidget(), shellRect(), m_inRect.size());
            return;
        }
        if (m_outgoing.isValid()) {
            painter.setOpacity(1.0 - outgoingProgress());
            paintPanelShadow(painter, parentWidget(),
                             QRectF(m_outRect).translated(-kSlideOffset * outgoingProgress(), 0), m_outRect.size());
        }
        if (m_incomingShot.isValid()) {
            painter.setOpacity(incomingProgress());
            paintPanelShadow(painter, parentWidget(),
                             QRectF(m_inRect).translated(kSlideOffset * (1.0 - incomingProgress()), 0),
                             m_inRect.size());
        }
    }

    void paintMorph(QPainter &painter) const
    {
        const QPointF from = m_outRect.topLeft() - pos();
        const QPointF to = m_inRect.topLeft() - pos();
        const QRectF shell = shellRect().translated(-pos());

        const PanelColors colors = panelColors();
        const PanelShape shape = panelShape();
        QPainterPath borderPath;
        borderPath.addRoundedRect(shell.adjusted(0.5, 0.5, -0.5, -0.5), shape.radius - 0.5, shape.radius - 0.5);
        QPainterPath clipPath;
        clipPath.addRoundedRect(shell.adjusted(1.0, 1.0, -1.0, -1.0), shape.radius - 1.0, shape.radius - 1.0);

        painter.setRenderHint(QPainter::Antialiasing);
        // 切换期间面板底板全程保持 100% 实心，在深色截图遮罩上绝不透底闪动。
        painter.fillPath(borderPath, colors.background);

        painter.save();
        painter.setClipPath(clipPath);
        const qreal out = exited(progress(), kOutEnd);
        drawCropped(painter, m_outgoing.pixmap, from + QPointF(-kSlideOffset * out, 0), 1.0 - out);
        const qreal in = entered(progress());
        drawCropped(painter, m_incomingShot.pixmap, to + QPointF(kSlideOffset * (1.0 - in), 0), in);
        painter.restore();

        const qreal border = m_shadow ? shape.shadowedBorderOpacity : shape.borderOpacity;
        painter.setPen(QPen(withOpacity(colors.text, border), 1.0));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(borderPath);
    }

    void paintOutgoing(QPainter &painter, qreal progress) const
    {
        painter.setOpacity(1.0 - progress);
        painter.drawPixmap(QPointF(m_outRect.topLeft() - pos()) + QPointF(-kSlideOffset * progress, 0),
                           m_outgoing.pixmap);
    }

    void paintIncoming(QPainter &painter, qreal progress) const
    {
        painter.setOpacity(progress);
        painter.drawPixmap(QPointF(m_inRect.topLeft() - pos()) + QPointF(kSlideOffset * (1.0 - progress), 0),
                           m_incomingShot.pixmap);
    }

    void restoreIncoming()
    {
        if (!m_incoming)
            return;
        m_incoming->removeEventFilter(this);
        m_incoming->setGraphicsEffect(nullptr);
        updatePanelShadow(m_incoming);
        m_incoming = nullptr;
    }

    Snapshot m_outgoing;
    QPointer<QWidget> m_incoming;
    Snapshot m_incomingShot;
    QRect m_outRect;
    QRect m_inRect;
    bool m_morph = false;
    // 窗口销毁时可能先于这一层销毁。
    QPointer<PanelShadowLayer> m_shadow;
};

SlideOverlay *findSlideOverlay(const QWidget *container, PanelLayer layer)
{
    return static_cast<SlideOverlay *>(
        container->findChild<QWidget *>(slideOverlayName(layer), Qt::FindDirectChildrenOnly));
}

} // namespace

void installSmoothAnimations()
{
    driver = new SmoothAnimationDriver(qApp);
    driver->install();
}

QEasingCurve easeOut()
{
    return cubicBezier(0.22, 1.0, 0.36, 1.0);
}

QEasingCurve easeOutSoft()
{
    return cubicBezier(0.22, 0.88, 0.36, 1.0);
}

QEasingCurve easeOutEven()
{
    return cubicBezier(0.0, 0.0, 0.58, 1.0);
}

QEasingCurve easeInOut()
{
    return cubicBezier(0.32, 0.72, 0.0, 1.0);
}

QEasingCurve easeExit()
{
    return cubicBezier(0.4, 0.0, 0.2, 1.0);
}

QEasingCurve ease()
{
    return cubicBezier(0.25, 0.1, 0.35, 1.0);
}

Motion::Motion(QWidget *widget, const QVariant &value)
    : Motion(widget, value, [widget] { widget->update(); })
{
}

Motion::Motion(QObject *parent, const QVariant &value, std::function<void()> onChanged)
    : QVariantAnimation(parent)
    , m_value(value)
    , m_onChanged(std::move(onChanged))
{
    setObjectName(kMotionName);
    connect(this, &QVariantAnimation::valueChanged, parent, [this](const QVariant &now) { change(now); });
}

void Motion::play(const QVariant &target, int duration, const QEasingCurve &curve)
{
    stop();
    {
        // 改时长和曲线时，QVariantAnimation 会按上一次播到的地方重算现在的值。
        const QSignalBlocker blocker(this);
        setDuration(duration);
        setEasingCurve(curve);
        setStartValue(m_value);
        setEndValue(target);
    }
    driver->play(this);
}

void Motion::jump(const QVariant &value)
{
    stop();
    change(value);
}

void Motion::change(const QVariant &value)
{
    m_value = value;
    m_onChanged();
}

Snapshot captureSnapshot(QWidget *widget)
{
    const qreal dpr = widget->devicePixelRatioF();
    QPixmap pixmap(widget->size() * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);
    // 面板可能正藏在 0 透明度的效果后面，抓图时先临时停用。
    QGraphicsEffect *effect = widget->graphicsEffect();
    if (effect)
        effect->setEnabled(false);
    // 不传 DrawWindowBackground，避免把圆角面板四个角外的透明区域填成方形底色。
    widget->render(&pixmap, QPoint(), QRegion(), QWidget::DrawChildren);
    if (effect)
        effect->setEnabled(true);
    return {pixmap, QRect(widget->mapToGlobal(QPoint()), widget->size()), hasPanelShadow(widget)};
}

void crossfadeSwitch(QStackedWidget *stack, int index, int duration)
{
    const QPixmap before = stack->grab();
    if (auto *existing =
            static_cast<CrossfadeOverlay *>(stack->findChild<QWidget *>(kCrossfadeName, Qt::FindDirectChildrenOnly)))
        existing->finish();
    stack->setCurrentIndex(index);
    // 滚动区第一次显示滚动条会再次触发布局，派发两轮确保抓到的新页已是最终宽度。
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
    const QPixmap after = stack->grab();
    new CrossfadeOverlay(stack, before, after, duration);
}

void slidePanel(QWidget *container, PanelLayer layer, Snapshot outgoing, QWidget *incoming)
{
    if (SlideOverlay *existing = findSlideOverlay(container, layer)) {
        if (!outgoing.isValid() && incoming)
            outgoing = existing->takeOutgoingIfClosing();
        existing->finish();
    }
    if (!container->isVisible())
        return;
    Snapshot incomingShot;
    if (incoming) {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        incomingShot = captureSnapshot(incoming);
    }
    new SlideOverlay(container, layer, std::move(outgoing), incoming, std::move(incomingShot));
}

void slidePanelOut(QWidget *panel, PanelLayer layer)
{
    const Snapshot outgoing = captureSnapshot(panel);
    panel->hide();
    slidePanel(panel->parentWidget(), layer, outgoing, nullptr);
}

void stopSlidePanel(QWidget *container, PanelLayer layer)
{
    if (SlideOverlay *existing = findSlideOverlay(container, layer))
        existing->finish();
}

void fadeIn(QWidget *widget, int duration)
{
    if (widget->isVisible())
        return;
    auto *effect = new QGraphicsOpacityEffect(widget);
    effect->setOpacity(0.0);
    widget->setGraphicsEffect(effect);
    QVariantAnimation *animation = createAnimation(widget, kFadeName, 0.0, 1.0, duration, easeOut());
    QObject::connect(animation, &QVariantAnimation::valueChanged, effect, [widget, effect](const QVariant &value) {
        effect->setOpacity(value.toReal());
        updatePanelShadow(widget);
    });
    QObject::connect(animation, &QVariantAnimation::finished, widget, [widget] { widget->setGraphicsEffect(nullptr); });
    widget->show();
    driver->play(animation);
}

void fadeWindowIn(QWidget *window, int duration)
{
    QVariantAnimation *existing = findAnimation(window, kWindowFadeName);
    if (window->isVisible() && (!existing || existing->state() != QAbstractAnimation::Running))
        return;
    const qreal start = window->isVisible() ? window->windowOpacity() : 0.0;
    QVariantAnimation *animation = createAnimation(window, kWindowFadeName, start, 1.0, duration, easeOut());
    QObject::connect(animation, &QVariantAnimation::valueChanged, window,
                     [window](const QVariant &value) { window->setWindowOpacity(value.toReal()); });
    window->setWindowOpacity(start);
    window->show();
    driver->play(animation);
}

void fadeWindowOut(QWidget *window, int duration, std::function<void()> onFinished)
{
    QVariantAnimation *animation =
        createAnimation(window, kWindowFadeName, window->windowOpacity(), 0.0, duration, easeExit());
    QObject::connect(animation, &QVariantAnimation::valueChanged, window,
                     [window](const QVariant &value) { window->setWindowOpacity(value.toReal()); });
    QObject::connect(animation, &QVariantAnimation::finished, window, [done = std::move(onFinished)] { done(); });
    driver->play(animation);
}

void stopWindowFade(QWidget *window)
{
    delete findAnimation(window, kWindowFadeName);
    window->setWindowOpacity(1.0);
}

} // namespace stasis::ui
