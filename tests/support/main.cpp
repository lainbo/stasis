#include "support/Fixture.h"

#include <QApplication>

#ifdef Q_OS_WIN
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
#ifdef Q_OS_WIN
    // 没有窗口的程序会被 Windows 11 当成后台程序降速，这里要求按正常速度运行。
    PROCESS_POWER_THROTTLING_STATE throttling{
        .Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION,
        .ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION,
        .StateMask = 0,
    };
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
#endif
    QApplication app(argc, argv);
    const FakeAppearance appearance;
    QCoreApplication::setOrganizationName("StasisE2E");
    QCoreApplication::setApplicationName("StasisE2E");
    // 第一个参数是测试类的名字，后面的交给 Qt Test，例如只运行其中一个用例。
    QStringList arguments = QCoreApplication::arguments();
    const QString name = arguments.size() > 1 ? arguments.takeAt(1) : QString();
    const TestFactory create = registeredTests().value(name);
    if (!create) {
        qCritical().noquote() << "用法：StasisE2E <测试类> [用例]。测试类有" << registeredTests().keys().join("、");
        return 1;
    }
    return QTest::qExec(create().get(), arguments);
}
