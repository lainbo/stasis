#include "support/Fixture.h"
#include "support/Releases.h"
#include "support/VoiceOver.h"

#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTextBlock>

namespace {

QUrl packageUrl(const QString &version)
{
    return "https://github.com/lainbo/stasis/releases/download/v" + version + "/Stasis-" + version + kPackageEnding;
}

// 下载完，并且准备好了。
void finishDownload()
{
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    FakeInstaller::finish();
}

} // namespace

// 在线更新。
class UpdateTest : public Fixture {
    Q_OBJECT

private slots:
    void latestVersionIsReported_data();
    void latestVersionIsReported();
    void newVersionIsOffered();
    void failedCheckIsExplained_data();
    void failedCheckIsExplained();
    void updatesAreCheckedDaily();
    void updatesAreInstalledAutomatically();
    void manualCheckDoesNotRestartByItself();
    void updateCanBeRequestedWhileDownloading();
    void automaticInstallWaitsUntilUnused();
    void downloadedUpdateCanWaitForUser();
    void downloadedUpdateIsKept();
    void newerVersionReplacesDownloadedOne();
    void withdrawnVersionIsNotInstalled();
    void updateInstallsLatestVersion_data();
    void updateInstallsLatestVersion();
    void updateIsInstalledWhenCheckFails();
    void automaticInstallUsesLatestVersion();
    void olderVersionIsDroppedWhenLatestIsNotReady();
    void automaticUpdatesCanBeTurnedOff();
    void voiceOverCanTurnAutomaticUpdatesOff();
    void failedAutomaticUpdateIsExplained();
    void updateIsInstalledAutomaticallyOnce();
    void updateCanBeInstalled();
    void updateButtonFollowsStage();
    void progressIsDrawn();
    void failedUpdateIsExplained_data();
    void failedUpdateIsExplained();
    void updateWaitsForCapture();
    void longReleaseNotesCanBeScrolled();
    void releaseNotesListsStayNearText();

private:
    // 打开设置窗口里的“更新”。
    void openUpdates() { openSettingsPage("更新"); }
    // “更新”里的一个控件，例如 updateControl<QLabel>("status")。没有显示时为空。
    template <typename T> T *updateControl(const QString &name = {}) const;
    // “更新”里名字是 name 的一行文字，没有显示时为空。
    QString updateText(const QString &name) const;
    QString updateStatus() const { return updateText("status"); }
    // 按钮下面说明更新会有什么影响的文字。
    QString updateEffect() const { return updateText("effect"); }
    QString updateProblem() const { return updateText("problem"); }
    // 自动下载有没有勾选，自动安装有没有勾选、能不能改。
    QList<bool> options() const;
    // 设置窗口里有没有显示着 text 这一行文字。
    bool showsText(const QString &text) const;
    // “更新”里显示不全的文字。
    QStringList clippedUpdateTexts() const;
    void clickUpdateOption(const QString &name) const;
    // 打开“更新”，关掉自动下载。
    void turnOffAutomaticUpdates();
    // 关掉自动下载并找到新版本，可以开始更新。
    void offerUpdate();
    // 点更新的按钮，上面写着 button，这时最新的版本是 version。
    void clickUpdate(const QString &button, const QString &version = "0.2.0") const;
    // 每小时看一次要不要检查更新。
    void passHour() const { QMetaObject::invokeMethod(m_updater->findChild<QTimer *>("check"), "timeout"); }
    // 过了几分钟，看一次是不是没有在用 Stasis。
    void passIdleTime() const { QMetaObject::invokeMethod(m_updater->findChild<QTimer *>("idle"), "timeout"); }
};

template <typename T> T *UpdateTest::updateControl(const QString &name) const
{
    const auto *page = m_settings->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly)->currentWidget();
    for (T *control : page->findChildren<T *>(name)) {
        if (control->isVisible())
            return control;
    }
    return nullptr;
}

QStringList UpdateTest::clippedUpdateTexts() const
{
    // 刚换过文字时，布局还没有调整。
    QCoreApplication::sendPostedEvents();
    QStringList clipped;
    for (const auto *label : m_settings->findChildren<QLabel *>()) {
        if (label->isVisible()
            && (label->wordWrap() ? label->heightForWidth(label->width()) > label->height()
                                  : label->sizeHint().width() > label->width()))
            clipped.append(label->text());
    }
    return clipped;
}

QString UpdateTest::updateText(const QString &name) const
{
    const auto *label = updateControl<QLabel>(name);
    return label ? label->text() : QString();
}

bool UpdateTest::showsText(const QString &text) const
{
    return std::ranges::any_of(m_settings->findChildren<QLabel *>(),
                               [&](const QLabel *label) { return label->isVisible() && label->text() == text; });
}

QList<bool> UpdateTest::options() const
{
    const QCheckBox *download = settingsOption("自动下载更新");
    const QCheckBox *install = settingsOption("自动安装更新");
    return {download->isChecked(), install->isChecked(), install->isEnabled()};
}

void UpdateTest::clickUpdateOption(const QString &name) const
{
    QCheckBox *option = settingsOption(name);
    QVERIFY2(option, qPrintable("没有显示选项：" + name));
    QTest::mouseClick(option, Qt::LeftButton, {}, QPoint(10, option->height() / 2));
}

void UpdateTest::turnOffAutomaticUpdates()
{
    openUpdates();
    clickUpdateOption("自动下载更新");
}

void UpdateTest::offerUpdate()
{
    turnOffAutomaticUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
}

void UpdateTest::clickUpdate(const QString &button, const QString &version) const
{
    clickPushButton(m_settings.get(), button);
    QCOMPARE(updateStatus(), "正在检查…");
    FakeHttpRequest::answer(latestRelease(version));
}

void UpdateTest::latestVersionIsReported_data()
{
    QTest::addColumn<QString>("current");
    QTest::addColumn<platform::HttpResponse>("response");
    QTest::newRow("版本相同") << "0.1.0" << latestRelease("0.1.0");
    QTest::newRow("发布的更旧") << "0.10.0" << latestRelease("0.9.0");
}

void UpdateTest::latestVersionIsReported()
{
    QFETCH(QString, current);
    QFETCH(platform::HttpResponse, response);
    QCoreApplication::setApplicationVersion(current);
    openUpdates();
    QVERIFY(showsText("当前版本 " + current));
    QCOMPARE(updateStatus(), "点“检查更新”，看看有没有新版本");

    clickPushButton(m_settings.get(), "检查更新");
    QCOMPARE(FakeHttpRequest::current->call.url,
             QUrl("https://github.com/lainbo/stasis/releases/latest/download/latest.json"));
    QCOMPARE(updateStatus(), "正在检查…");
    QVERIFY(!updateControl<QPushButton>("check")->isEnabled());
    FakeHttpRequest::answer(response);
    QCOMPARE(updateStatus(), "已经是最新版本");
    QCOMPARE(updateProblem(), "");
    QVERIFY(updateControl<QPushButton>("check")->isEnabled());
    QVERIFY(!updateControl<QPushButton>("update"));
    QVERIFY(!updateControl<QTextEdit>());
    QCOMPARE(m_updater->newVersion(), "");
}

// 启动时自动检查，菜单栏里的菜单和设置里都看得到新版本。
void UpdateTest::newVersionIsOffered()
{
    QCoreApplication::setApplicationVersion("0.9.0");
    turnOffAutomaticUpdates();
    m_settings->close();
    QCOMPARE(m_updater->newVersion(), "");
    FakeHttpRequest::answer(latestRelease("0.10.0", "## 新增\r\n\r\n- 录屏时**菜单栏图标**会变化\r\n- 修复一些问题"));
    // 菜单栏里的菜单用它显示“更新到 0.10.0…”，点了打开设置里的这一页。
    QCOMPARE(m_updater->newVersion(), "0.10.0");
    openSettings();
    m_settings->showUpdates();
    QCOMPARE(m_settings->findChild<QListWidget *>()->currentItem()->text(), "更新");
    QCOMPARE(updateStatus(), "有新版本 0.10.0");
    QCOMPARE(updateControl<QTextEdit>()->toPlainText(), "新增\n录屏时菜单栏图标会变化\n修复一些问题");
    QVERIFY(updateControl<QPushButton>("update"));

    // 已经打开的设置窗口也会更新。
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.11.0"));
    QCOMPARE(updateStatus(), "有新版本 0.11.0");
    QVERIFY(!updateControl<QTextEdit>());
}

void UpdateTest::failedCheckIsExplained_data()
{
    QTest::addColumn<platform::HttpResponse>("response");
    QTest::addColumn<QString>("problem");
    QTest::newRow("没有联网") << platform::HttpResponse{.error = "似乎已断开与互联网的连接。"}
                              << "检查失败：似乎已断开与互联网的连接。";
    QTest::newRow("服务器出错") << platform::HttpResponse{.status = 503, .body = "Service Unavailable"}
                                << "检查失败：GitHub 返回错误 503，过一会儿再试";
    // 刚发布时，更新清单可能还没有传完。
    QTest::newRow("还没有更新清单") << platform::HttpResponse{.status = 404, .body = "Not Found"}
                                    << "检查失败：GitHub 返回错误 404，过一会儿再试";
    QTest::newRow("还没有安装包") << latestRelease("0.2.0", {}, {})
                                  << "检查失败：0.2.0 的安装包还没有准备好，过一会儿再试";
    QTest::newRow("只有另一个系统的安装包")
        << latestRelease("0.2.0", {}, {kForeignPlatform}) << "检查失败：0.2.0 的安装包还没有准备好，过一会儿再试";
}

void UpdateTest::failedCheckIsExplained()
{
    QFETCH(platform::HttpResponse, response);
    QFETCH(QString, problem);
    // 自动检查失败时不提示。
    FakeHttpRequest::answer(response);
    openUpdates();
    QCOMPARE(updateStatus(), "点“检查更新”，看看有没有新版本");
    QCOMPARE(updateProblem(), "");

    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(response);
    QCOMPARE(updateProblem(), problem);
    QVERIFY(!updateControl<QPushButton>("update"));
    QCOMPARE(clippedUpdateTexts(), QStringList());
    // 再试一次时，上次的问题收起。
    clickPushButton(m_settings.get(), "检查更新");
    QCOMPARE(updateProblem(), "");
    FakeHttpRequest::answer(latestRelease("0.1.0"));
    QCOMPARE(updateStatus(), "已经是最新版本");
}

void UpdateTest::updatesAreCheckedDaily()
{
    turnOffAutomaticUpdates();
    // 启动时还没有连上网，之后接着试。
    FakeHttpRequest::answer({.error = "没有网络"});
    passHour();
    QVERIFY(FakeHttpRequest::current);
    // 更新清单还没有传完时也一样。
    FakeHttpRequest::answer({.status = 404, .body = "Not Found"});
    passHour();
    QVERIFY(FakeHttpRequest::current);
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(m_updater->newVersion(), "0.2.0");
    // 检查过了，当天不再检查。
    passHour();
    QVERIFY(!FakeHttpRequest::current);

    // 用户正在检查时不打断他。
    m_updater = std::make_unique<update::Updater>();
    openUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    const FakeHttpRequest *request = FakeHttpRequest::current;
    passHour();
    QCOMPARE(FakeHttpRequest::current, request);
}

// 不用打开设置，也不用点按钮。
void UpdateTest::updatesAreInstalledAutomatically()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.2.0"));
    openUpdates();
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QVERIFY(updateControl<QPushButton>("update"));
    QCOMPARE(updateControl<QPushButton>("update")->text(), "立即更新");
    finishDownload();
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    QCOMPARE(updateProblem(), "");
    m_settings->close();
    // 可能刚刚还在用，过几分钟再重新启动。
    QCOMPARE(FakeInstaller::current->installs, 0);
    passIdleTime();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 两个自动开关都开着时，手动点“检查更新”只是检查，没点更新按钮不会擅自重启。
void UpdateTest::manualCheckDoesNotRestartByItself()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    openUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QVERIFY(updateControl<QPushButton>("update"));
    QCOMPARE(updateControl<QPushButton>("update")->text(), "立即更新");
    QCOMPARE(updateEffect(), "下载完自动重启 Stasis，屏幕上的贴图不会保留。");
    QVERIFY(!updateControl<QPushButton>("check")->isEnabled());
    finishDownload();
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    QCOMPARE(FakeInstaller::current->installs, 0);
    QCOMPARE(restart.count(), 0);
}

// 正在自动下载或准备安装时也能直接点按钮，不重下，完成后直接重启。
void UpdateTest::updateCanBeRequestedWhileDownloading()
{
    // 两个自动开关都开着，手动检查后正在下载时点“立即更新”，不重下，下完直接重启。
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    openUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    const FakeHttpRequest *download = FakeHttpRequest::current;
    FakeHttpRequest::receive(kPackage.first(90));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QVERIFY(updateControl<QPushButton>("update"));
    QCOMPARE(updateControl<QPushButton>("update")->text(), "立即更新");
    QCOMPARE(updateEffect(), "下载完自动重启 Stasis，屏幕上的贴图不会保留。");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    QVERIFY(!updateControl<QPushButton>("check")->isEnabled());

    clickPushButton(m_settings.get(), "立即更新");
    QCOMPARE(FakeHttpRequest::current, download);
    QCOMPARE(updateControl<QProgressBar>()->value(), 45);
    QVERIFY(!updateControl<QPushButton>("update"));
    QCOMPARE(updateEffect(), "");
    finishDownload();
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);

    // 已经下完正在准备安装时点“重启以更新”，准备好就马上重启。
    m_updater = std::make_unique<update::Updater>();
    QSignalSpy secondRestart(m_updater.get(), &update::Updater::restartRequested);
    FakeHttpRequest::answer(latestRelease("0.3.0"));
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    const FakeInstaller *installer = FakeInstaller::current;
    openUpdates();
    QCOMPARE(updateStatus(), "正在安装 0.3.0…");
    QVERIFY(updateControl<QPushButton>("update"));
    QCOMPARE(updateControl<QPushButton>("update")->text(), "重启以更新");
    QCOMPARE(updateEffect(), "重启 Stasis 后，屏幕上的贴图不会保留。");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    QVERIFY(!updateControl<QPushButton>("check")->isEnabled());
    clickPushButton(m_settings.get(), "重启以更新");
    QCOMPARE(FakeInstaller::current, installer);
    QVERIFY(!updateControl<QPushButton>("update"));
    FakeInstaller::finish();
    QCOMPARE(installer->installs, 1);
    QCOMPARE(secondRestart.count(), 1);
}

// 重新启动会关掉用户正在用的窗口，所以要等到都不用了。
void UpdateTest::automaticInstallWaitsUntilUnused()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    PinnedImage *pin = pinSelection(plainFrame());
    m_session.reset();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    finishDownload();
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);
    QTest::mouseDClick(pin, Qt::LeftButton, {}, pin->rect().center());

    openSettings();
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);
    m_settings->close();

    m_updater->setCapturing(true);
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);
    m_updater->setCapturing(false);
    QCOMPARE(FakeInstaller::current->installs, 0);
    QCOMPARE(restart.count(), 0);

    // 安装前检查时又开始用了，也接着等。
    passIdleTime();
    openSettings();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(FakeInstaller::current->installs, 0);
    m_settings->close();

    passIdleTime();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 只自动下载时，什么时候安装由用户决定。
void UpdateTest::downloadedUpdateCanWaitForUser()
{
    // 两个自动开关都开着，手动检查后正在下载时点“立即更新”，不重下，下完直接重启。
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    openUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    finishDownload();
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    m_settings->close();
    passIdleTime();
    QCOMPARE(FakeInstaller::current->installs, 0);

    // 不用再下载一次，马上就能安装。
    openUpdates();
    clickUpdate("重启以更新");
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 下载好以后再检查，没有更新的版本就不用再下载一次。
void UpdateTest::downloadedUpdateIsKept()
{
    openUpdates();
    clickUpdateOption("自动安装更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    // 第一次下载中断，所以一小时后会再检查。
    FakeHttpRequest::answer({.error = "网络连接已中断。"});
    clickUpdateOption("自动下载更新");
    clickUpdateOption("自动下载更新");
    finishDownload();
    const FakeInstaller *installer = FakeInstaller::current;
    passHour();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    clickPushButton(m_settings.get(), "检查更新");
    QCOMPARE(updateStatus(), "正在检查…");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    QCOMPARE(updateProblem(), "");

    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer({.error = "没有网络"});
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    QCOMPARE(updateProblem(), "检查失败：没有网络");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer({.status = 404, .body = "Not Found"});
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    QCOMPARE(updateProblem(), "检查失败：GitHub 返回错误 404，过一会儿再试");
    // 查不到最新的版本时，下载好的仍然可以安装。
    clickPushButton(m_settings.get(), "重启以更新");
    FakeHttpRequest::answer({.error = "没有网络"});
    QCOMPARE(FakeInstaller::current, installer);
    QCOMPARE(installer->installs, 1);
}

// 下载好的还没有安装，又发布了更新的版本。直接换成更新的，不用先装旧的。
void UpdateTest::newerVersionReplacesDownloadedOne()
{
    openUpdates();
    clickUpdateOption("自动安装更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    // 第一次下载中断，所以一小时后会再检查。
    FakeHttpRequest::answer({.error = "网络连接已中断。"});
    clickUpdateOption("自动下载更新");
    clickUpdateOption("自动下载更新");
    finishDownload();
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    passHour();
    QVERIFY(FakeHttpRequest::current);
    // 自动检查时照样可以安装下载好的。
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    FakeHttpRequest::answer(latestRelease("0.3.0"));
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.3.0"));
    finishDownload();
    QCOMPARE(updateStatus(), "0.3.0 已准备好，重启 Stasis 就能用上");
    clickUpdate("重启以更新", "0.3.0");
    QCOMPARE(FakeInstaller::current->version, "0.3.0");
    QCOMPARE(FakeInstaller::current->installs, 1);
}

// 下载好的版本有问题，作者把它撤回了。
void UpdateTest::withdrawnVersionIsNotInstalled()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    m_session.reset();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    finishDownload();
    openUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.1.0"));
    QCOMPARE(updateStatus(), "已经是最新版本");
    QVERIFY(!updateControl<QPushButton>("update"));
    m_settings->close();
    passIdleTime();
    QCOMPARE(restart.count(), 0);
    QVERIFY(!FakeInstaller::current);

    // 点了更新才发现已经撤回。之后找到的版本不会马上安装，用户没有要求过。
    openUpdates();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    finishDownload();
    clickUpdate("重启以更新", "0.1.0");
    QCOMPARE(updateStatus(), "已经是最新版本");
    QVERIFY(!FakeInstaller::current);
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.3.0"));
    finishDownload();
    QCOMPARE(updateStatus(), "0.3.0 已准备好，重启 Stasis 就能用上");
    QCOMPARE(restart.count(), 0);
}

void UpdateTest::updateInstallsLatestVersion_data()
{
    QTest::addColumn<bool>("downloaded");
    QTest::newRow("已经下载好旧的") << true;
    QTest::newRow("还没有下载") << false;
}

// 找到新版本以后又发布了更新的。点更新时直接装最新的，不用更新两次。
void UpdateTest::updateInstallsLatestVersion()
{
    QFETCH(bool, downloaded);
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    openUpdates();
    clickUpdateOption(downloaded ? "自动安装更新" : "自动下载更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    if (downloaded)
        finishDownload();
    clickUpdate(downloaded ? "重启以更新" : "立即更新", "0.3.0");
    QCOMPARE(updateStatus(), "正在下载 0.3.0…");
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.3.0"));
    QCOMPARE(restart.count(), 0);
    finishDownload();
    QCOMPARE(FakeInstaller::current->version, "0.3.0");
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 查不到最新的版本时，仍然能下载和安装已经找到的版本。
void UpdateTest::updateIsInstalledWhenCheckFails()
{
    offerUpdate();
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    clickPushButton(m_settings.get(), "立即更新");
    FakeHttpRequest::answer({.status = 503, .body = "Service Unavailable"});
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QCOMPARE(updateProblem(), "");
    finishDownload();
    QCOMPARE(FakeInstaller::current->version, "0.2.0");
    QCOMPARE(restart.count(), 1);
}

// 下载好以后可能等了很久才有机会自动安装，这时也只装最新的。
void UpdateTest::automaticInstallUsesLatestVersion()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    m_session.reset();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    finishDownload();
    // 不知道是不是最新的，过几分钟再查。
    passIdleTime();
    FakeHttpRequest::answer({.error = "没有网络"});
    QCOMPARE(FakeInstaller::current->installs, 0);
    passIdleTime();
    FakeHttpRequest::answer(latestRelease("0.3.0"));
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.3.0"));
    finishDownload();
    QCOMPARE(restart.count(), 0);
    passIdleTime();
    FakeHttpRequest::answer(latestRelease("0.3.0"));
    QCOMPARE(FakeInstaller::current->version, "0.3.0");
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 已经发布了更新的版本，但是这个系统的安装包还没有传完。等它传完，不先装旧的。
void UpdateTest::olderVersionIsDroppedWhenLatestIsNotReady()
{
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    m_session.reset();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    finishDownload();
    passIdleTime();
    FakeHttpRequest::answer(latestRelease("0.3.0", {}, {kForeignPlatform}));
    QVERIFY(!FakeInstaller::current);
    QCOMPARE(m_updater->newVersion(), "");
    passIdleTime();
    QVERIFY(!FakeHttpRequest::current);

    openUpdates();
    QCOMPARE(updateStatus(), "点“检查更新”，看看有没有新版本");
    QCOMPARE(updateProblem(), "");
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    finishDownload();
    clickPushButton(m_settings.get(), "重启以更新");
    FakeHttpRequest::answer(latestRelease("0.3.0", {}, {kForeignPlatform}));
    QCOMPARE(updateProblem(), "检查失败：0.3.0 的安装包还没有准备好，过一会儿再试");
    QVERIFY(!updateControl<QPushButton>("update"));
    QVERIFY(!FakeInstaller::current);
    QCOMPARE(restart.count(), 0);
}

// 没有下载就没有东西可以安装，所以自动安装跟着自动下载关掉。
void UpdateTest::automaticUpdatesCanBeTurnedOff()
{
    openUpdates();
    QCOMPARE(options(), QList<bool>({true, true, true}));
    clickUpdateOption("自动下载更新");
    QCOMPARE(options(), QList<bool>({false, false, false}));
    openUpdates();
    QCOMPARE(options(), QList<bool>({false, false, false}));
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(clippedUpdateTexts(), QStringList());

    // 重新打开时，自动安装回到原来的选择，已经找到的新版本马上开始下载。
    clickUpdateOption("自动下载更新");
    QCOMPARE(options(), QList<bool>({true, true, true}));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    // 下载到一半关掉，不再继续。
    clickUpdateOption("自动下载更新");
    QVERIFY(!FakeHttpRequest::current);
    QCOMPARE(updateStatus(), "有新版本 0.2.0");

    // 用户自己点的下载不受影响。
    clickUpdate("立即更新");
    clickUpdateOption("自动下载更新");
    clickUpdateOption("自动安装更新");
    clickUpdateOption("自动下载更新");
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    clickUpdateOption("自动下载更新");
    QCOMPARE(options(), QList<bool>({true, false, true}));
    openUpdates();
    QCOMPARE(options(), QList<bool>({true, false, true}));
}

// 旁白切换选项时不经过鼠标点击，也要马上生效。
void UpdateTest::voiceOverCanTurnAutomaticUpdatesOff()
{
    openUpdates();
    toggleByVoiceOver(settingsOption("自动下载更新"));
    QCOMPARE(options(), QList<bool>({false, false, false}));
    openUpdates();
    QCOMPARE(options(), QList<bool>({false, false, false}));
    // 自动安装回到原来的选择。
    toggleByVoiceOver(settingsOption("自动下载更新"));
    QCOMPARE(options(), QList<bool>({true, true, true}));
    toggleByVoiceOver(settingsOption("自动安装更新"));
    openUpdates();
    QCOMPARE(options(), QList<bool>({true, false, true}));
}

void UpdateTest::failedAutomaticUpdateIsExplained()
{
    FakeInstaller::obstacle = "没有权限";
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    openUpdates();
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(updateProblem(), "没有权限");
    QVERIFY(updateControl<QPushButton>("update"));

    // 下载中断时，一小时后再试，不用等到第二天。
    FakeInstaller::obstacle.clear();
    clickPushButton(m_settings.get(), "检查更新");
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    FakeHttpRequest::answer({.error = "网络连接已中断。"});
    QCOMPARE(updateProblem(), "下载失败：网络连接已中断。");
    // 再打开设置时仍然写着原因，不会马上重新下载。
    openUpdates();
    QCOMPARE(updateProblem(), "下载失败：网络连接已中断。");
    QVERIFY(!FakeHttpRequest::current);
    passHour();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.2.0"));
    QCOMPARE(updateProblem(), "");
}

// Windows 的安装包没有装好时会重新打开旧版本，不能一次又一次地自动安装和重新启动。
void UpdateTest::updateIsInstalledAutomaticallyOnce()
{
    m_session.reset();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    finishDownload();
    passIdleTime();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(FakeInstaller::current->installs, 1);

    m_updater = std::make_unique<update::Updater>();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QVERIFY(!FakeHttpRequest::current);
    openUpdates();
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(updateProblem(), "已经安装过 0.2.0，但现在运行的还是旧版本，请再试一次");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    clickUpdate("立即更新");
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.2.0"));

    // 更新的版本照常自动安装。
    m_updater = std::make_unique<update::Updater>();
    FakeHttpRequest::answer(latestRelease("0.3.0"));
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.3.0"));
}

void UpdateTest::updateCanBeInstalled()
{
    offerUpdate();
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    clickUpdate("立即更新");
    QCOMPARE(FakeHttpRequest::current->call.url, packageUrl("0.2.0"));
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QVERIFY(!updateControl<QPushButton>("update"));
    QVERIFY(!updateControl<QPushButton>("check")->isEnabled());
    QCOMPARE(updateControl<QProgressBar>()->value(), 0);
    FakeHttpRequest::receive(kPackage.first(90));
    QCOMPARE(updateControl<QProgressBar>()->value(), 45);
    // 关掉设置窗口，下载继续，再打开时还看得到进度。
    openUpdates();
    QCOMPARE(updateControl<QProgressBar>()->value(), 45);

    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    QCOMPARE(updateStatus(), "正在安装 0.2.0…");
    QVERIFY(!updateControl<QProgressBar>());
    QFile package(FakeInstaller::current->package);
    QVERIFY(package.open(QIODevice::ReadOnly));
    QCOMPARE(package.readAll(), kPackage);
    QCOMPARE(FakeInstaller::current->sha256, QCryptographicHash::hash(kPackage, QCryptographicHash::Sha256));
    QCOMPARE(FakeInstaller::current->version, "0.2.0");
    QCOMPARE(restart.count(), 0);
    FakeInstaller::finish();
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 还没有下载和只差重启时，按钮和说明不一样，不用点就知道会发生什么。
void UpdateTest::updateButtonFollowsStage()
{
    offerUpdate();
    QCOMPARE(updateControl<QPushButton>("update")->text(), "立即更新");
    QCOMPARE(updateEffect(), "下载完自动重启 Stasis，屏幕上的贴图不会保留。");
    QVERIFY(showsText("几分钟没有截图，Stasis 的窗口和贴图也都关着时，自动安装并重启 Stasis。"));
    QCOMPARE(clippedUpdateTexts(), QStringList());

    clickUpdateOption("自动下载更新");
    QCOMPARE(updateStatus(), "正在下载 0.2.0…");
    QVERIFY(updateControl<QPushButton>("update"));
    QCOMPARE(updateControl<QPushButton>("update")->text(), "立即更新");
    QCOMPARE(updateEffect(), "下载完自动重启 Stasis，屏幕上的贴图不会保留。");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    QCOMPARE(updateStatus(), "正在安装 0.2.0…");
    QVERIFY(updateControl<QPushButton>("update"));
    QCOMPARE(updateControl<QPushButton>("update")->text(), "重启以更新");
    QCOMPARE(updateEffect(), "重启 Stasis 后，屏幕上的贴图不会保留。");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    FakeInstaller::finish();
    QCOMPARE(updateStatus(), "0.2.0 已准备好，重启 Stasis 就能用上");
    QCOMPARE(updateControl<QPushButton>("update")->text(), "重启以更新");
    QCOMPARE(updateEffect(), "重启 Stasis 后，屏幕上的贴图不会保留。");
    QCOMPARE(clippedUpdateTexts(), QStringList());
}

// 长条里蓝色的部分和百分比一致，长条本身不跟着右边的数字变长变短。
void UpdateTest::progressIsDrawn()
{
    openUpdates();
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    int length = 0;
    QImage lastNumber;
    for (int percent = 0; percent <= 100; ++percent) {
        FakeHttpRequest::receive(kPackage.first(2 * percent));
        const auto *bar = updateControl<QProgressBar>();
        const QImage image = m_settings->grab({bar->mapTo(m_settings.get(), QPoint()), bar->size()}).toImage();
        const QColor background = image.pixelColor(0, 0);
        const auto isPainted = [&](int x, int y) { return image.pixelColor(x, y) != background; };
        const int middle = image.height() / 2;
        int end = 0;
        int blue = 0;
        for (; end < image.width() && isPainted(end, middle); ++end) {
            const QColor color = image.pixelColor(end, middle);
            blue += color.blue() - color.red() > 100;
        }
        if (percent == 0)
            length = end;
        QVERIFY(length > image.width() / 2);
        QCOMPARE(end, length);
        QVERIFY2(qAbs(blue - length * percent / 100.0) <= 1,
                 qPrintable(QString("%1% 时，%2 像素里有 %3 像素是蓝色").arg(percent).arg(length).arg(blue)));
        // 右边写着百分比，跟着变。
        QCOMPARE(bar->text(), QString::number(percent) + "%");
        const QImage number = image.copy(length, 0, image.width() - length, image.height());
        QVERIFY(number != lastNumber);
        lastNumber = number;
    }
}

void UpdateTest::failedUpdateIsExplained_data()
{
    QTest::addColumn<QString>("obstacle");
    QTest::addColumn<platform::HttpResponse>("response");
    QTest::addColumn<QString>("prepareProblem");
    QTest::addColumn<QString>("installProblem");
    QTest::addColumn<QString>("problem");
    const platform::HttpResponse complete{.status = 200, .body = kPackage};
    QTest::newRow("不能替换程序") << "没有权限" << platform::HttpResponse() << "" << "" << "没有权限";
    QTest::newRow("下载中断") << "" << platform::HttpResponse{.error = "网络连接已中断。"} << "" << ""
                              << "下载失败：网络连接已中断。";
    QTest::newRow("安装包删掉了") << "" << platform::HttpResponse{.status = 404, .body = "Not Found"} << "" << ""
                                  << "下载失败：GitHub 返回错误 404，过一会儿再试";
    QTest::newRow("内容不对") << "" << platform::HttpResponse{.status = 200, .body = "别的内容"} << "" << ""
                              << "下载失败：收到的内容和发布的安装包不一样，请再试一次";
    QTest::newRow("签名不对") << "" << complete << "签名不一样" << "" << "安装失败：签名不一样";
    QTest::newRow("替换失败") << "" << complete << "" << "磁盘已满" << "安装失败：磁盘已满";
}

// 哪一步失败都说明原因，可以再试一次。
void UpdateTest::failedUpdateIsExplained()
{
    QFETCH(QString, obstacle);
    QFETCH(platform::HttpResponse, response);
    QFETCH(QString, prepareProblem);
    QFETCH(QString, installProblem);
    QFETCH(QString, problem);
    offerUpdate();
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    FakeInstaller::obstacle = obstacle;
    FakeInstaller::error = installProblem;
    clickUpdate("立即更新");
    // 不能替换程序时，不用等下载完就告诉用户。
    QCOMPARE(bool(FakeHttpRequest::current), obstacle.isEmpty());
    if (obstacle.isEmpty())
        FakeHttpRequest::answer(response);
    if (FakeInstaller::current)
        FakeInstaller::finish(prepareProblem);
    QCOMPARE(updateProblem(), problem);
    QCOMPARE(updateStatus(), "有新版本 0.2.0");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    QCOMPARE(restart.count(), 0);
    QVERIFY(!FakeInstaller::current);

    FakeInstaller::obstacle.clear();
    FakeInstaller::error.clear();
    clickUpdate("立即更新");
    QCOMPARE(updateProblem(), "");
    QCOMPARE(updateControl<QProgressBar>()->value(), 0);
    finishDownload();
    QCOMPARE(restart.count(), 1);
}

// 正在截图或录屏时可以下载，结束以后才替换程序和重新启动。
void UpdateTest::updateWaitsForCapture()
{
    offerUpdate();
    QSignalSpy restart(m_updater.get(), &update::Updater::restartRequested);
    clickUpdate("立即更新");
    m_updater->setCapturing(true);
    m_updater->setCapturing(false);
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    m_updater->setCapturing(true);
    FakeInstaller::finish();
    QCOMPARE(updateStatus(), "0.2.0 已准备好，截图或录屏结束后 Stasis 会自动重启");
    QVERIFY(!updateControl<QPushButton>("update"));
    QCOMPARE(updateEffect(), "");
    QCOMPARE(clippedUpdateTexts(), QStringList());
    QCOMPARE(FakeInstaller::current->installs, 0);
    QCOMPARE(restart.count(), 0);
    // 检查时又开始截图，也接着等。
    m_updater->setCapturing(false);
    m_updater->setCapturing(true);
    FakeHttpRequest::answer(latestRelease("0.2.0"));
    QCOMPARE(updateStatus(), "0.2.0 已准备好，截图或录屏结束后 Stasis 会自动重启");
    QCOMPARE(restart.count(), 0);
    // 录屏可能很久，这期间又发布了更新的版本。
    m_updater->setCapturing(false);
    FakeHttpRequest::answer(latestRelease("0.3.0"));
    QCOMPARE(updateStatus(), "正在下载 0.3.0…");
    QCOMPARE(restart.count(), 0);
    finishDownload();
    QCOMPARE(FakeInstaller::current->version, "0.3.0");
    QCOMPARE(FakeInstaller::current->installs, 1);
    QCOMPARE(restart.count(), 1);
}

// 更新说明很长时在里面滚动，窗口不跟着变高，也不用左右滚动。
void UpdateTest::longReleaseNotesCanBeScrolled()
{
    openUpdates();
    const QSize size = m_settings->size();
    FakeHttpRequest::answer(latestRelease("0.2.0",
                                          QString("- 修复一个问题\n").repeated(200)
                                              + "- https://github.com/lainbo/stasis/" + QString(200, 'a')));
    openUpdates();
    QCOMPARE(m_settings->size(), size);
    const auto *notes = updateControl<QTextEdit>();
    QVERIFY(notes->verticalScrollBar()->maximum() > 0);
    QCOMPARE(notes->horizontalScrollBar()->maximum(), 0);
    QVERIFY(m_settings->rect().contains(QRect(notes->mapTo(m_settings.get(), QPoint()), notes->size())));
}

// 更新说明里的列表只比正文稍微靠右，下一级再靠右同样多。
void UpdateTest::releaseNotesListsStayNearText()
{
    openUpdates();
    FakeHttpRequest::answer(latestRelease("0.2.0", "正文\n\n- 一级\n  - 二级\n"));
    const auto *notes = updateControl<QTextEdit>();
    QList<int> lefts;
    for (QTextBlock block = notes->document()->begin(); block.isValid(); block = block.next())
        lefts.append(notes->cursorRect(QTextCursor(block)).left());
    QCOMPARE(lefts.size(), 3);
    const int indent = lefts[1] - lefts[0];
    QVERIFY2(indent >= 15 && indent <= 20, qPrintable(QString::number(indent)));
    QCOMPARE(lefts[2] - lefts[1], indent);
}

static const bool registered = registerTest<UpdateTest>();

#include "UpdateTest.moc"
