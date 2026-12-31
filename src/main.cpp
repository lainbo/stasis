#include "app/Application.h"
#include "ocr/TextRecognizer.h"
#include "platform/Clipboard.h"
#include "platform/Relaunch.h"
#include "platform/UpdateInstaller.h"

#include <QApplication>
#include <QRawFont>

int main(int argc, char *argv[])
{
#ifdef Q_OS_MACOS
    if (const std::optional<int> exitCode = stasis::ocr::runRecognizer(argc, argv))
        return *exitCode;
#endif
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Stasis"));
    QApplication::setOrganizationName(QStringLiteral("Stasis"));
    QApplication::setQuitOnLastWindowClosed(false);

#ifdef Q_OS_WIN
    // Qt 从程序文件里读到的有四段，比如 1.0.1.0。
    QApplication::setApplicationVersion(QStringLiteral(STASIS_VERSION));
    if (!stasis::platform::claimSingleInstance())
        return 0;
    stasis::platform::removeUpdateFiles();
    // Qt 在高分屏上靠字体里的微调程序（fpgm）对齐小字的横笔，本身不做上下方向的平滑。
    // 小米、鸿蒙这类字体没有微调程序，横笔会粗细不一，改用两个方向都平滑的画法。
    if (QFont font = QApplication::font(); QRawFont::fromFont(font).fontTable("fpgm").isEmpty()) {
        font.setHintingPreference(QFont::PreferNoHinting);
        QApplication::setFont(font);
    }
#endif

    int exitCode = 0;
    {
        stasis::Application stasis;
        exitCode = app.exec();
    }
#ifdef Q_OS_WIN
    stasis::platform::handOverClipboard();
#endif
    if (exitCode != stasis::Application::kRestartExitCode)
        return exitCode;
    // 这时快捷键已经注销，新的进程可以注册同一个。
    stasis::platform::launchNewInstance();
    return 0;
}
