#pragma once

#include <QSize>

class QColor;
class QIcon;
class QPainter;
class QPoint;

namespace stasis::settings {

inline constexpr QSize kIconSize(20, 20);

// 把图标画在 position。图标本身是深灰色的，这里换成 color，深色外观下也看得清。
void drawIcon(QPainter *painter, const QPoint &position, const QIcon &icon, const QColor &color);

} // namespace stasis::settings
