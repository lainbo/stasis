#include "annotation/Barcode.h"

#include <QLineF>
#include <QList>
#include <QPainter>
#include <QRandomGenerator>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <utility>

namespace stasis::annotation {

namespace {

// 在方框外面这么宽的一圈里取色，单位是逻辑像素。再宽容易取到输入框、按钮外面的颜色。
constexpr qreal kRing = 3;

// 下面的坐标都从方框的正中算起。颜色的三个分量是红、绿、蓝，从 0 到 255，推算的中间结果可以超出。
struct Sample {
    QPointF pos;
    QVector3D color;
    float weight;
};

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

// 均匀变化的颜色，纯色和线性渐变都是。
struct Gradient {
    // 依次是正中的颜色，往右、往下每个逻辑像素的变化。
    std::array<QVector3D, 3> terms;

    static std::array<float, 3> factors(const QPointF &pos) { return {1, float(pos.x()), float(pos.y())}; }

    QVector3D at(const QPointF &pos) const
    {
        const auto [one, x, y] = factors(pos);
        return terms[0] * one + terms[1] * x + terms[2] * y;
    }
};

// 最接近大多数取样的渐变。差得越多的取样权重越小，方框边上的文字和线条不影响结果。
Gradient fitGradient(const QList<Sample> &samples)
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

// 从方框外面的颜色推算被盖住的背景。
class Background {
public:
    // samples 不能为空。
    Background(const QSizeF &size, QList<Sample> samples)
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
                m_offsets.append(
                    {pos, {weightedMedian(values[0]), weightedMedian(values[1]), weightedMedian(values[2])}});
        }
    }

    QVector3D at(const QPointF &pos) const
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

private:
    Gradient m_gradient;
    // 方框外面的一圈点，和那里的背景比 m_gradient 多多少。
    QList<std::pair<QPointF, QVector3D>> m_offsets;
};

// 用 background 填满 image，image 对应 size 大小的方框。
void fill(QImage &image, const QSizeF &size, const Background &background)
{
    // 背景变化平缓，只在格子的角上推算，中间按比例混合。
    constexpr qreal cell = 4;
    constexpr int maxCells = 64;
    const int columns = std::clamp(int(size.width() / cell), 1, maxCells);
    const int rows = std::clamp(int(size.height() / cell), 1, maxCells);
    QList<QVector3D> corners;
    for (int y = 0; y <= rows; ++y) {
        for (int x = 0; x <= columns; ++x)
            corners.append(
                background.at({size.width() * (qreal(x) / columns - 0.5), size.height() * (qreal(y) / rows - 0.5)}));
    }
    const auto mix = [](const QVector3D &a, const QVector3D &b, float ratio) { return a + (b - a) * ratio; };
    const auto channel = [](float value) { return std::clamp(qRound(value), 0, 255); };
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        const float down = (y + 0.5f) * rows / image.height();
        const auto top = corners.cbegin() + int(down) * (columns + 1);
        const auto bottom = top + columns + 1;
        for (int x = 0; x < image.width(); ++x) {
            const float right = (x + 0.5f) * columns / image.width();
            const int column = int(right);
            const auto along = [&](auto row) { return mix(row[column], row[column + 1], right - column); };
            const QVector3D color = mix(along(top), along(bottom), down - int(down));
            line[x] = qRgb(channel(color.x()), channel(color.y()), channel(color.z()));
        }
    }
}

} // namespace

QImage barcode(const QSizeF &size, qreal scale, quint32 seed,
               const std::function<std::optional<QRgb>(const QPointF &)> &colorAt)
{
    const QPointF center(size.width() / 2, size.height() / 2);
    QList<Sample> samples;
    for (const Spot &spot : spotsAlong(size, std::max(1.0, (size.width() + size.height()) / 200))) {
        for (int i = 1; i <= qRound(kRing * scale); ++i) {
            const QPointF pos = spot.pos + spot.outward * (i / scale);
            // 矩形和输入框的边只隔一两个像素时，紧挨着矩形的颜色才是背景，权重要大。
            if (const auto color = colorAt(pos + center))
                samples.append({pos, QVector3D(qRed(*color), qGreen(*color), qBlue(*color)), 1.0f / i});
        }
    }

    QImage image((size * scale).toSize().expandedTo({1, 1}), QImage::Format_RGB32);
    // 整个画面都盖住时，四周没有颜色可以参考。
    if (samples.isEmpty())
        image.fill(Qt::white);
    else
        fill(image, size, Background(size, std::move(samples)));

    // 最细的条纹有多宽。矩形越高，条纹越宽，但是不会宽得不像条形码。
    const int thinnest = std::max(1, qRound(std::clamp(size.height() / 11, 1.0, 3.0) * scale));
    // 条纹的宽度是最细的几倍，随机选一个，细的多一些。
    constexpr std::array widths{1, 1, 1, 1, 1, 2, 2, 2, 3, 4};
    const auto brightness = [&image](int x) { return qGray(image.pixel(x, image.height() / 2)); };
    // 深色条纹在暗的背景上看不清，换成浅色。两种都看得清时不换，同一个条形码里才不会黑白相间。
    // 这两种颜色都是中性的，在各种色彩空间里看起来一样，不用换算。
    bool dark = brightness(0) >= 117;
    QRandomGenerator random(seed);
    // 几条是一组，组和组之间空得宽一些。这是这一组还剩几条。
    int left = random.bounded(5, 13);
    QPainter painter(&image);
    for (int x = 0; x < image.width();) {
        int width = widths[random.bounded(int(widths.size()))] * thinnest;
        int gap = thinnest;
        if (--left <= 0 && x + width + 5 * thinnest <= image.width()) {
            left = random.bounded(5, 13);
            gap = 4 * thinnest;
        }
        // 放不下另一条时画到右边为止，看得出盖住了哪里。
        if (x + width + gap + thinnest > image.width())
            width = image.width() - x;
        const int behind = brightness(x + width / 2);
        dark = dark ? behind >= 80 : behind > 160;
        painter.fillRect(x, 0, width, image.height(), dark ? qRgb(34, 34, 34) : qRgb(239, 239, 239));
        x += width + gap;
    }
    return image;
}

} // namespace stasis::annotation
