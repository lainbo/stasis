#include "platform/Relaunch.h"

#include <QCoreApplication>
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
    // 不放开标记，新的进程会马上退出。
    CloseHandle(runningMark);
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
}

} // namespace stasis::platform
