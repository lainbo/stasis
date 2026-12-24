#include "platform/UpdateInstaller.h"

#include "platform/windows/PendingUpdate.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFuture>
#include <QSettings>
#include <QtConcurrentRun>

#include <utility>

namespace stasis::platform {

namespace {

// 单独放一个文件夹，安装包运行时不会用到临时文件夹里别的程序留下的 dll。
QDir updateFolder()
{
    return QDir(QDir::temp().filePath(QStringLiteral("Stasis-update")));
}

QString packagePath()
{
    return updateFolder().filePath(QStringLiteral("Stasis-Setup.exe"));
}

// 返回失败的原因，成功时为空。
QString savePackage(const QByteArray &package)
{
    updateFolder().mkpath(QStringLiteral("."));
    QFile file(packagePath());
    return file.open(QIODevice::WriteOnly) && file.write(package) == package.size() && file.flush()
        ? QString()
        : file.errorString();
}

class SetupInstaller : public UpdateInstaller {
public:
    SetupInstaller(const QByteArray &package, std::function<void(const QString &)> done)
        : m_saving(QtConcurrent::run(savePackage, package))
    {
        m_saving.then(&m_context, std::move(done));
    }

    ~SetupInstaller() override
    {
        m_saving.waitForFinished();
        if (pendingUpdate.package.isEmpty())
            removeUsedUpdate();
    }

    QString install(bool showsProgress) override
    {
        pendingUpdate = {packagePath(), showsProgress};
        return {};
    }

private:
    QFuture<QString> m_saving;
    // 销毁以后不再调用回调。
    QObject m_context;
};

} // namespace

void removeUsedUpdate()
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
    return QCoreApplication::translate("stasis::platform",
                                       "Stasis 还没有安装，不能更新。请到 GitHub 下载安装包，安装以后再用。");
}

std::unique_ptr<UpdateInstaller> prepareUpdate(const QByteArray &package, const QString &,
                                               std::function<void(const QString &)> done)
{
    return std::make_unique<SetupInstaller>(package, std::move(done));
}

} // namespace stasis::platform
