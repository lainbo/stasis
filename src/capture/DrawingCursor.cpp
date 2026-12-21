#include "capture/DrawingCursor.h"

#include <QLineF>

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

} // namespace stasis
