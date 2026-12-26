#include "platform/TrayIcon.h"

#include <QIcon>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QResource>
#include <QSvgRenderer>
#include <QSystemTrayIcon>
#include <QWinEventNotifier>

#include <windows.h>

#include <functional>

namespace stasis::platform {

namespace {

constexpr auto kThemeKey = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";
// 任务栏的图标在 100% 缩放时是 16 像素，在 400% 时是 64 像素。
constexpr int kLargestIcon = 64;

// 任务栏和程序窗口的深浅可以分开设置，Qt 只提供后者。
bool isTaskbarLight()
{
    DWORD light = 0;
    DWORD size = sizeof(light);
    RegGetValueW(HKEY_CURRENT_USER, kThemeKey, L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return light != 0;
}

// 任务栏的深浅变化时调用 changed，直到返回的对象销毁。
QWinEventNotifier *watchTaskbar(QObject *parent, std::function<void()> changed)
{
    HKEY key = nullptr;
    RegOpenKeyExW(HKEY_CURRENT_USER, kThemeKey, 0, KEY_NOTIFY, &key);
    const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    // 每次只通知一次，收到以后要重新等。
    const auto wait = [key, event] { RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, event, TRUE); };
    auto *notifier = new QWinEventNotifier(event, parent);
    QObject::connect(notifier, &QWinEventNotifier::activated, notifier, [wait, changed = std::move(changed)] {
        wait();
        changed();
    });
    QObject::connect(notifier, &QObject::destroyed, [key, event] {
        RegCloseKey(key);
        CloseHandle(event);
    });
    wait();
    return notifier;
}

// 黑色换成白色，其他颜色不变。
QIcon whiteIcon(const QString &path)
{
    QByteArray svg = QResource(path).uncompressedData();
    svg.replace("black", "white");
    QPixmap pixmap(kLargestIcon, kLargestIcon);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    QSvgRenderer(svg).render(&painter);
    painter.end();
    return pixmap;
}

} // namespace

void setTrayIcon(QSystemTrayIcon *tray, const QString &path, bool /*isMask*/)
{
    static QPointer<QWinEventNotifier> watcher;
    delete watcher;
    const auto show = [tray, path] { tray->setIcon(isTaskbarLight() ? QIcon(path) : whiteIcon(path)); };
    watcher = watchTaskbar(tray, show);
    show();
}

} // namespace stasis::platform
