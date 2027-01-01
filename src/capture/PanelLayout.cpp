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
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(kAccent, 1));
    painter.setBrush(Qt::white);
    for (const QPoint &center : {QPoint(left, top), QPoint(midX, top), QPoint(right, top), QPoint(right, midY),
                                 QPoint(right, bottom), QPoint(midX, bottom), QPoint(left, bottom), QPoint(left, midY)})
        painter.drawEllipse(QPointF(center), kResizeHandleSize / 2.0, kResizeHandleSize / 2.0);
    painter.restore();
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
    // 工具栏也在选区里面时，用它上面和下面较高的一边。
    QRect inside = selection.adjusted(kPanelGap, kPanelGap, -kPanelGap, -kPanelGap);
    if (inside.intersects(blocked)) {
        if (blocked.top() - inside.top() >= inside.bottom() - blocked.bottom())
            inside.setBottom(blocked.top() - 1);
        else
            inside.setTop(blocked.bottom() + 1);
    }
    return inside;
}

QPoint nearestPosition(const QSize &size, const QPoint &wanted, const QRect &area)
{
    const auto nearest = [](int wanted, int low, int high) { return std::max(low, std::min(wanted, high)); };
    return {nearest(wanted.x(), area.left(), area.right() + 1 - size.width()),
            nearest(wanted.y(), area.top(), area.bottom() + 1 - size.height())};
}

} // namespace stasis
