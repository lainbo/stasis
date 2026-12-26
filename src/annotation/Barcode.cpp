#include "annotation/Barcode.h"

#include "annotation/Background.h"

#include <QList>
#include <QPainter>
#include <QRandomGenerator>
#include <QVector3D>

#include <algorithm>
#include <array>

namespace stasis::annotation {

namespace {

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
    for (int y = 0; y < image.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        const float down = (y + 0.5f) * rows / image.height();
        const auto top = corners.cbegin() + int(down) * (columns + 1);
        const auto bottom = top + columns + 1;
        for (int x = 0; x < image.width(); ++x) {
            const float right = (x + 0.5f) * columns / image.width();
            const int column = int(right);
            const auto along = [&](auto row) { return mix(row[column], row[column + 1], right - column); };
            line[x] = toRgb(mix(along(top), along(bottom), down - int(down)));
        }
    }
}

} // namespace

QImage barcode(const QSizeF &size, qreal scale, quint32 seed,
               const std::function<std::optional<QRgb>(const QPointF &)> &colorAt)
{
    const QPointF center(size.width() / 2, size.height() / 2);
    const auto background = Background::around(size, scale, [&](const QPointF &pos) { return colorAt(pos + center); });
    QImage image((size * scale).toSize().expandedTo({1, 1}), QImage::Format_RGB32);
    // 整个画面都盖住时，四周没有颜色可以参考。
    if (background)
        fill(image, size, *background);
    else
        image.fill(Qt::white);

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
