#include "platform/TrayIcon.h"

#include <QIcon>
#include <QSystemTrayIcon>

namespace stasis::platform {

void setTrayIcon(QSystemTrayIcon *tray, const QString &path, bool isMask)
{
    QIcon icon(path);
    icon.setIsMask(isMask);
    tray->setIcon(icon);
}

} // namespace stasis::platform
