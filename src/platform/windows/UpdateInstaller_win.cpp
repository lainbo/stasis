#include "platform/UpdateInstaller.h"

#include "platform/windows/PendingUpdate.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSettings>

#include <windows.h>

#include <winrt/base.h>

#include <utility>

namespace stasis::platform {

namespace {

QDir updateFolder()
{
    return QDir(QDir::temp().filePath(QStringLiteral("Stasis-update")));
}

class SetupInstaller : public UpdateInstaller {
public:
    SetupInstaller(const QString &package, const QByteArray &sha256, std::function<void(const QString &)> done)
        : m_package(package)
        , m_sha256(sha256)
    {
        // 下载时已经检查过，没有别的要准备。
        QMetaObject::invokeMethod(&m_context, [done = std::move(done)] { done({}); }, Qt::QueuedConnection);
    }

    ~SetupInstaller() override
    {
        if (pendingUpdate.isEmpty())
            removeUpdateFiles();
    }

    QString install() override
    {
        // 先不让别的程序改写、删除或替换安装包，再检查它。用户还开着拼图窗口时，可能很久以后才会运行。
        const QString path = QDir::toNativeSeparators(m_package);
        winrt::file_handle lock(CreateFileW(reinterpret_cast<const wchar_t *>(path.utf16()), GENERIC_READ,
                                            FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!lock)
            return qt_error_string();
        QFile file(m_package);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || hash.result() != m_sha256)
            return QCoreApplication::translate("stasis::platform", "update.wrongContent");
        // 不关闭，一直锁到 Stasis 退出，那时安装包已经在运行。
        lock.detach();
        pendingUpdate = m_package;
        return {};
    }

private:
    QString m_package;
    QByteArray m_sha256;
    // 销毁以后不再调用回调。
    QObject m_context;
};

} // namespace

QString prepareUpdatePackagePath()
{
    removeUpdateFiles();
    updateFolder().mkpath(QStringLiteral("."));
    // 单独放一个文件夹，安装包运行时不会用到临时文件夹里别的程序留下的 dll。
    return updateFolder().filePath(QStringLiteral("Stasis-Setup.exe"));
}

void removeUpdateFiles()
{
    updateFolder().removeRecursively();
}

QString problemWithUpdating()
{
    // 安装包记下的位置，名字是 Stasis.iss 里的 AppId 加上 _is1。
    const QSettings installed(
        QStringLiteral(
            R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion\Uninstall\com.stasis.Stasis_is1)"),
        QSettings::NativeFormat);
    const QString folder = installed.value("InstallLocation").toString();
    if (!folder.isEmpty() && QDir(folder) == QDir(QCoreApplication::applicationDirPath()))
        return {};
    return QCoreApplication::translate("stasis::platform", "update.notInstalled.windows");
}

std::unique_ptr<UpdateInstaller> prepareUpdate(const QString &package, const QString &, const QByteArray &sha256,
                                               std::function<void(const QString &)> done)
{
    return std::make_unique<SetupInstaller>(package, sha256, std::move(done));
}

} // namespace stasis::platform
