#include "capture/RegionSelector.h"

#include <algorithm>
#include <cstdlib>

namespace stasis {

namespace {

// 鼠标离选区的边或角多近时算作按在边或角上。
constexpr int kHandleTolerance = 6;

// 选区的四条边。right 和 bottom 不包含在选区内，宽度就是 right - left。
struct Edges {
    int left, top, right, bottom;

    explicit Edges(const QRect &rect)
        : left(rect.x())
        , top(rect.y())
        , right(rect.x() + rect.width())
        , bottom(rect.y() + rect.height())
    {
    }

    QRect normalized() const
    {
        const auto [l, r] = std::minmax(left, right);
        const auto [t, b] = std::minmax(top, bottom);
        return QRect(l, t, r - l, b - t);
    }
};

// screen 里离 pos 最近的点。右边和下边也算在里面，框选时才能选到最后一列和最后一行。
QPoint nearestPoint(const QRect &screen, const QPoint &pos)
{
    const Edges bounds(screen);
    return QPoint(std::clamp(pos.x(), bounds.left, bounds.right), std::clamp(pos.y(), bounds.top, bounds.bottom));
}

// 把 rect 移进 area，大小不变。放不下时和 area 的左上角对齐。
QRect movedInto(QRect rect, const QRect &area)
{
    const auto nearest = [](int wanted, int low, int high) { return std::max(low, std::min(wanted, high)); };
    rect.moveTo(nearest(rect.x(), area.x(), area.x() + area.width() - rect.width()),
                nearest(rect.y(), area.y(), area.y() + area.height() - rect.height()));
    return rect;
}

} // namespace

int distanceTo(const QRect &screen, const QPoint &pos)
{
    return (nearestPoint(screen, pos) - pos).manhattanLength();
}

RegionSelector::RegionSelector(const QList<QRect> &screens)
    : m_screens(screens)
{
    for (const QRect &screen : screens)
        m_bounds |= screen;
}

RegionSelector::Handle RegionSelector::handleAt(const QPoint &pos) const
{
    if (!hasSelection())
        return Handle::None;

    const Edges e(m_rect);
    const auto near = [](int a, int b) { return std::abs(a - b) <= kHandleTolerance; };
    const bool nearLeft = near(pos.x(), e.left);
    const bool nearRight = near(pos.x(), e.right);
    const bool nearTop = near(pos.y(), e.top);
    const bool nearBottom = near(pos.y(), e.bottom);
    const bool withinX = pos.x() >= e.left - kHandleTolerance && pos.x() <= e.right + kHandleTolerance;
    const bool withinY = pos.y() >= e.top - kHandleTolerance && pos.y() <= e.bottom + kHandleTolerance;

    if (nearTop && nearLeft)
        return Handle::TopLeft;
    if (nearTop && nearRight)
        return Handle::TopRight;
    if (nearBottom && nearLeft)
        return Handle::BottomLeft;
    if (nearBottom && nearRight)
        return Handle::BottomRight;
    if (nearLeft && withinY)
        return Handle::Left;
    if (nearRight && withinY)
        return Handle::Right;
    if (nearTop && withinX)
        return Handle::Top;
    if (nearBottom && withinX)
        return Handle::Bottom;
    if (m_rect.contains(pos))
        return Handle::Move;
    return Handle::None;
}

Qt::CursorShape RegionSelector::cursorFor(Handle handle)
{
    switch (handle) {
    case Handle::None:
        return Qt::CrossCursor;
    case Handle::Move:
        return Qt::SizeAllCursor;
    case Handle::TopLeft:
    case Handle::BottomRight:
        return Qt::SizeFDiagCursor;
    case Handle::TopRight:
    case Handle::BottomLeft:
        return Qt::SizeBDiagCursor;
    case Handle::Top:
    case Handle::Bottom:
        return Qt::SizeVerCursor;
    case Handle::Left:
    case Handle::Right:
        return Qt::SizeHorCursor;
    }
    Q_UNREACHABLE_RETURN(Qt::CrossCursor);
}

std::array<QRect, 4> RegionSelector::edgeAreas() const
{
    constexpr int thickness = 2 * kHandleTolerance + 1;
    const QRect outer =
        m_rect.adjusted(-kHandleTolerance, -kHandleTolerance, kHandleTolerance + 1, kHandleTolerance + 1);
    std::array areas{outer, outer, outer, outer};
    areas[0].setWidth(thickness);
    areas[1].setHeight(thickness);
    areas[2].setLeft(outer.right() + 1 - thickness);
    areas[3].setTop(outer.bottom() + 1 - thickness);
    for (QRect &area : areas)
        area &= m_bounds;
    return areas;
}

void RegionSelector::press(const QPoint &pos)
{
    m_handle = handleAt(pos);
    if (m_handle == Handle::None) {
        m_drag = Drag::Create;
        m_pressPos = clamped(pos);
        m_rect = {};
    } else {
        m_drag = Drag::Adjust;
        m_pressPos = pos;
        m_pressRect = m_rect;
    }
}

void RegionSelector::move(const QPoint &pos)
{
    if (m_drag == Drag::Create) {
        const QPoint p = clamped(pos);
        m_rect = QRect(QPoint(std::min(p.x(), m_pressPos.x()), std::min(p.y(), m_pressPos.y())),
                       QSize(std::abs(p.x() - m_pressPos.x()), std::abs(p.y() - m_pressPos.y())));
        // 两块屏幕只有一个角挨着时，中间可能一块也没有铺到。
        m_rect &= screensUnder(m_rect);
        return;
    }

    if (m_handle == Handle::Move) {
        // 鼠标在屏幕上时，选区一定铺到那块屏幕。
        const QRect moved = m_pressRect.translated(clamped(pos) - m_pressPos);
        // 比铺到的屏幕还大的，留在全部屏幕的范围里。
        m_rect = movedInto(movedInto(moved, screensUnder(moved)), m_bounds);
        return;
    }

    const QPoint delta = pos - m_pressPos;
    const Edges bounds(m_bounds);
    Edges e(m_pressRect);
    const auto adjust = [](int &edge, int offset, int low, int high) { edge = std::clamp(edge + offset, low, high); };
    if (m_handle == Handle::Left || m_handle == Handle::TopLeft || m_handle == Handle::BottomLeft)
        adjust(e.left, delta.x(), bounds.left, bounds.right);
    if (m_handle == Handle::Right || m_handle == Handle::TopRight || m_handle == Handle::BottomRight)
        adjust(e.right, delta.x(), bounds.left, bounds.right);
    if (m_handle == Handle::Top || m_handle == Handle::TopLeft || m_handle == Handle::TopRight)
        adjust(e.top, delta.y(), bounds.top, bounds.bottom);
    if (m_handle == Handle::Bottom || m_handle == Handle::BottomLeft || m_handle == Handle::BottomRight)
        adjust(e.bottom, delta.y(), bounds.top, bounds.bottom);
    // 拖到和对边重合，或者一块屏幕也没有铺到时，保留上一个位置，调整选区不会让它消失。
    const QRect adjusted = e.normalized();
    if (const QRect visible = adjusted & screensUnder(adjusted); !visible.isEmpty())
        m_rect = visible;
}

void RegionSelector::release()
{
    m_drag = Drag::None;
    m_handle = Handle::None;
}

void RegionSelector::extendTo(const QPoint &pos)
{
    const QRect extended = m_rect.united(QRect(pos, QSize(1, 1)));
    m_rect = extended & screensUnder(extended);
}

void RegionSelector::clear()
{
    m_rect = {};
    release();
}

QPoint RegionSelector::clamped(const QPoint &pos) const
{
    const auto distance = [&pos](const QRect &screen) { return distanceTo(screen, pos); };
    return nearestPoint(*std::ranges::min_element(m_screens, {}, distance), pos);
}

QRect RegionSelector::screensUnder(const QRect &rect) const
{
    QRect area;
    for (const QRect &screen : m_screens) {
        if (screen.intersects(rect))
            area |= screen;
    }
    return area;
}

} // namespace stasis
