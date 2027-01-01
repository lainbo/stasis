#include "ui/PanelShadow.h"

#include "platform/Windowing.h"
#include "ui/Appearance.h"
#include "ui/Panel.h"

#include <QEvent>
#include <QGraphicsOpacityEffect>
#include <QPainter>
#include <QPainterPath>
#include <QPixmapCache>
#include <QPointer>
#include <QWindow>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

namespace stasis::ui {

namespace {

// 写法和 CSS 的 box-shadow 一样，横向不偏移。
struct Shadow {
    qreal y;
    qreal blur;
    qreal opacity;
};

struct ShadowLook {
    std::array<Shadow, 2> shadows;
    // 紧贴着面板外面的一圈细线，把深色的面板和压暗的画面分开。
    qreal outlineOpacity;
};

// 大的一层往下移这么远。
constexpr int kOffset = 10;
constexpr ShadowLook kLightLook{{{{kOffset, 28, 0.20}, {2, 6, 0.12}}}, 0};
constexpr ShadowLook kDarkLook{{{{kOffset, 28, 0.45}, {2, 6, 0.30}}}, 0.6};
constexpr qreal kOutlineWidth = 0.5;

// 窗口里阴影不盖到的地方，见 keepPanelShadowsOff()。
constexpr char kClearProperty[] = "stasisShadowClear";
// 面板上记着它配了阴影。
constexpr char kShadowProperty[] = "stasisShadow";
// 窗口上记着它的 WindowShadow。
constexpr char kWindowShadowProperty[] = "stasisWindowShadow";

// 不算偏移，阴影最多伸到面板外面这么远。
constexpr int kBlurReach = 40;
constexpr QMargins kReach(kBlurReach, kBlurReach - kOffset, kBlurReach, kBlurReach + kOffset);

// 阴影是给浮岛样式的面板画的。
qreal panelRadius()
{
    return panelShape(PanelTheme::Island).radius;
}

// 面板比这更长时，中间的阴影处处一样，只要把中间拉长。
int longestSide()
{
    return (kBlurReach + qCeil(panelRadius())) * 2 + 1;
}

// 对每一行求平均，再把行和列对调，连做两次就是横竖各一遍。width 是一行有多少个。
std::vector<float> averaged(const std::vector<float> &values, int width, int radius)
{
    std::vector<float> result(values.size());
    const int height = int(values.size()) / width;
    const float share = 1 / float(radius * 2 + 1);
    for (int y = 0; y < height; ++y) {
        const float *row = values.data() + y * width;
        float sum = 0;
        for (int x = -radius; x < width; ++x) {
            if (x + radius < width)
                sum += row[x + radius];
            if (x > radius)
                sum -= row[x - radius - 1];
            if (x >= 0)
                result[x * height + y] = sum * share;
        }
    }
    return result;
}

// shape 模糊以后的样子，黑色。横竖各连做三次平均，和高斯模糊几乎一样。
QImage blurred(const QImage &shape, qreal sigma, qreal opacity)
{
    const int width = shape.width();
    const int height = shape.height();
    std::vector<float> values;
    for (int y = 0; y < height; ++y)
        values.insert(values.end(), shape.constScanLine(y), shape.constScanLine(y) + width);
    const int radius = qRound((sigma * 3 * std::sqrt(2 * M_PI) / 4 - 1) / 2);
    for (int pass = 0; pass < 6; ++pass)
        values = averaged(values, pass % 2 == 0 ? width : height, radius);
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < height; ++y)
        std::transform(values.begin() + y * width, values.begin() + (y + 1) * width,
                       reinterpret_cast<QRgb *>(image.scanLine(y)),
                       [opacity](float alpha) { return qRgba(0, 0, 0, qRound(alpha * opacity)); });
    return image;
}

// 大小是 size 的面板的阴影，面板的位置是空的。
QPixmap shadowPatch(const QSize &size, qreal scale)
{
    const QString key =
        QStringLiteral("stasisPanelShadow/%1/%2/%3/%4").arg(isDark()).arg(size.width()).arg(size.height()).arg(scale);
    QPixmap patch;
    if (QPixmapCache::find(key, &patch))
        return patch;
    const auto &[shadows, outlineOpacity] = isDark() ? kDarkLook : kLightLook;
    const qreal radius = panelRadius();
    const QRectF panel(QPointF(kReach.left(), kReach.top()), size);
    const QSize pixels = (QSizeF(size.grownBy(kReach)) * scale).toSize();
    QImage image(pixels, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    for (const auto &[y, blur, opacity] : shadows) {
        QImage shape(pixels, QImage::Format_Alpha8);
        shape.fill(Qt::transparent);
        QPainter shapePainter(&shape);
        shapePainter.setRenderHint(QPainter::Antialiasing);
        shapePainter.setPen(Qt::NoPen);
        shapePainter.setBrush(Qt::black);
        shapePainter.scale(scale, scale);
        shapePainter.drawRoundedRect(panel.translated(0, y), radius, radius);
        shapePainter.end();
        painter.drawImage(0, 0, blurred(shape, blur / 2 * scale, opacity));
    }
    painter.scale(scale, scale);
    painter.setBrush(QColor::fromRgbF(0, 0, 0, float(outlineOpacity)));
    painter.drawRoundedRect(panel.adjusted(-kOutlineWidth, -kOutlineWidth, kOutlineWidth, kOutlineWidth),
                            radius + kOutlineWidth, radius + kOutlineWidth);
    // 面板的边缘是半透明的，底下还要有阴影，所以空出来的地方比面板小一圈。
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.drawRoundedRect(panel.adjusted(1, 1, -1, -1), radius - 1, radius - 1);
    painter.end();
    patch = QPixmap::fromImage(image);
    QPixmapCache::insert(key, patch);
    return patch;
}

// 贴图横向或纵向的一段，画到哪里。
struct Part {
    qreal start;
    qreal length;
    qreal source;
    qreal sourceLength;
};

// 面板从 start 开始，长 length。贴图是给长 side 的面板画的，前后的阴影各伸出 before 和 after。
// 面板外面的部分和两头照原样画，中间拉长。切换时面板可能比 side 短，里面的一起压短。
std::array<Part, 5> split(qreal start, qreal length, int side, int before, int after)
{
    const int end = (side - 1) / 2;
    const qreal shownEnd = end * std::min(length / side, 1.0);
    return {{
        {start - before, qreal(before), 0, qreal(before)},
        {start, shownEnd, qreal(before), qreal(end)},
        {start + shownEnd, length - shownEnd * 2, qreal(before + end), qreal(side - end * 2)},
        {start + length - shownEnd, shownEnd, qreal(before + side - end), qreal(end)},
        {start + length, qreal(after), qreal(before + side), qreal(after)},
    }};
}

// 在 panel 四周画大小是 size 的面板的阴影。
void paintShadow(QPainter &painter, const QRectF &panel, const QSize &size)
{
    const qreal scale = painter.deviceTransform().m11();
    const QSize side = size.boundedTo({longestSide(), longestSide()});
    const QPixmap patch = shadowPatch(side, scale);
    for (const Part &row : split(panel.y(), panel.height(), side.height(), kReach.top(), kReach.bottom())) {
        for (const Part &column : split(panel.x(), panel.width(), side.width(), kReach.left(), kReach.right()))
            painter.drawPixmap(QRectF(column.start, row.start, column.length, row.length), patch,
                               QRectF(column.source * scale, row.source * scale, column.sourceLength * scale,
                                      row.sourceLength * scale));
    }
}

// panel 淡入淡出到了多少，阴影和它一样。
qreal shownOpacity(const QWidget *panel)
{
    const auto *effect = static_cast<QGraphicsOpacityEffect *>(panel->graphicsEffect());
    return effect ? effect->opacity() : 1;
}

// 跟着一块面板的阴影。
class PanelShadow : public PanelShadowLayer {
public:
    explicit PanelShadow(QWidget *panel)
        : PanelShadowLayer(panel->parentWidget(),
                           [panel](QPainter &painter) {
                               painter.setOpacity(shownOpacity(panel));
                               paintPanelShadow(painter, panel->parentWidget(), panel->geometry(), panel->size());
                           })
        , m_panel(panel)
    {
        panel->installEventFilter(this);
        onLookChanged(this, [this] { update(); });
        follow();
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::ShowToParent:
        case QEvent::HideToParent:
            follow();
            break;
        default:
            break;
        }
        return false;
    }

private:
    void follow()
    {
        cover(m_panel->geometry());
        setVisible(m_panel->isVisibleTo(parentWidget()));
    }

    QWidget *m_panel;
};

// 跟着一个窗口里的面板、自己是另一个窗口的阴影。
class WindowShadow : public QWidget {
public:
    WindowShadow(QWidget *owner, bool always)
        // 和提示一样的窗口：在最上层，不抢前台，鼠标穿过它落到下面。
        : QWidget(nullptr,
                  Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint | Qt::WindowTransparentForInput
                      | Qt::WindowDoesNotAcceptFocus)
        , m_owner(owner)
        , m_always(always)
    {
        setObjectName(QStringLiteral("panelShadow"));
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        owner->setProperty(kWindowShadowProperty, QVariant::fromValue<QObject *>(this));
        owner->installEventFilter(this);
        connect(owner, &QObject::destroyed, this, [this] { delete this; });
        onLookChanged(this, [this] { follow(); });
    }

    // window 的 WindowShadow，没有时为空。
    static WindowShadow *of(const QWidget *window)
    {
        return static_cast<WindowShadow *>(window->property(kWindowShadowProperty).value<QObject *>());
    }

    void add(QWidget *panel)
    {
        m_panels.append(panel);
        if (panel != m_owner)
            panel->installEventFilter(this);
        follow();
    }

    // 面板滑动、切换时的阴影由 layer 画，也画到这个窗口里。
    void add(PanelShadowLayer *layer)
    {
        m_layers.append(layer);
        layer->installEventFilter(this);
        connect(layer, &QObject::destroyed, this, [this] { follow(); });
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Move:
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::Hide:
        case QEvent::ShowToParent:
        case QEvent::HideToParent:
            follow();
            break;
        default:
            break;
        }
        return false;
    }

    void paintEvent(QPaintEvent *) override
    {
        const qreal radius = panelRadius();
        const QList<QWidget *> panels = shownPanels();
        QPainter painter(this);
        painter.translate(-geometry().topLeft());
        // 这个窗口可能排在面板所在的窗口上面，面板那一块整个空出来。切换时新的面板先藏着，它那一块还不用空。
        QPainterPath uncovered;
        uncovered.addRect(geometry());
        for (const QWidget *panel : panels) {
            if (shownOpacity(panel) == 0)
                continue;
            QPainterPath inside;
            inside.addRoundedRect(onScreen(panel), radius, radius);
            uncovered -= inside;
        }
        painter.setClipPath(uncovered);
        for (const QWidget *panel : panels) {
            painter.setOpacity(shownOpacity(panel));
            paintShadow(painter, onScreen(panel), panel->size());
        }
        for (const PanelShadowLayer *layer : shownLayers()) {
            painter.save();
            painter.setOpacity(1);
            painter.translate(layer->parentWidget()->mapToGlobal(QPoint()));
            layer->paint(painter);
            painter.restore();
        }
    }

private:
    static QRect onScreen(const QWidget *widget) { return {widget->mapToGlobal(QPoint()), widget->size()}; }

    bool isOn() const { return m_owner->isVisible() && (m_always || panelTheme() == PanelTheme::Island); }

    // 现在看得到的面板。
    QList<QWidget *> shownPanels() const
    {
        QList<QWidget *> panels;
        for (QWidget *panel : m_panels) {
            if (isOn() && panel && (panel == m_owner || panel->isVisibleTo(m_owner)))
                panels.append(panel);
        }
        return panels;
    }

    QList<PanelShadowLayer *> shownLayers() const
    {
        QList<PanelShadowLayer *> layers;
        for (PanelShadowLayer *layer : m_layers) {
            if (isOn() && layer && layer->isVisibleTo(m_owner))
                layers.append(layer);
        }
        return layers;
    }

    void follow()
    {
        QRect bounds;
        for (const QWidget *panel : shownPanels())
            bounds |= onScreen(panel) + kReach;
        for (const PanelShadowLayer *layer : shownLayers())
            bounds |= onScreen(layer);
        if (bounds.isEmpty()) {
            hide();
            return;
        }
        setGeometry(bounds);
        update();
        if (isVisible())
            return;
        connect(m_owner->windowHandle(), &QWindow::opacityChanged, this, &QWidget::setWindowOpacity,
                Qt::UniqueConnection);
        setWindowOpacity(m_owner->windowOpacity());
        platform::prepareShadowWindow(this, m_owner);
        show();
    }

    QWidget *m_owner;
    bool m_always;
    // 工具栏换内容时会换成新的一块，旧的随后销毁。
    QList<QPointer<QWidget>> m_panels;
    QList<QPointer<PanelShadowLayer>> m_layers;
};

// 现在直接放在 window 里的面板。
QList<QWidget *> panelsIn(const QWidget *window)
{
    QList<QWidget *> panels = window->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    panels.removeIf([](const QWidget *child) { return !isPanel(child); });
    return panels;
}

} // namespace

PanelShadowLayer::PanelShadowLayer(QWidget *parent, std::function<void(QPainter &)> paint)
    : QWidget(parent)
    , m_paint(std::move(paint))
{
    if (WindowShadow *shadow = WindowShadow::of(parent->window())) {
        m_windowShadow = shadow;
        shadow->add(this);
    }
    setAttribute(Qt::WA_TransparentForMouseEvents);
    const auto siblings = parent->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    // 排在前面的在下面。
    stackUnder(*std::ranges::find_if(siblings, isPanel));
}

void PanelShadowLayer::cover(const QRect &panels)
{
    setGeometry(panels + kReach);
}

void PanelShadowLayer::paint(QPainter &painter) const
{
    m_paint(painter);
}

void PanelShadowLayer::refresh()
{
    (m_windowShadow ? m_windowShadow.get() : this)->update();
}

void PanelShadowLayer::paintEvent(QPaintEvent *)
{
    // 窗口的阴影在另一个窗口里时，由那个窗口画。
    if (m_windowShadow)
        return;
    QPainter painter(this);
    painter.translate(-pos());
    paint(painter);
}

void addPanelShadow(QWidget *panel)
{
    panel->setProperty(kShadowProperty, true);
    new PanelShadow(panel);
}

void addPanelShadows(QWidget *window)
{
    for (QWidget *panel : panelsIn(window))
        addPanelShadow(panel);
}

void addWindowShadows(QWidget *window)
{
    for (QWidget *panel : panelsIn(window))
        addWindowShadow(panel);
}

void addWindowShadow(QWidget *panel, bool always)
{
    panel->setProperty(kShadowProperty, true);
    WindowShadow *shadow = WindowShadow::of(panel->window());
    if (!shadow)
        shadow = new WindowShadow(panel->window(), always);
    shadow->add(panel);
}

void addPopupShadow(QWidget *window, QWidget *panel, bool always)
{
    const auto update = [window, always] {
        window->setWindowFlag(Qt::NoDropShadowWindowHint, always || panelTheme() == PanelTheme::Island);
    };
    update();
    onLookChanged(window, update);
    addWindowShadow(panel, always);
}

QMargins panelShadowReach()
{
    return kReach;
}

bool hasPanelShadow(const QWidget *panel)
{
    return panel->property(kShadowProperty).toBool() && panelTheme() == PanelTheme::Island;
}

void updatePanelShadow(const QWidget *panel)
{
    if (!hasPanelShadow(panel))
        return;
    if (WindowShadow *shadow = WindowShadow::of(panel->window()))
        shadow->update();
    else
        panel->parentWidget()->update(panel->geometry() + kReach);
}

void keepPanelShadowsOff(QWidget *window, const QRect &area)
{
    if (window->property(kClearProperty).toRect() == area)
        return;
    window->setProperty(kClearProperty, area);
    for (QWidget *child : window->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
        if (dynamic_cast<PanelShadowLayer *>(child))
            child->update();
    }
}

void paintPanelShadow(QPainter &painter, const QWidget *window, const QRectF &panel, const QSize &size)
{
    if (panelTheme() != PanelTheme::Island)
        return;
    const QRect clear = window->property(kClearProperty).toRect();
    painter.save();
    if (clear.isValid() && !panel.intersects(clear))
        painter.setClipRegion(QRegion(window->rect()) - clear, Qt::IntersectClip);
    paintShadow(painter, panel, size);
    painter.restore();
}

} // namespace stasis::ui
