#include "platform/Relaunch.h"

#include "platform/windows/PendingUpdate.h"

#include <QCoreApplication>
#include <QDir>
#include <QProcess>

#include <windows.h>

namespace stasis::platform {

namespace {

HANDLE runningMark = nullptr;

} // namespace

bool claimSingleInstance()
{
    // 安装包和卸载程序也用这个名字判断 Stasis 是不是在运行，见 Stasis.iss 的 AppMutex。
    runningMark = CreateMutexW(nullptr, FALSE, L"com.stasis.Stasis");
    // 另一个 Stasis 以管理员身份运行时，这里没有权限打开它的标记，得到空的句柄。
    return runningMark && GetLastError() != ERROR_ALREADY_EXISTS;
}

void launchNewInstance()
{
    // 不放开标记，新的进程会马上退出，安装包会让用户先退出 Stasis。
    CloseHandle(runningMark);
    const QString app = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    // 自动安装时用户可能正在用别的程序，不显示进度的窗口。出错时都由安装包说明。
    // 装到一半取消会留下新旧混在一起的文件，所以不能取消。安装包结束时会打开 app，见 Stasis.iss。
    const QStringList options{pendingUpdate.showsProgress ? QStringLiteral("/SILENT") : QStringLiteral("/VERYSILENT"),
                              QStringLiteral("/NOCANCEL"), QStringLiteral("/NORESTART"),
                              QStringLiteral("/RELAUNCH=") + app};
    // 安装包可能被安全软件拦住，这时回到现在的版本。
    if (pendingUpdate.package.isEmpty() || !QProcess::startDetached(pendingUpdate.package, options))
        QProcess::startDetached(app, {});
}

} // namespace stasis::platform
