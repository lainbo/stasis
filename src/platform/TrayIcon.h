#pragma once

class QString;
class QSystemTrayIcon;

namespace stasis::platform {

// 让 tray 显示 path 这张 SVG。图里的黑色换成在菜单栏或任务栏上看得清的颜色，深浅变了也跟着换，其他颜色不变。
// isMask 表示图里只有黑色。不是的话，要在 tray 显示出来以后调用。
void setTrayIcon(QSystemTrayIcon *tray, const QString &path, bool isMask);

} // namespace stasis::platform
