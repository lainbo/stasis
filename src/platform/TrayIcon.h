#pragma once

class QString;
class QSystemTrayIcon;

namespace stasis::platform {

// 让 tray 显示 path 这张 SVG。isMask 为 true 时图里只有黑色，换成在菜单栏或任务栏上看得清的颜色，深浅变了也跟着换。
void setTrayIcon(QSystemTrayIcon *tray, const QString &path, bool isMask);

} // namespace stasis::platform
