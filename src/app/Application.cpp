#include "app/Application.h"

#include "capture/CaptureSession.h"
#include "platform/GlobalHotkey.h"
#include "platform/ScreenCapture.h"
#include "platform/WindowDetection.h"
#include "platform/Windowing.h"
#include "ui/Alerts.h"

#include <QAction>
#include <QApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QMessageBox>
#include <QPushButton>

namespace stasis {

namespace {

// macOS 上 Qt 的 MetaModifier 对应 Control 键，这里是 ⌃⌥A。
const QKeySequence kDefaultCaptureShortcut(Qt::MetaModifier | Qt::AltModifier | Qt::Key_A);

} // namespace

Application::Application(QObject *parent)
    : QObject(parent)
    , m_hotkey(new platform::GlobalHotkey(this))
{
    connect(m_hotkey, &platform::GlobalHotkey::activated, this, &Application::startCapture);
    const bool hotkeyRegistered = m_hotkey->setShortcut(kDefaultCaptureShortcut);

    QAction *captureAction = m_menu.addAction(tr("截图"), this, &Application::startCapture);
    // 只用来在菜单里显示全局快捷键，按键由 GlobalHotkey 处理。
    captureAction->setShortcut(m_hotkey->shortcut());
    captureAction->setShortcutContext(Qt::WidgetShortcut);
    // 已经有权限时不显示。
    QAction *elementAccessAction =
        m_menu.addAction(tr("允许识别窗口里的元素…"), qApp, [] { platform::requestElementAccess(); });
    connect(&m_menu, &QMenu::aboutToShow, elementAccessAction,
            [elementAccessAction] { elementAccessAction->setVisible(!platform::hasElementAccess()); });
    m_menu.addSeparator();
    m_menu.addAction(tr("重启 Stasis"), qApp, [] { QApplication::exit(kRestartExitCode); });
    m_menu.addAction(tr("退出 Stasis"), qApp, &QApplication::quit);

    QIcon trayIcon(QStringLiteral(":/icons/tray.svg"));
    trayIcon.setIsMask(true);
    m_trayIcon.setIcon(trayIcon);
    m_trayIcon.setToolTip(QStringLiteral("Stasis"));
    m_trayIcon.setContextMenu(&m_menu);
    m_trayIcon.show();

    if (!hotkeyRegistered) {
        showWarning(tr("快捷键不可用"),
                    tr("截图快捷键 %1 已被其他程序占用。可以点菜单栏里的 Stasis 图标开始截图。")
                        .arg(kDefaultCaptureShortcut.toString(QKeySequence::NativeText)));
    }
}

Application::~Application() = default;

void Application::startCapture()
{
    if (m_capturing)
        return;
    if (!platform::hasScreenCaptureAccess()) {
        showPermissionHelp();
        return;
    }

    m_capturing = true;
    platform::captureScreens(QGuiApplication::screens(), [this](platform::ScreenCaptureResult result) {
        if (!result.error.isEmpty()) {
            m_capturing = false;
            showWarning(tr("截图失败"), result.error);
            return;
        }
        m_session = new CaptureSession(result.frames, result.windows, this);
        connect(m_session, &CaptureSession::finished, this, [this] {
            m_session->deleteLater();
            m_session = nullptr;
            m_capturing = false;
        });
        m_session->start();
    });
}

void Application::showPermissionHelp()
{
    platform::activateApp();
    QMessageBox box(QMessageBox::Information, tr("需要录屏权限"), tr("Stasis 需要“录屏与系统录音”权限才能截图。"));
    box.setInformativeText(tr("点“打开系统设置”，在列表里打开 Stasis 的开关，然后按系统提示退出并重新打开 Stasis。"));
    QPushButton *openSettings = box.addButton(tr("打开系统设置"), QMessageBox::AcceptRole);
    box.addButton(tr("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(openSettings);
    box.exec();

    if (box.clickedButton() == openSettings)
        platform::requestScreenCaptureAccess();
    else
        platform::restorePreviousApp();
}

void Application::showWarning(const QString &title, const QString &text)
{
    platform::activateApp();
    ui::showWarning(title, text);
    platform::restorePreviousApp();
}

} // namespace stasis
