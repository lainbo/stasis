#include "recording/FrameEffects.h"

#include "ui/Colors.h"

#include <QEasingCurve>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace stasis::recording {

namespace {

// 时间的单位是毫秒，长度的单位是逻辑像素。

constexpr int kRippleTime = 500;
constexpr qreal kRippleRadius = 34;

// 陷下去和弹回来的时间。
constexpr int kPressTime = 90;
constexpr int kReboundTime = 330;
constexpr qreal kDentRadius = 64;
// 陷得最深时，中心的内容缩小到 1 / (1 + kDentDepth)。
constexpr qreal kDentDepth = 0.4;
// 陷下去的地方，四周的坡和底部最多变暗多少。
constexpr qreal kSlopeShade = 0.28;
constexpr qreal kBottomShade = 0.1;

constexpr int kKeyTime = 1800;
constexpr int kKeyFadeTime = 200;
constexpr qreal kKeyHeight = 36;
constexpr qreal kKeyMargin = 16;
constexpr qreal kKeyGap = 6;

int clickTime(ClickEffect effect)
{
    return effect == ClickEffect::Ripple ? kRippleTime : kPressTime + kReboundTime;
}

// 两圈波纹先后散开，越来越淡。
void paintRipple(QImage &frame, const QPointF &center, qreal scale, int time)
{
    QPainter painter(&frame);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    for (const int delay : {0, 130}) {
        const qreal progress = std::clamp(qreal(time - delay) / (kRippleTime - delay), 0.0, 1.0);
        const qreal radius = kRippleRadius * QEasingCurve(QEasingCurve::OutCubic).valueForProgress(progress) * scale;
        const qreal opacity = 1 - progress;
        // 外面一圈白色，在红色的画面上也看得清。
        painter.setPen(QPen(ui::withOpacity(Qt::white, opacity * 0.7), 5 * scale));
        painter.drawEllipse(center, radius, radius);
        painter.setPen(QPen(ui::withOpacity(ui::kPrimaryColor, opacity), 2.5 * scale));
        painter.drawEllipse(center, radius, radius);
    }
}

// 现在陷得多深：0 是平的，1 是最深，弹回来时有一小段是负数，向外鼓一点。
qreal dentDepth(int time)
{
    using std::numbers::pi;
    if (time < kPressTime)
        return std::sin(pi / 2 * time / kPressTime);
    const qreal progress = qreal(time - kPressTime) / kReboundTime;
    return (1 - progress) * (1 - progress) * std::cos(1.5 * pi * progress);
}

// 双线性插值，pos 在画面外时取最近的边。
QRgb pixelAt(const QImage &image, qreal x, qreal y)
{
    x = std::clamp(x, 0.0, image.width() - 1.0);
    y = std::clamp(y, 0.0, image.height() - 1.0);
    const int left = int(x);
    const int top = int(y);
    const int right = std::min(left + 1, image.width() - 1);
    const int bottom = std::min(top + 1, image.height() - 1);
    const int alongX = int((x - left) * 256);
    const int alongY = int((y - top) * 256);
    const auto *upper = reinterpret_cast<const QRgb *>(image.constScanLine(top));
    const auto *lower = reinterpret_cast<const QRgb *>(image.constScanLine(bottom));
    const auto mix = [&](int (*channel)(QRgb)) {
        const int up = channel(upper[left]) * (256 - alongX) + channel(upper[right]) * alongX;
        const int down = channel(lower[left]) * (256 - alongX) + channel(lower[right]) * alongX;
        return (up * (256 - alongY) + down * alongY) >> 16;
    };
    return qRgb(mix(qRed), mix(qGreen), mix(qBlue));
}

// 屏幕像一张膜，从点击的地方向里陷下去：离得越远看起来越小，所以中间的内容缩小；光从上面照下来，
// 朝下的坡变暗，朝上的坡变亮。
void paintDent(QImage &frame, const QPointF &center, qreal scale, int time)
{
    const qreal depth = dentDepth(time);
    const qreal radius = kDentRadius * scale;
    const QRect area =
        QRectF(center - QPointF(radius, radius), QSizeF(radius, radius) * 2).toAlignedRect() & frame.rect();
    // 变形后每个像素的内容来自离中心更远的地方，都在这个范围里。
    const QImage source = frame.copy(area);
    for (int y = area.top(); y <= area.bottom(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(frame.scanLine(y));
        for (int x = area.left(); x <= area.right(); ++x) {
            const QPointF offset = QPointF(x, y) - center;
            const qreal distance = std::hypot(offset.x(), offset.y());
            if (distance >= radius)
                continue;
            const qreal ratio = distance / radius;
            const qreal inside = 1 - ratio * ratio;
            const qreal shrink = 1 + kDentDepth * depth * inside * inside;
            const QPointF from = center + offset * shrink - area.topLeft();
            // 坡在 ratio 等于 0.58 时最陡，2.6 让它在那里等于 1。
            const qreal slope = 2.6 * ratio * inside;
            const qreal upward = offset.y() / std::max(distance, 1.0);
            const qreal light = 1 + depth * (kSlopeShade * slope * upward - kBottomShade * inside * inside);
            const QRgb color = pixelAt(source, from.x(), from.y());
            const auto lit = [light](int value) { return std::clamp(int(value * light + 0.5), 0, 255); };
            line[x] = qRgb(lit(qRed(color)), lit(qGreen(color)), lit(qBlue(color)));
        }
    }
}

// 一个键帽，scale 见 FrameEffects::m_keyScale。
QImage keyCap(const QString &text, qreal scale)
{
    QFont font;
    font.setPixelSize(qRound(kKeyHeight * 0.5 * scale));
    font.setWeight(QFont::Medium);
    const qreal height = kKeyHeight * scale;
    const qreal width = std::max(QFontMetricsF(font).horizontalAdvance(text) + height * 0.6, height);
    QImage image(qCeil(width), qCeil(height), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    // 白色的边让它在深色的画面上也看得清。
    painter.setPen(QPen(ui::withOpacity(Qt::white, 0.35), scale));
    painter.setBrush(ui::withOpacity(Qt::black, 0.78));
    const QRectF cap = QRectF(image.rect()).adjusted(scale, scale, -scale, -scale);
    painter.drawRoundedRect(cap, height * 0.22, height * 0.22);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(cap, Qt::AlignCenter, text);
    return image;
}

template <typename Item> void startNew(QList<Item> &items, qint64 time, int duration)
{
    for (Item &item : items) {
        if (item.start < 0)
            item.start = time;
    }
    items.removeIf([&](const Item &item) { return time - item.start >= duration; });
}

} // namespace

FrameEffects::FrameEffects(ClickEffect clickEffect, const QRectF &area, const QSize &size)
    : m_clickEffect(clickEffect)
    , m_origin(area.topLeft())
    , m_scale(size.width() / area.width())
    , m_keyScale(m_scale * std::clamp(std::min(area.width(), area.height()) / 720, 0.7, 1.6))
{
}

void FrameEffects::addClick(const QPointF &pos)
{
    const QMutexLocker lock(&m_mutex);
    m_clicks.append({(pos - m_origin) * m_scale});
}

void FrameEffects::addKey(const QString &text)
{
    QImage cap = keyCap(text, m_keyScale);
    const QMutexLocker lock(&m_mutex);
    m_keys.append({std::move(cap)});
}

void FrameEffects::paint(QImage &frame, qint64 time)
{
    const QMutexLocker lock(&m_mutex);
    startNew(m_clicks, time, clickTime(m_clickEffect));
    startNew(m_keys, time, kKeyTime);
    for (const Click &click : std::as_const(m_clicks)) {
        const auto paintClick = m_clickEffect == ClickEffect::Ripple ? paintRipple : paintDent;
        paintClick(frame, click.pos, m_scale, int(time - click.start));
    }
    paintKeys(frame, time);
}

void FrameEffects::paintKeys(QImage &frame, qint64 time) const
{
    const qreal margin = kKeyMargin * m_keyScale;
    const qreal gap = kKeyGap * m_keyScale;
    // 从最后按的往前数，留下放得下的。
    qreal width = 0;
    auto first = m_keys.cend();
    while (first != m_keys.cbegin() && width + std::prev(first)->cap.width() <= frame.width() - 2 * margin) {
        --first;
        width += first->cap.width() + gap;
    }
    QPainter painter(&frame);
    qreal x = margin;
    for (auto key = first; key != m_keys.cend(); ++key) {
        painter.setOpacity(std::min(1.0, qreal(key->start + kKeyTime - time) / kKeyFadeTime));
        painter.drawImage(QPoint(qRound(x), qRound(frame.height() - margin - key->cap.height())), key->cap);
        x += key->cap.width() + gap;
    }
}

} // namespace stasis::recording
