#pragma once

#include <QColor>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <Qt>

class QPainter;

namespace stasis {

// 截图、长截图和录屏的窗口共用的外观，以及面板摆放的位置。坐标都从屏幕的左上角算起。

// 选区边框的颜色，和选区外面盖上的半透明黑色。
inline constexpr QColor kAccent(0x0A, 0x84, 0xFF);
inline constexpr QColor kDim(0, 0, 0, 110);
// 面板和选区、屏幕边缘的间距。
inline constexpr int kPanelGap = 8;
// 调整选区大小的方块的边长。
inline constexpr int kResizeHandleSize = 7;

// 在选区的四个角和四条边中间画上调整大小的方块。
void paintResizeHandles(QPainter &painter, const QRect &selection);

// 工具栏（连同二级菜单）优先放在选区下方并与右边对齐；下方放不下就放到上方，上下都放不下就放进选区里。
QPoint panelPosition(const QSize &size, const QRect &selection, const QSize &screen);

// 长截图的缩略图可以用的地方，至少有 minimum 那么大，不和 panels 重叠。在选区外面找，竖向滚动时先看左右两边，
// 横向滚动时先看上下。外面都放不下时用选区里面。
QRect previewArea(const QSize &minimum, const QRect &selection, const QRect &panels, Qt::Orientation direction,
                  const QSize &screen);
// 在 area 里紧挨着选区摆放。
QPoint previewPosition(const QSize &size, const QRect &selection, const QRect &area);

} // namespace stasis
