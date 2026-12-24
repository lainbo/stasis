#include "support/Frames.h"

#include <QColorTransform>
#include <QHash>

#include <BitMatrix.h>

platform::ScreenFrame makeFrame(const QPoint &origin, const std::function<QRgb(int x, int y)> &pixel)
{
    QImage image(kScreenSize * kScale, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixel(x, y, pixel(x, y));
    }
    image.setDevicePixelRatio(kScale);
    image.setColorSpace(QColorSpace::DisplayP3);
    return {QRect(origin, kScreenSize), image};
}

platform::ScreenFrame plainFrame(const QPoint &origin)
{
    return makeFrame(origin, [](int, int) { return qRgb(255, 255, 255); });
}

platform::ScreenFrame grayFrame()
{
    return makeFrame({}, [](int, int) { return qRgb(128, 128, 128); });
}

platform::ScreenFrame gradientFrame()
{
    return makeFrame({}, [](int x, int y) { return qRgb(x % 256, y % 256, (x / 256) * 16 + y / 256); });
}

platform::ScreenFrame textFrame(const QList<std::pair<QPoint, QString>> &lines, int pixelSize)
{
    platform::ScreenFrame frame = plainFrame();
    QPainter painter(&frame.image);
    QFont font(kInterfaceFont);
    font.setPixelSize(pixelSize);
    painter.setFont(font);
    for (const auto &[pos, text] : lines)
        painter.drawText(pos, text);
    return frame;
}

QRect textArea(const QPoint &pos, const QString &prefix, const QString &text)
{
    QFont font(kInterfaceFont);
    font.setPixelSize(14);
    const QFontMetrics metrics(font);
    const int left = metrics.horizontalAdvance(prefix);
    return metrics.tightBoundingRect(text).translated(pos + QPoint(left, 0));
}

QRect drawQr(QImage *image, const QPoint &center, const QString &text, ZXing::CharacterSet encoding)
{
    const ZXing::BitMatrix code =
        ZXing::QRCode::Writer().setMargin(0).setEncoding(encoding).encode(text.toStdWString(), 0, 0);
    // 边长接近 120 像素，每一格至少 2 像素。
    const int cell = std::max(2, 120 / code.width());
    const int side = code.width() * cell;
    const QRect area(center - QPoint(side / 2, side / 2), QSize(side, side));
    image->setDevicePixelRatio(1);
    QPainter painter(image);
    painter.fillRect(area.adjusted(-4 * cell, -4 * cell, 4 * cell, 4 * cell), Qt::white);
    for (int y = 0; y < code.height(); ++y) {
        for (int x = 0; x < code.width(); ++x) {
            if (code.get(x, y))
                painter.fillRect(QRect(area.topLeft() + QPoint(x, y) * cell, QSize(cell, cell)), Qt::black);
        }
    }
    return area;
}

platform::ScreenFrame qrFrame(const QList<std::pair<QPoint, QString>> &codes)
{
    platform::ScreenFrame frame = plainFrame();
    for (const auto &[center, text] : codes)
        drawQr(&frame.image, center * kScale, text);
    frame.image.setDevicePixelRatio(kScale);
    return frame;
}

QImage partOf(const QImage &image, const QRect &area)
{
    return image.copy(QRect((area.topLeft() - kSelection.topLeft()) * kScale, area.size() * kScale));
}

bool isCovered(const QImage &image)
{
    int covered = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.blue() - color.red() >= 80)
                ++covered;
            else if (color != Qt::white)
                return false;
        }
    }
    return covered > 0;
}

QList<QPoint> changedPixels(const QImage &before, const QImage &after)
{
    QList<QPoint> pixels;
    for (int y = 0; y < after.height(); ++y) {
        for (int x = 0; x < after.width(); ++x) {
            if (before.pixel(x, y) != after.pixel(x, y))
                pixels.append({x, y});
        }
    }
    return pixels;
}

QRect changedArea(const QImage &before, const QImage &after)
{
    QRect area;
    for (const QPoint &pixel : changedPixels(before, after))
        area |= QRect(pixel / kScale, QSize(1, 1));
    return area.translated(kSelection.topLeft());
}

QString difference(const QImage &actual, const QImage &expected)
{
    if (actual.size() != expected.size())
        return QString("大小是 %1×%2，应该是 %3×%4")
            .arg(actual.width())
            .arg(actual.height())
            .arg(expected.width())
            .arg(expected.height());
    const QList<QPoint> pixels = changedPixels(expected, actual);
    if (pixels.isEmpty())
        return {};
    const auto [first, last] = std::ranges::minmax_element(pixels, {}, &QPoint::y);
    return QString("%1 个像素不同，在第 %2 到 %3 行").arg(pixels.size()).arg(first->y()).arg(last->y());
}

QColor mainColor(const QImage &image, const QList<QPoint> &pixels)
{
    QHash<QRgb, int> counts;
    for (const QPoint &pixel : pixels)
        ++counts[image.pixel(pixel)];
    const auto most = std::ranges::max_element(counts);
    const auto toSRgb = image.colorSpace().transformationToColorSpace(QColorSpace::SRgb);
    return toSRgb.map(QColor::fromRgb(most.key()));
}

bool sameColor(const QColor &a, const QColor &b)
{
    return std::abs(a.red() - b.red()) <= 2 && std::abs(a.green() - b.green()) <= 2
        && std::abs(a.blue() - b.blue()) <= 2;
}

bool looksSame(const QImage &a, const QImage &b, int tolerance)
{
    return a.size() == b.size() && std::ranges::all_of(changedPixels(a, b), [&](const QPoint &pixel) {
               const QColor first = a.pixelColor(pixel);
               const QColor second = b.pixelColor(pixel);
               return std::abs(first.red() - second.red()) <= tolerance
                   && std::abs(first.green() - second.green()) <= tolerance
                   && std::abs(first.blue() - second.blue()) <= tolerance;
           });
}
