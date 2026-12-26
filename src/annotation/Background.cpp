#include "annotation/Background.h"

#include <QLineF>

#include <algorithm>

namespace stasis::annotation {

namespace {

// 方框边上的一点，和从那里朝外的方向。
struct Spot {
    QPointF pos;
    QPointF outward;
};

// 沿方框的四条边，每隔 step 左右取一点。
QList<Spot> spotsAlong(const QSizeF &size, qreal step)
{
    QList<Spot> spots;
    const QPointF corner(size.width() / 2, size.height() / 2);
    for (const QPointF &outward : {QPointF(0, -1), QPointF(0, 1), QPointF(-1, 0), QPointF(1, 0)}) {
        const QPointF middle(outward.x() * corner.x(), outward.y() * corner.y());
        const QPointF half(outward.y() * corner.x(), outward.x() * corner.y());
        const int count = std::max(1, qRound(2 * half.manhattanLength() / step));
        for (int i = 0; i < count; ++i)
            spots.append({middle + half * ((2 * i + 1.0) / count - 1), outward});
    }
    return spots;
}

// 每一项是数值和它的权重。
float weightedMedian(QList<std::pair<float, float>> values)
{
    std::ranges::sort(values);
    float rest = 0;
    for (const auto &[value, weight] : std::as_const(values))
        rest += weight / 2;
    const auto middle = std::ranges::find_if(values, [&rest](const auto &item) { return (rest -= item.second) <= 0; });
    return middle->first;
}

} // namespace

QVector3D toVector(QRgb color)
{
    return QVector3D(qRed(color), qGreen(color), qBlue(color));
}

QRgb toRgb(const QVector3D &color)
{
    const auto channel = [](float value) { return std::clamp(qRound(value), 0, 255); };
    return qRgb(channel(color.x()), channel(color.y()), channel(color.z()));
}

// 最接近大多数取样的渐变。差得越多的取样权重越小，方框边上的文字和线条不影响结果。
Background::Gradient Background::fitGradient(const QList<Sample> &samples)
{
    constexpr int rounds = 30;
    Gradient gradient;
    for (int round = 0; round < rounds; ++round) {
        for (int term = 0; term < int(gradient.terms.size()); ++term) {
            QVector3D sum;
            float total = 0;
            float weights = 0;
            for (const Sample &sample : samples) {
                const QVector3D error = sample.color - gradient.at(sample.pos);
                const float weight = sample.weight / (1 + error.length());
                const float factor = Gradient::factors(sample.pos)[term];
                sum += error * weight * factor;
                total += weight * factor * factor;
                weights += weight;
            }
            // 只有一条边能取色时，这么窄的一圈看不出往方框里面怎样变，当作不变。
            const float still = term == 0 ? 0 : weights * float(kRing * kRing);
            gradient.terms[term] += (sum - gradient.terms[term] * still) / (total + still);
        }
    }
    return gradient;
}

Background::Background(const QSizeF &size, QList<Sample> samples)
    : m_gradient(fitGradient(samples))
{
    for (Sample &sample : samples) {
        sample.color -= m_gradient.at(sample.pos);
        // 附近只要有一部分接近渐变的颜色，就不取旁边文字的颜色。
        sample.weight /= 16 + sample.color.length();
    }
    // 每一点取周围 reach 以内的颜色，要比一两个字宽，才不会全落在笔画上。
    const qreal wanted = std::clamp(std::min(size.width(), size.height()), 12.0, 40.0);
    const qreal step = std::max(wanted / 3, (size.width() + size.height()) / 60);
    const qreal reach = step * 3;
    for (const Spot &spot : spotsAlong(size, step)) {
        const QPointF pos = spot.pos + spot.outward;
        std::array<QList<std::pair<float, float>>, 3> values;
        for (const Sample &sample : std::as_const(samples)) {
            const float nearness = 1 - float(QLineF(pos, sample.pos).length() / reach);
            if (nearness <= 0)
                continue;
            for (int i = 0; i < int(values.size()); ++i)
                values[i].append({sample.color[i], sample.weight * nearness * nearness});
        }
        if (!values[0].isEmpty())
            m_offsets.append({pos, {weightedMedian(values[0]), weightedMedian(values[1]), weightedMedian(values[2])}});
    }
}

QVector3D Background::at(const QPointF &pos) const
{
    // 靠近哪里就接近哪里外面的颜色，中间平滑过渡。按距离的四次方反比混合，远处的颜色才不会渗过来。
    QVector3D sum;
    float total = 0;
    for (const auto &[place, offset] : m_offsets) {
        const QPointF distance = place - pos;
        const float square = float(QPointF::dotProduct(distance, distance));
        const float weight = 1 / (square * square);
        sum += offset * weight;
        total += weight;
    }
    return m_gradient.at(pos) + sum / total;
}

std::optional<Background> Background::around(const QSizeF &size, qreal scale,
                                             const std::function<std::optional<QRgb>(const QPointF &)> &colorAt)
{
    QList<Sample> samples;
    for (const Spot &spot : spotsAlong(size, std::max(1.0, (size.width() + size.height()) / 200))) {
        for (int i = 1; i <= qRound(kRing * scale); ++i) {
            const QPointF pos = spot.pos + spot.outward * (i / scale);
            // 矩形和输入框的边只隔一两个像素时，紧挨着矩形的颜色才是背景，权重要大。
            if (const auto color = colorAt(pos))
                samples.append({pos, toVector(*color), 1.0f / i});
        }
    }
    if (samples.isEmpty())
        return std::nullopt;
    return Background(size, std::move(samples));
}

} // namespace stasis::annotation
