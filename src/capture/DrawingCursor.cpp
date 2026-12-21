#include "capture/DrawingCursor.h"

#include <QImage>
#include <QLineF>
#include <QPainterPath>
#include <QPixmap>
#include <QPolygonF>

#include <array>
#include <cmath>
#include <utility>

namespace stasis {

namespace {

// 短线的粗细和长度、短线和圆点的间距、白色描边的宽度。
constexpr qreal kLineWidth = 1.5;
constexpr int kLineLength = 5;
constexpr int kLineGap = 4;
constexpr int kOutline = 1;
constexpr qreal kOutlinedWidth = kLineWidth + kOutline * 2;

} // namespace

int drawingCursorRadius(int width)
{
    // 方形线帽让短线的两端各长出半个线宽。
    return int(std::ceil(width / 2.0 + kLineGap + kLineLength + kOutlinedWidth / 2));
}

void paintDrawingCursor(QPainter &painter, int width, const std::optional<QColor> &dotColor)
{
    const qreal radius = width / 2.0;
    painter.setRenderHint(QPainter::Antialiasing);

    if (dotColor) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(*dotColor);
        painter.drawEllipse(QPointF(), radius, radius);
        // 描边画在圆点外侧，不改变圆点的大小。
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Qt::white, kOutline));
        painter.drawEllipse(QPointF(), radius + kOutline / 2.0, radius + kOutline / 2.0);
    }

    // 黑线加白色描边，在深色和浅色画面上都看得清。
    const qreal lineStart = radius + kLineGap;
    const qreal lineEnd = lineStart + kLineLength;
    const std::array lines{QLineF(lineStart, 0, lineEnd, 0), QLineF(-lineStart, 0, -lineEnd, 0),
                           QLineF(0, lineStart, 0, lineEnd), QLineF(0, -lineStart, 0, -lineEnd)};
    for (const auto &[color, lineWidth] : {std::pair(Qt::white, kOutlinedWidth), std::pair(Qt::black, kLineWidth)}) {
        painter.setPen(QPen(color, lineWidth, Qt::SolidLine, Qt::SquareCap));
        painter.drawLines(lines.data(), int(lines.size()));
    }
}

QCursor rotateCursor(qreal angle, qreal devicePixelRatio)
{
    // 图片的中心到四边的距离，鼠标的位置在图片正中间。
    constexpr int kRadius = 12;
    // 按拐角在左上方的样子计算：竖线在 x = kOffset，横线在 y = kOffset，箭头朝右和朝下。
    constexpr qreal kOffset = -4;
    constexpr qreal kArrowBase = 4;
    constexpr qreal kArrowTip = 8.5;
    constexpr qreal kArrowHalfWidth = 3.25;
    constexpr qreal kBendRadius = 3.5;
    const QRectF bend(kOffset, kOffset, kBendRadius * 2, kBendRadius * 2);
    QPainterPath line(QPointF(kOffset, kArrowBase));
    line.arcTo(bend, 180, -90);
    line.lineTo(kArrowBase, kOffset);
    const QPolygonF rightArrow(
        {{kArrowTip, kOffset}, {kArrowBase, kOffset - kArrowHalfWidth}, {kArrowBase, kOffset + kArrowHalfWidth}});
    const QPolygonF downArrow(
        {{kOffset, kArrowTip}, {kOffset - kArrowHalfWidth, kArrowBase}, {kOffset + kArrowHalfWidth, kArrowBase}});

    QImage image(QSize(kRadius, kRadius) * 2 * devicePixelRatio, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(devicePixelRatio);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(kRadius, kRadius);
    painter.rotate(angle + 135);
    for (const auto &[color, outline] : {std::pair(Qt::white, kOutline * 2), std::pair(Qt::black, 0)}) {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, kLineWidth + outline, Qt::SolidLine, Qt::FlatCap));
        painter.drawPath(line);
        painter.setBrush(color);
        painter.setPen(outline > 0 ? QPen(color, outline, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin) : Qt::NoPen);
        painter.drawPolygon(rightArrow);
        painter.drawPolygon(downArrow);
    }
    painter.end();
    return QCursor(QPixmap::fromImage(image), kRadius, kRadius);
}

} // namespace stasis
