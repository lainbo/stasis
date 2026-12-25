#pragma once

#include <QList>
#include <QPoint>
#include <QRect>
#include <Qt>

#include <array>

namespace stasis {

// pos 离 screen 多远，在里面或者边上时是 0。
int distanceTo(const QRect &screen, const QPoint &pos);

// 选区及其鼠标交互：拖出新选区、拖动选区、拖动边和角调整大小。选区可以从一块屏幕拖到另一块，至少铺到其中一块。
// 坐标是逻辑像素，几块屏幕共用一个坐标系，与界面控件无关。
class RegionSelector {
public:
    enum class Handle {
        None,
        Move,
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left,
    };

    explicit RegionSelector(const QList<QRect> &screens);

    QRect rect() const { return m_rect; }
    void setRect(const QRect &rect) { m_rect = rect; }
    bool hasSelection() const { return !m_rect.isEmpty(); }
    bool isDragging() const { return m_drag != Drag::None; }
    // 正在拖出新选区，或者拖动选区的边或角。
    bool isResizing() const { return isDragging() && m_handle != Handle::Move; }

    // pos 处的可操作部位，用来决定鼠标指针形状。
    Handle handleAt(const QPoint &pos) const;
    static Qt::CursorShape cursorFor(Handle handle);
    // 能拖动的四条边，包括四个角。只在有选区时调用。
    std::array<QRect, 4> edgeAreas() const;

    // 点在已有选区的边、角或内部时调整这个选区，否则开始拖一个新选区。
    void press(const QPoint &pos);
    // 只在 isDragging() 时调用。
    void move(const QPoint &pos);
    void release();
    // 把选区延长到包含 pos，只在有选区时调用。
    void extendTo(const QPoint &pos);
    void clear();

private:
    enum class Drag { None, Create, Adjust };

    // 屏幕上离 pos 最近的点。
    QPoint clamped(const QPoint &pos) const;
    // rect 铺到的屏幕合起来的范围，一块也没有铺到时为空。
    QRect screensUnder(const QRect &rect) const;

    QList<QRect> m_screens;
    // 全部屏幕合起来的范围。
    QRect m_bounds;
    QRect m_rect;
    Drag m_drag = Drag::None;
    Handle m_handle = Handle::None;
    QPoint m_pressPos;
    QRect m_pressRect;
};

} // namespace stasis
