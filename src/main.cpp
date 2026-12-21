#include "app/Application.h"
#include "platform/Relaunch.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Stasis"));
    QApplication::setOrganizationName(QStringLiteral("Stasis"));
    QApplication::setQuitOnLastWindowClosed(false);

    int exitCode = 0;
    {
        stasis::Application stasis;
        exitCode = app.exec();
    }
    if (exitCode != stasis::Application::kRestartExitCode)
        return exitCode;
    // 这时快捷键已经注销，新的进程可以注册同一个。
    stasis::platform::launchNewInstance();
    return 0;
}
