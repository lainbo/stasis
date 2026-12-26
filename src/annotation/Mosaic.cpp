#include "annotation/Mosaic.h"

#include "annotation/Barcode.h"

#include <QColorTransform>
#include <QPainter>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>

namespace stasis::annotation {

namespace {

// 在 area 里随机取一些像素求平均。截图是 32 位不透明像素。
QRgb sampledColor(const QImage &source, const QRect &area, QRandomGenerator &random)
{
    // 取得越少越难推断原文，但相邻方块的深浅也越乱。
    constexpr int count = 48;
    int red = 0;
    int green = 0;
    int blue = 0;
    for (int i = 0; i < count; ++i) {
        const int x = random.bounded(area.left(), area.right() + 1);
        const int y = random.bounded(area.top(), area.bottom() + 1);
        const QRgb pixel = reinterpret_cast<const QRgb *>(source.constScanLine(y))[x];
        red += qRed(pixel);
        green += qGreen(pixel);
        blue += qBlue(pixel);
    }
    const auto mean = [](int sum) { return (sum + count / 2) / count; };
    return qRgb(mean(red), mean(green), mean(blue));
}

// OKLab 颜色，lightness 从 0 到 1。lightness 相差同样多时，不同颜色看起来的明暗差别也接近。
// 换算公式见 https://bottosson.github.io/posts/oklab/
struct OkLab {
    double lightness;
    double a;
    double b;
};

OkLab toOkLab(const QColor &color)
{
    const auto linear = [](double value) {
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    const double red = linear(color.redF());
    const double green = linear(color.greenF());
    const double blue = linear(color.blueF());
    const double l = std::cbrt(0.4122214708 * red + 0.5363325363 * green + 0.0514459929 * blue);
    const double m = std::cbrt(0.2119034982 * red + 0.6806995451 * green + 0.1073969566 * blue);
    const double s = std::cbrt(0.0883024619 * red + 0.2817188376 * green + 0.6299787005 * blue);
    return {
        .lightness = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s,
        .a = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
        .b = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s,
    };
}

QColor fromOkLab(const OkLab &color)
{
    const auto cube = [](double value) { return value * value * value; };
    const double l = cube(color.lightness + 0.3963377774 * color.a + 0.2158037573 * color.b);
    const double m = cube(color.lightness - 0.1055613458 * color.a - 0.0638541728 * color.b);
    const double s = cube(color.lightness - 0.0894841775 * color.a - 1.2914855480 * color.b);
    const auto encoded = [](double value) {
        value = std::clamp(value, 0.0, 1.0);
        return float(value <= 0.0031308 ? 12.92 * value : 1.055 * std::pow(value, 1 / 2.4) - 0.055);
    };
    return QColor::fromRgbF(encoded(4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s),
                            encoded(-1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s),
                            encoded(-0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s));
}

// 每格 6 个逻辑像素，在 2 倍屏上是 12×12 个物理像素。缝隙和圆角下方也铺满不透明底色。
// 用固定种子，换回原来的颜色或缓存被淘汰时，方块的位置和明暗都不变。
QBrush noiseTexture(const QColor &color, const QColorTransform &toTarget, qreal scale)
{
    constexpr int cell = 6;
    constexpr int side = cell * 64;
    constexpr qreal inset = 0.4;
    constexpr qreal radius = 0.7;
    // 方格的明度在底色上下 contrast 之内均匀分布。
    constexpr double contrast = 0.04;
    // 比这更暗时，屏幕上分不清相邻方格的明暗。
    constexpr double darkest = 0.17;
    // 太暗或太亮的底色先移进来一点，两个方向都留出变化的余地。
    OkLab base = toOkLab(color);
    base.lightness = std::clamp(base.lightness, darkest + contrast, 1.0 - contrast);
    QImage tile(QSize(side, side) * scale, QImage::Format_RGB32);
    tile.setDevicePixelRatio(scale);
    tile.fill(toTarget.map(fromOkLab(base)));
    QRandomGenerator random(42);
    QPainter painter(&tile);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    for (int y = 0; y < side; y += cell) {
        for (int x = 0; x < side; x += cell) {
            OkLab shade = base;
            shade.lightness += contrast * (2 * random.generateDouble() - 1);
            painter.setBrush(toTarget.map(fromOkLab(shade)));
            painter.drawRoundedRect(QRectF(x + inset, y + inset, cell - 2 * inset, cell - 2 * inset), radius, radius);
        }
    }
    painter.end();
    return QBrush(tile);
}

// picture 在画布上的范围，带小数的边往外取整。
QRect areaOf(const Picture &picture)
{
    return QRectF(picture.position, picture.image.deviceIndependentSize()).toAlignedRect();
}

} // namespace

MosaicTextures::MosaicTextures(const QList<Picture> &pictures)
    : m_pictures(pictures)
{
}

void MosaicTextures::setSelection(const QRect &selection)
{
    m_selection = selection;
    if (selection.isEmpty())
        m_blocks.clear();
}

void MosaicTextures::setPictures(const QList<Picture> &pictures)
{
    m_pictures = pictures;
    ++m_version;
    m_blocks.clear();
}

void MosaicTextures::updatePictures(const QList<Picture> &pictures, const QRegion &changed)
{
    const auto key = [](const Picture &picture) { return picture.image.cacheKey(); };
    if (std::ranges::equal(pictures, m_pictures, {}, key, key))
        return;
    m_pictures = pictures;
    ++m_version;
    for (const auto &[size, grid] : m_blocks.asKeyValueRange()) {
        QPainter painter(&grid.tiles);
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        painter.translate(-grid.extent.topLeft());
        // 取色框最多伸出方格两格。
        const int reach = size * 2;
        for (const QRect &rect : changed) {
            const QRectF area = rect.adjusted(-reach, -reach, reach, reach);
            painter.fillRect(QTransform::fromScale(1.0 / size, 1.0 / size).mapRect(area).toAlignedRect(),
                             Qt::transparent);
        }
        grid.visible = {};
    }
}

QRgb MosaicTextures::blockColor(const QRect &block, const QRect &sample) const
{
    for (const Picture &picture : m_pictures) {
        const QRect area = areaOf(picture);
        if (!area.intersects(block))
            continue;
        const QImage &image = picture.image;
        const qreal scale = image.devicePixelRatio();
        // 每块屏幕的色彩空间不同，只从一块取色。
        const QRect part = (sample & area).translated(-picture.position);
        const QPoint start = part.topLeft() * scale;
        const QPoint end = QPoint(part.x() + part.width(), part.y() + part.height()) * scale;
        return sampledColor(image, QRect(start, end - QPoint(1, 1)) & image.rect(), m_random);
    }
    // 没有屏幕的地方是黑色。
    return qRgb(0, 0, 0);
}

QBrush MosaicTextures::pixelBlocks(int size) const
{
    // 从画布的原点划分固定方格，选区只决定哪些格子可见。
    BlockGrid &grid = m_blocks[size];
    const auto cell = [size](const QPoint &point) {
        return QPoint(int(std::floor(qreal(point.x()) / size)), int(std::floor(qreal(point.y()) / size)));
    };
    const QRect visible(cell(m_selection.topLeft()), cell(m_selection.bottomRight()));
    if (visible != grid.visible) {
        // 留下取过的颜色，选区缩小再拖大时不变。
        const QRect extent = grid.extent | visible;
        QImage tiles(extent.size(), QImage::Format_ARGB32_Premultiplied);
        tiles.fill(Qt::transparent);
        QPainter(&tiles).drawImage(grid.extent.topLeft() - extent.topLeft(), grid.tiles);
        // 取色框的边长是方格的两倍，中心对齐，相邻方格的内容会互相混合。
        const QSize sample = QSize(size * 2, size * 2).boundedTo(m_selection.size());
        for (int y = visible.top(); y <= visible.bottom(); ++y) {
            for (int x = visible.left(); x <= visible.right(); ++x) {
                const QPoint tile = QPoint(x, y) - extent.topLeft();
                if (tiles.pixel(tile) != 0)
                    continue;
                // 边缘的取色框向内平移，避免采到选区外的颜色或只采到一条细线。
                const int left =
                    std::clamp(x * size - size / 2, m_selection.left(), m_selection.right() + 1 - sample.width());
                const int top =
                    std::clamp(y * size - size / 2, m_selection.top(), m_selection.bottom() + 1 - sample.height());
                const QRect block = QRect(x * size, y * size, size, size) & m_selection;
                tiles.setPixel(tile, blockColor(block, QRect(QPoint(left, top), sample)));
            }
        }
        grid = {tiles, extent, visible};
    }
    QBrush brush(grid.tiles);
    brush.setTransform(QTransform::fromScale(size, size).translate(grid.extent.x(), grid.extent.y()));
    return brush;
}

QBrush MosaicTextures::brush(const Style &style, const QColorTransform &toTarget) const
{
    if (style.variant == Noise) {
        const std::pair key(toTarget.map(style.color).rgb(), scale());
        if (!m_noise.contains(key))
            m_noise.insert(key, new QBrush(noiseTexture(style.color, toTarget, scale())));
        return *m_noise.object(key);
    }
    return pixelBlocks(style.blockSize);
}

std::optional<QRgb> MosaicTextures::colorAt(const QPointF &pos) const
{
    if (!m_selection.contains(QPoint(int(std::floor(pos.x())), int(std::floor(pos.y())))))
        return std::nullopt;
    for (const Picture &picture : m_pictures) {
        const QPointF inside = (pos - picture.position) * picture.image.devicePixelRatio();
        const QPoint pixel(int(std::floor(inside.x())), int(std::floor(inside.y())));
        if (picture.image.rect().contains(pixel))
            return picture.image.pixel(pixel);
    }
    return std::nullopt;
}

qreal MosaicTextures::scale() const
{
    // 选区铺到缩放不同的几块屏幕时，按最大的画。
    const Picture &finest = *std::ranges::max_element(m_pictures, {}, [this](const Picture &picture) {
        return std::pair(areaOf(picture).intersects(m_selection), picture.image.devicePixelRatio());
    });
    // 缩小的贴图上，一个逻辑像素可能对应几十个图片的像素，纹理不用画得那么细。
    return std::min(finest.image.devicePixelRatio(), 4.0);
}

QBrush MosaicRectangle::barcodeBrush() const
{
    const QRectF box = this->box();
    const QTransform toCanvas = this->toCanvas();
    const qreal scale = m_textures->scale();
    const int version = m_textures->version();
    if (m_barcode.image.isNull() || m_barcode.box != box || m_barcode.toCanvas != toCanvas || m_barcode.scale != scale
        || m_barcode.version != version) {
        const QImage image = barcode(box.size(), scale, m_seed, [&](const QPointF &pos) {
            return m_textures->colorAt(toCanvas.map(box.topLeft() + pos));
        });
        m_barcode = {box, toCanvas, scale, version, image};
    }
    QBrush brush(m_barcode.image);
    brush.setTransform(QTransform::fromScale(1 / scale, 1 / scale) * QTransform::fromTranslate(box.x(), box.y())
                       * toCanvas);
    return brush;
}

void MosaicRectangle::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    // 覆盖边缘也只取原图或纹理中的一种颜色，不混入被遮挡的像素。
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    const bool isBarcode = style().variant == MosaicTextures::Barcode;
    // 矩形旋转后，斜着的条纹边缘才平滑。
    painter.setRenderHint(QPainter::SmoothPixmapTransform, isBarcode);
    painter.fillPath(toCanvas().map(area()), isBarcode ? barcodeBrush() : m_textures->brush(style(), toTarget));
    painter.restore();
}

QRectF MosaicStroke::append(const QPointF &pos)
{
    constexpr int pointsPerPart = 64;
    const QPointF last = m_parts.last().path.currentPosition();
    if (m_parts.last().path.elementCount() >= pointsPerPart)
        m_parts.append({QPainterPath(last), {}});
    m_parts.last().path.lineTo(pos);
    m_parts.last().area.clear();
    const qreal margin = m_style.width / 2.0 + kAntialiasMargin;
    return QRectF(last, pos).normalized().adjusted(-margin, -margin, margin, margin);
}

void MosaicStroke::translate(const QPointF &offset)
{
    for (Part &part : m_parts) {
        part.path.translate(offset);
        part.area.translate(offset);
    }
}

QPainterPath MosaicStroke::outline(const QPainterPath &path) const
{
    QPainterPath area;
    if (path.isEmpty()) {
        const qreal radius = m_style.width / 2.0;
        area.addEllipse(path.currentPosition(), radius, radius);
    } else {
        QPainterPathStroker stroker;
        stroker.setWidth(m_style.width);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        area = stroker.createStroke(path);
    }
    return area;
}

void MosaicStroke::paint(QPainter &painter, const QColorTransform &toTarget) const
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    const QRectF clip = painter.clipBoundingRect();
    const QBrush brush = m_textures->brush(m_style, toTarget);
    for (const Part &part : m_parts) {
        if (part.area.isEmpty())
            part.area = outline(part.path);
        if (!painter.hasClipping() || clip.intersects(part.area.controlPointRect()))
            painter.fillPath(part.area, brush);
    }
    painter.restore();
}

} // namespace stasis::annotation
