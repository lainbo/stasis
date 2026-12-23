#include "capture/PanelLayout.h"

#include <QPainter>

#include <algorithm>
#include <array>

namespace stasis {

void paintResizeHandles(QPainter &painter, const QRect &selection)
{
    const int left = selection.x();
    const int top = selection.y();
    const int right = selection.x() + selection.width();
    const int bottom = selection.y() + selection.height();
    const int midX = (left + right) / 2;
    const int midY = (top + bottom) / 2;
    painter.setPen(QPen(kAccent, 1));
    painter.setBrush(Qt::white);
    for (const QPoint &center :
         {QPoint(left, top), QPoint(midX, top), QPoint(right, top), QPoint(right, midY), QPoint(right, bottom),
          QPoint(midX, bottom), QPoint(left, bottom), QPoint(left, midY)}) {
        painter.drawRect(QRectF(center.x() - kResizeHandleSize / 2.0, center.y() - kResizeHandleSize / 2.0,
                                kResizeHandleSize, kResizeHandleSize));
    }
}

QPoint panelPosition(const QSize &size, const QRect &selection, const QSize &screen)
{
    const int selectionRight = selection.x() + selection.width();
    const int selectionBottom = selection.y() + selection.height();

    const int x = std::clamp(selectionRight - size.width(), kPanelGap, screen.width() - kPanelGap - size.width());
    int y = selectionBottom + kPanelGap;
    if (y + size.height() > screen.height()) {
        y = selection.y() - kPanelGap - size.height();
        if (y < 0)
            y = selectionBottom - kPanelGap - size.height();
    }
    return {x, y};
}

QRect previewArea(const QSize &minimum, const QRect &selection, const QRect &panels, Qt::Orientation direction,
                  const QSize &screen)
{
    const QRect around = selection.adjusted(-kPanelGap, -kPanelGap, kPanelGap, kPanelGap);
    const QRect whole(QPoint(), screen);
    std::array places{whole, whole, whole, whole};
    places[0].setLeft(around.right() + 1);
    places[1].setRight(around.left() - 1);
    places[2].setTop(around.bottom() + 1);
    places[3].setBottom(around.top() - 1);
    if (direction == Qt::Horizontal)
        std::ranges::rotate(places, places.begin() + 2);

    const QRect blocked = panels.adjusted(-kPanelGap, -kPanelGap, kPanelGap, kPanelGap);
    for (const QRect &place : places) {
        std::array parts{place, place, place, place};
        // 去掉工具栏占用的部分，留下它的一侧。
        if (place.isValid() && place.intersects(blocked)) {
            parts[0].setBottom(blocked.top() - 1);
            parts[1].setTop(blocked.bottom() + 1);
            parts[2].setRight(blocked.left() - 1);
            parts[3].setLeft(blocked.right() + 1);
        }
        for (const QRect &part : parts) {
            if (part.width() >= minimum.width() && part.height() >= minimum.height())
                return part;
        }
    }
    // 工具栏在选区里面时，贴着选区的下边。
    QRect inside = selection.adjusted(kPanelGap, kPanelGap, -kPanelGap, -kPanelGap);
    if (inside.intersects(blocked))
        inside.setBottom(blocked.top() - 1);
    return inside;
}

QPoint previewPosition(const QSize &size, const QRect &selection, const QRect &area)
{
    // 选区的左上角在 area 外面时，取 area 里离它最近的地方。
    const auto nearest = [](int wanted, int low, int high) { return std::max(low, std::min(wanted, high)); };
    return {nearest(selection.x(), area.left(), area.right() + 1 - size.width()),
            nearest(selection.y(), area.top(), area.bottom() + 1 - size.height())};
}

} // namespace stasis
