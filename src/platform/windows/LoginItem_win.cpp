#include "platform/LoginItem.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QSettings>
#include <QUrl>

namespace stasis::platform {

namespace {

constexpr auto kValue = "Stasis";

QSettings programs()
{
    return QSettings(QStringLiteral(R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Run)"),
                     QSettings::NativeFormat);
}

} // namespace

LoginItem loginItem()
{
    if (!programs().contains(kValue))
        return LoginItem::Off;
    // 用户在系统设置或任务管理器里关掉时，Run 里的保留，在这里记下。第一个字节是奇数表示关掉了。
    const QSettings choices(
        QStringLiteral(R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run)"),
        QSettings::NativeFormat);
    const QByteArray choice = choices.value(kValue).toByteArray();
    return !choice.isEmpty() && choice[0] & 1 ? LoginItem::Denied : LoginItem::On;
}

QString setLoginItem(bool on)
{
    QSettings settings = programs();
    if (on)
        settings.setValue(kValue, u'"' + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + u'"');
    else
        settings.remove(kValue);
    settings.sync();
    return settings.status() == QSettings::NoError
        ? QString()
        : QCoreApplication::translate("stasis::platform", "没能写入注册表，可能被安全软件拦住了。");
}

void openLoginItemSettings()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:startupapps")));
}

} // namespace stasis::platform
