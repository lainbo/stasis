#include "support/Fixture.h"

#include "ui/Language.h"

#include <QFile>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimeZone>
#include <QToolButton>

// 设置里的“备份”：设置存成文件或者存到 WebDAV 服务器，再恢复回来。
class BackupTest : public Fixture {
    Q_OBJECT

private slots:
    void exportedSettingsCanBeRestored();
    void onlyChangedSettingsAreExported();
    void unchangedShortcutsAreExportedAsEmpty();
    void foldersAreExportedPerSystem();
    void unusableSettingsAreIgnored_data();
    void unusableSettingsAreIgnored();
    void wrongFileChangesNothing();
    void restoringCanBeCanceled();
    void exportingMayFail();
    void restoredShortcutsWorkEverywhere();
    void takenShortcutIsReportedAfterRestoring();
    void repeatedShortcutIsReportedAfterRestoring();
    void ownShortcutsAreRestored();
    void captureShortcutsComeFromOtherSystem_data();
    void captureShortcutsComeFromOtherSystem();
    void globalShortcutsStayWithoutOwnBackup();
    void shortcutsStayWithoutAnyBackup();
    void ownFoldersAreRestored();
    void foldersStayWithoutOwnBackup();
    void restoringTrimsScreenshotHistory();
    void backupIsKeptInOwnFolder();
    void addressIsCompleted_data();
    void addressIsCompleted();
    void backupKeepsOtherSystem_data();
    void backupKeepsOtherSystem();
    void wrongServerFileIsReplaced();
    void failedDownloadStopsBackup();
    void serverBackupCanBeRestored();
    void backupWithoutTimeIsShown();
    void savedServerOpensWithPage();
    void serverCanBeDisconnected();
    void serverProblemsAreExplained_data();
    void serverProblemsAreExplained();
    void backupProblemsAreExplained_data();
    void backupProblemsAreExplained();
    void passwordCanBeShown();
    void passwordMayNotBeSaved();
    void wrongServerFileChangesNothing();

private:
    void openBackups() { openSettingsPage("备份"); }
    // 换回没有选过保存文件夹的样子。每个用例开始时都选好了。
    static void forgetFolders();
    // 设置里显示的文件夹，name 是 imageDirectory 或 recordingDirectory。
    QString shownFolder(const QString &page, const QString &name);
    // 点“导出…”，存进 m_file。
    void exportSettings();
    // 点“导入…”，选 m_file，再在随后的提示里点 choice。返回提示里的文字。
    QString importSettings(const QString &choice = "恢复");
    // 写成备份文件 m_file。systems 是每个系统自己的设置，用系统的名字查。
    void writeBackup(const QJsonObject &settings, const QJsonObject &systems = {}) const;
    // m_file 的全部内容。
    QJsonObject exportedSettings() const;
    // 填好帐户，点“连接”。
    void connectTo(const QString &address, const QString &password = "应用密码");
    // 连上服务器，里面有没有备份。
    void connectWith(bool hasBackup);
    // 打开着的一页里显示着的文字。
    bool shows(const QString &text) const;
    // 恢复服务器上的备份的按钮。
    QPushButton *restoreButton() const;
    // 显示着的问题，没有时为空。
    QString problem() const;
    // 服务器列出的文件夹里的内容。
    static platform::HttpResponse listing(const QString &files);

    const QString m_file = m_dataDir.filePath("导出的设置.json");
};

const QString kThisSystem = QSysInfo::productType();
#ifdef Q_OS_WIN
const QString kOtherSystem = "macos";
const QString kBorrowed = "备份里还没有 Windows 的快捷键。全局快捷键没有变，截图时用的快捷键沿用了 Mac 的。";
#else
const QString kOtherSystem = "windows";
const QString kBorrowed = "备份里还没有 Mac 的快捷键。全局快捷键没有变，截图时用的快捷键沿用了 Windows 的。";
#endif
const QString kFolder = "https://dav.example.com/dav/Stasis/";
const QString kBackup = R"(<D:response><D:href>/dav/Stasis/stasis-settings.json</D:href><D:propstat><D:prop>
    <D:getlastmodified>Sat, 02 Jan 2027 01:30:15 GMT</D:getlastmodified></D:prop></D:propstat></D:response>)";
// 服务器没有给时间。
const QString kBackupWithoutTime = R"(<D:response><D:href>/dav/Stasis/stasis-settings.json</D:href><D:propstat>
    <D:prop/></D:propstat></D:response>)";

void BackupTest::forgetFolders()
{
    for (const char *key : {"output/imageDirectory", "recording/directory"})
        QSettings().remove(key);
}

QString BackupTest::shownFolder(const QString &page, const QString &name)
{
    openSettingsPage(page);
    return QDir::fromNativeSeparators(m_settings->findChild<QLabel *>(name)->toolTip());
}

void BackupTest::exportSettings()
{
    // 已经有这个文件时，对话框会再问要不要替换。
    QFile::remove(m_file);
    answerDialogs({[this](QDialog *dialog) {
        auto *files = qobject_cast<QFileDialog *>(dialog);
        files->setDirectory(m_dataDir.path());
        files->findChild<QLineEdit *>("fileNameEdit")->setText(m_file);
        QMetaObject::invokeMethod(files, "accept");
    }});
    clickPushButton(m_settings.get(), "导出…");
}

QString BackupTest::importSettings(const QString &choice)
{
    QString shown;
    answerDialogs({[this](QDialog *dialog) {
                       dialog->findChild<QLineEdit *>("fileNameEdit")->setText(m_file);
                       QMetaObject::invokeMethod(dialog, "accept");
                   },
                   answerMessage(choice, &shown)});
    clickPushButton(m_settings.get(), "导入…");
    // 恢复以后窗口按新的设置重建。
    QCoreApplication::processEvents();
    return shown;
}

void BackupTest::writeBackup(const QJsonObject &settings, const QJsonObject &systems) const
{
    QFile file(m_file);
    QVERIFY(file.open(QFile::WriteOnly));
    file.write(QJsonDocument(QJsonObject{{"stasisSettings", settings}, {"systemSettings", systems}}).toJson());
}

QJsonObject BackupTest::exportedSettings() const
{
    QFile file(m_file);
    return file.open(QFile::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

void BackupTest::connectTo(const QString &address, const QString &password)
{
    openBackups();
    for (const auto &[name, text] :
         {std::pair("address", address), std::pair("user", QString("小明")), std::pair("password", password)}) {
        auto *field = m_settings->findChild<QLineEdit *>(name);
        QTest::mouseClick(field, Qt::LeftButton);
        field->selectAll();
        typeText(text);
    }
    clickPushButton(m_settings.get(), "连接");
}

void BackupTest::connectWith(bool hasBackup)
{
    connectTo("https://dav.example.com/dav");
    FakeHttpRequest::answer(listing(hasBackup ? kBackup : QString()));
}

QPushButton *BackupTest::restoreButton() const
{
    for (QPushButton *button : m_settings->findChildren<QPushButton *>()) {
        if (button->text() == "恢复…")
            return button;
    }
    return nullptr;
}

platform::HttpResponse BackupTest::listing(const QString &files)
{
    // 用户自己也可能往里面放文件。
    const QString folder = R"(<?xml version="1.0" encoding="utf-8"?><D:multistatus xmlns:D="DAV:">
        <D:response><D:href>/dav/Stasis/</D:href><D:propstat><D:prop>
        <D:getlastmodified>Fri, 01 Jan 2027 00:00:00 GMT</D:getlastmodified></D:prop></D:propstat></D:response>
        <D:response><D:href>/dav/Stasis/%E6%88%91%E7%9A%84.json</D:href><D:propstat><D:prop>
        <D:getlastmodified>Fri, 01 Jan 2027 00:00:00 GMT</D:getlastmodified></D:prop></D:propstat></D:response>)";
    return {.status = 207, .body = (folder + files + "</D:multistatus>").toUtf8()};
}

bool BackupTest::shows(const QString &text) const
{
    // 新加进来的内容要等布局以后才显示。
    QCoreApplication::processEvents();
    return std::ranges::any_of(m_settings->findChildren<QLabel *>(),
                               [&](const QLabel *label) { return label->isVisible() && label->text() == text; });
}

QString BackupTest::problem() const
{
    for (const QLabel *label : m_settings->findChildren<QLabel *>("problem")) {
        if (label->isVisible())
            return label->text();
    }
    return {};
}

// 改过的设置导出以后，在别处改乱了也能找回来。导出时没有改过的回到默认。
void BackupTest::exportedSettingsCanBeRestored()
{
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    colorButtons()[2]->click();
    const QString color = QSettings().value("annotation/arrow/color").toString();
    openShortcuts();
    changeShortcut("箭头", Qt::Key_J);
    chooseAppearance("深色");
    openBackups();
    exportSettings();

    chooseAppearance("浅色");
    chooseOption("截图", "WebP");
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    colorButtons()[0]->click();
    QVERIFY(QSettings().value("annotation/arrow/color").toString() != color);
    ui::setLanguage("en");
    openSettingsPage("Backup");
    answerDialogs({[this](QDialog *dialog) {
                       dialog->findChild<QLineEdit *>("fileNameEdit")->setText(m_file);
                       QMetaObject::invokeMethod(dialog, "accept");
                   },
                   [this](QDialog *dialog) { clickPushButton(dialog, "Restore"); }});
    clickPushButton(m_settings.get(), "Import…");
    QCoreApplication::processEvents();

    // 开着的窗口马上变成备份里的语言和外观，还停在这一页。
    QCOMPARE(m_settings->findChild<QListWidget *>()->currentItem()->text(), "备份");
    QVERIFY(shows("已换成备份里的设置"));
    QCOMPARE(QGuiApplication::styleHints()->colorScheme(), Qt::ColorScheme::Dark);
    openSettingsPage("截图");
    QCOMPARE(chosenOption(), "PNG");
    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_J);
    QCOMPARE(openedTool(), "箭头");
    QCOMPARE(QSettings().value("annotation/arrow/color").toString(), color);
}

// 文件里只有用户改过的设置，没有只和这台电脑有关的，也没有已经下线的。
void BackupTest::onlyChangedSettingsAreExported()
{
    QSettings().clear();
    ui::applySavedLanguage();
    QSettings().setValue("language", "zh-Hans");
    ui::applySavedLanguage();
    // 以前的版本有、现在没有的设置。
    QSettings().setValue("name", "旧的设置");
    QSettings().setValue("shortcuts/removedFeature", "K");
    QSettings().setValue("output/lastSaveDirectory", m_dataDir.path());
    QSettings().setValue("update/installedVersion", "0.1.0");
    connectWith(false);
    chooseOption("截图", "AVIF");
    QTest::mouseClick(settingsOption("复制时也保存一份"), Qt::LeftButton, {}, {10, 10});
    openShortcuts();
    startChanging("长截图");
    clickPushButton(m_settings.get(), "清除");
    openSettingsPage("智能打码");
    clickPushButton(m_settings.get(), "删除");
    openBackups();
    exportSettings();
    // 快捷键放在这个系统自己的一组里，其他的几个系统共用。
    const QJsonObject shared{{"language", "zh-Hans"},
                             {"output/imageFormat", "avif"},
                             {"output/savesCopies", true},
                             {"smartMosaic/rules", QJsonArray()}};
    const QJsonObject own{{"shortcuts/longCapture", ""}};
    QCOMPARE(exportedSettings(),
             (QJsonObject{{"stasisSettings", shared}, {"systemSettings", QJsonObject{{kThisSystem, own}}}}));
}

// 没有改过快捷键时也写出这一组，恢复时才知道是默认的。
void BackupTest::unchangedShortcutsAreExportedAsEmpty()
{
    forgetFolders();
    openBackups();
    exportSettings();
    QCOMPARE(exportedSettings()["systemSettings"], (QJsonObject{{kThisSystem, QJsonObject()}}));
    openShortcuts();
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("箭头", Qt::Key_J);
    openBackups();
    importSettings();
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    openShortcuts();
    QCOMPARE(shownShortcut("箭头"), "1");
}

// 保存文件夹和快捷键一样，放在这个系统自己的一组里。
void BackupTest::foldersAreExportedPerSystem()
{
    openBackups();
    exportSettings();
    const QJsonObject folders{{"output/imageDirectory", m_imageDir}, {"recording/directory", m_recordingDir}};
    QCOMPARE(exportedSettings()["systemSettings"], (QJsonObject{{kThisSystem, folders}}));
    for (const QString &key : folders.keys())
        QVERIFY(!exportedSettings()["stasisSettings"].toObject().contains(key));
}

void BackupTest::unusableSettingsAreIgnored_data()
{
    QTest::addColumn<QString>("key");
    QTest::addColumn<QJsonValue>("value");
    QTest::newRow("已经下线的设置") << "name" << QJsonValue("旧的设置");
    QTest::newRow("已经下线的功能的快捷键") << "shortcuts/removedFeature" << QJsonValue("K");
    QTest::newRow("已经不支持的格式") << "output/imageFormat" << QJsonValue("heic");
    QTest::newRow("没有这种样式") << "appearance/panelTheme" << QJsonValue(7);
    QTest::newRow("没有这种外观") << "appearance/colorScheme" << QJsonValue(-1);
    QTest::newRow("没有这种倒数时间") << "delayedCapture/seconds" << QJsonValue(4);
    QTest::newRow("保留太多天") << "archive/days" << QJsonValue(100000);
    QTest::newRow("保留太多张") << "archive/limit" << QJsonValue(0);
    QTest::newRow("保留太多张接着改的") << "history/limit" << QJsonValue(1000);
    QTest::newRow("类型不对") << "output/savesCopies" << QJsonValue("yes");
    QTest::newRow("这台电脑上没有的文件夹") << "output/imageDirectory" << QJsonValue("/没有这个文件夹");
    QTest::newRow("只和那台电脑有关") << "update/installedVersion" << QJsonValue("9.9.9");
}

// 备份里现在用不了的设置不会存下来，其他的照常恢复。
void BackupTest::unusableSettingsAreIgnored()
{
    QFETCH(QString, key);
    QFETCH(QJsonValue, value);
    writeBackup({{key, value}, {"language", "zh-Hans"}, {"output/savesDirectly", true}},
                {{kThisSystem, QJsonObject{{key, value}}}});
    openBackups();
    importSettings();
    QVERIFY(!QSettings().contains(key));
    for (const QString &page : {"通用", "快捷键", "截图"})
        openSettingsPage(page);
    QVERIFY(settingsOption("直接保存，不弹出对话框")->isChecked());
    QCOMPARE(chosenOption(), "PNG");
    openWithSelection();
}

void BackupTest::wrongFileChangesNothing()
{
    QSettings().setValue("output/savesDirectly", true);
    openBackups();
    for (const QByteArray &content :
         {QByteArray("不是 JSON"), QByteArray("[1, 2]"), QByteArray(R"({"settings": {}})")}) {
        QFile file(m_file);
        QVERIFY(file.open(QFile::WriteOnly));
        file.write(content);
        file.close();
        QCOMPARE(importSettings("好"), "读不出里面的设置\n请选用 Stasis 导出的 .json 文件。设置没有变。");
        QVERIFY(QSettings().value("output/savesDirectly").toBool());
    }
}

void BackupTest::restoringCanBeCanceled()
{
    writeBackup({});
    QSettings().setValue("output/savesDirectly", true);
    openBackups();
    QCOMPARE(importSettings("取消"),
             "换成备份里的设置？\n现在的设置会全部换掉，不能撤销。历史截图如果超出备份里设的天数或张数，"
             "多出来的会删除。");
    QVERIFY(QSettings().value("output/savesDirectly").toBool());
    QVERIFY(!shows("已换成备份里的设置"));
    // 没有选文件时什么也不发生。
    answerDialogs({[](QDialog *dialog) { dialog->reject(); }});
    clickPushButton(m_settings.get(), "导入…");
    QFile::remove(m_file);
    answerDialogs({[](QDialog *dialog) { dialog->reject(); }});
    clickPushButton(m_settings.get(), "导出…");
    QVERIFY(!QFile::exists(m_file));
}

// 写不进选的文件夹时说明原因。
void BackupTest::exportingMayFail()
{
    QTemporaryDir locked;
    setWritable(locked.path(), false);
    openBackups();
    QString shown;
    answerDialogs({[&locked](QDialog *dialog) {
                       qobject_cast<QFileDialog *>(dialog)->setDirectory(locked.path());
                       QMetaObject::invokeMethod(dialog, "accept");
                   },
                   answerMessage("好", &shown)});
    clickPushButton(m_settings.get(), "导出…");
    setWritable(locked.path(), true);
    QVERIFY2(shown.startsWith("没能导出设置\n没能写入 "), qPrintable(shown));
}

// 恢复的全局快捷键马上可用，贴图正在用的工具栏也跟着变。
void BackupTest::restoredShortcutsWorkEverywhere()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    writeBackup({{"language", "zh-Hans"}},
                {{kThisSystem, QJsonObject{{"shortcuts/capture", "F5"}, {"shortcuts/arrow", "J"}}}});
    openBackups();
    importSettings();
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F5));
    QVERIFY(shows("已换成备份里的设置"));
    pin->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(pin));
    QTest::keyClick(pin, Qt::Key_J);
    QCOMPARE(openedTool(), "箭头");
}

void BackupTest::takenShortcutIsReportedAfterRestoring()
{
    writeBackup({{"language", "zh-Hans"}}, {{kThisSystem, QJsonObject{{"shortcuts/capture", "F5"}}}});
    takenHotkeys = {QKeySequence(Qt::Key_F5)};
    openBackups();
    importSettings();
    finishFades(m_settings.get());
    QCOMPARE(m_settings->findChild<QListWidget *>()->currentItem()->text(), "快捷键");
    QCOMPARE(shownShortcut("截图"), "F5");
    QCOMPARE(shortcutProblem("截图"), "F5 不能用，可能被其他程序占用了，请换一个");
}

// 历史截图按备份里的天数留着，和在设置里改天数一样。
void BackupTest::restoringTrimsScreenshotHistory()
{
    const qint64 fiveDaysAgo = QDateTime::currentDateTime().addDays(-5).toMSecsSinceEpoch();
    const QString old = QDir(m_archiveDir).filePath(QStringLiteral("%1.png").arg(fiveDaysAgo));
    QVERIFY(QDir().mkpath(m_archiveDir));
    QVERIFY(gradientFrame().image.save(old));
    writeBackup({{"language", "zh-Hans"}, {"archive/days", 3}});
    openBackups();
    importSettings();
    QVERIFY(!QFile::exists(old));
}

// 备份放进自己的文件夹，没有时新建，不会散在用户给的地址里。里面只有一份，每次都换掉它。
void BackupTest::backupIsKeptInOwnFolder()
{
    connectTo("https://dav.example.com/dav");
    QVERIFY(shows("正在连接…"));
    const platform::HttpCall list = FakeHttpRequest::current->call;
    QCOMPARE(list.url, QUrl(kFolder));
    QCOMPARE(list.method, "PROPFIND");
    QCOMPARE(list.depth, "1");
    QCOMPARE(list.user, "小明");
    QCOMPARE(list.password, "应用密码");
    FakeHttpRequest::answer({.status = 404});
    QCOMPARE(FakeHttpRequest::current->call.url, QUrl(kFolder));
    QCOMPARE(FakeHttpRequest::current->call.method, "MKCOL");
    FakeHttpRequest::answer({.status = 201});
    QVERIFY(shows("还没有备份"));
    QVERIFY(!restoreButton()->isEnabled());
    QVERIFY(shows(kFolder));
    // 密码只交给系统保管。
    QCOMPARE(FakePasswords::kept.values(), QStringList{"应用密码"});
    for (const QString &key : QSettings().allKeys())
        QVERIFY(!QSettings().value(key).toString().contains("应用密码"));

    for (const bool isFolderGone : {false, true}) {
        clickPushButton(m_settings.get(), "立即备份");
        QVERIFY(shows("正在备份…"));
        QVERIFY(!shows("已备份"));
        QCOMPARE(FakeHttpRequest::current->call.method, "PROPFIND");
        if (isFolderGone) {
            // 用户可能在别处删掉了文件夹。
            FakeHttpRequest::answer({.status = 404});
            FakeHttpRequest::answer({.status = 201});
        } else {
            FakeHttpRequest::answer(listing({}));
        }
        const platform::HttpCall upload = FakeHttpRequest::current->call;
        QCOMPARE(upload.method, "PUT");
        QCOMPARE(upload.url, QUrl(kFolder + "stasis-settings.json"));
        QCOMPARE(QJsonDocument::fromJson(upload.body)["stasisSettings"]["language"].toString(), "zh-Hans");
        const QDateTime before = QDateTime::currentDateTime();
        FakeHttpRequest::answer({.status = 201});
        QVERIFY(shows("已备份"));
        QVERIFY(!FakeHttpRequest::current);
        QVERIFY(shows("上次备份：" + before.toString("yyyy-MM-dd HH:mm"))
                || shows("上次备份：" + QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm")));
        QVERIFY(restoreButton()->isEnabled());
    }
}

void BackupTest::serverBackupCanBeRestored()
{
    connectTo("https://dav.example.com/dav");
    // 有的服务器写完整的网址。
    FakeHttpRequest::answer(listing(QString(kBackup).replace("/dav/", "https://dav.example.com/dav/")));
    const QDateTime time = QDateTime(QDate(2027, 1, 2), QTime(1, 30, 15), QTimeZone::UTC).toLocalTime();
    QVERIFY(shows("上次备份：" + time.toString("yyyy-MM-dd HH:mm")));

    clickPushButton(m_settings.get(), "恢复…");
    QVERIFY(shows("正在下载备份…"));
    QCOMPARE(FakeHttpRequest::current->call.method, "GET");
    QCOMPARE(FakeHttpRequest::current->call.url, QUrl(kFolder + "stasis-settings.json"));
    QString shown;
    answerDialogs({answerMessage("恢复", &shown)});
    FakeHttpRequest::answer(
        {.status = 200, .body = R"({"stasisSettings": {"language": "zh-Hans", "output/savesDirectly": true}})"});
    QTRY_VERIFY(shows("已换成备份里的设置"));
    QVERIFY(shown.startsWith("换成备份里的设置？"));
    QVERIFY(QSettings().value("output/savesDirectly").toBool());
    // 连接的服务器不在备份里，恢复以后仍然连着。
    FakeHttpRequest::answer(listing(kBackup));
    QVERIFY(restoreButton()->isEnabled());
}

// 服务器没有写备份的时间时，仍然看得出有备份，可以恢复。
void BackupTest::backupWithoutTimeIsShown()
{
    connectTo("https://dav.example.com/dav");
    FakeHttpRequest::answer(listing(kBackupWithoutTime));
    QVERIFY(shows("已有备份"));
    QVERIFY(restoreButton()->isEnabled());
}

// 打开这一页时才连接服务器。
void BackupTest::savedServerOpensWithPage()
{
    connectWith(false);
    openSettings();
    QVERIFY(!FakeHttpRequest::current);
    openBackups();
    QVERIFY(shows(kFolder));
    QCOMPARE(FakeHttpRequest::current->call.password, "应用密码");
    FakeHttpRequest::answer(listing(kBackup));
    QVERIFY(restoreButton()->isEnabled());
    // 换到别的页再回来，不用重新连接。
    auto *menu = m_settings->findChild<QListWidget *>();
    const int page = menu->currentRow();
    menu->setCurrentRow(0);
    menu->setCurrentRow(page);
    QVERIFY(!FakeHttpRequest::current);
}

// 备份里两个快捷键是同一个时，说明和哪个功能重复。
void BackupTest::repeatedShortcutIsReportedAfterRestoring()
{
    writeBackup({{"language", "zh-Hans"}},
                {{kThisSystem, QJsonObject{{"shortcuts/capture", "F5"}, {"shortcuts/history", "F5"}}}});
    openBackups();
    importSettings();
    finishFades(m_settings.get());
    QCOMPARE(shortcutProblem("历史截图"), "“F5”已用于“截图”，请换一个");
}

// 两个系统的快捷键都在时只用自己的，没有改过的回到默认。
void BackupTest::ownShortcutsAreRestored()
{
    openShortcuts();
    changeShortcut("历史截图", Qt::Key_F1);
    changeShortcut("直线", Qt::Key_K);
    const QJsonObject own{{"shortcuts/capture", "F5"}, {"shortcuts/arrow", "J"}};
    const QJsonObject other{
        {"shortcuts/capture", "F6"}, {"shortcuts/history", "F7"}, {"shortcuts/arrow", "X"}, {"shortcuts/line", "Y"}};
    writeBackup({{"language", "zh-Hans"}}, {{kThisSystem, own}, {kOtherSystem, other}});
    openBackups();
    importSettings();
    QVERIFY(shows("已换成备份里的设置"));
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F5));
    QCOMPARE(registeredShortcut(historyCommand()), historyCommand().defaultShortcut);
    openShortcuts();
    QCOMPARE(shownShortcut("箭头"), "J");
    QCOMPARE(shownShortcut("直线"), "2");
}

void BackupTest::captureShortcutsComeFromOtherSystem_data()
{
    QTest::addColumn<QString>("saved");
    QTest::addColumn<QString>("shown");
    QTest::newRow("单个键") << "J" << "J";
    QTest::newRow("功能键") << "F5" << "F5";
    QTest::newRow("Cmd 和 Ctrl") << "Ctrl+Shift+L" << nativeKeys("Cmd+Shift+L");
    // Mac 的 Control 键和 Windows 的徽标键，在另一边不是同一个键。
    QTest::newRow("Control 或徽标键加 Alt") << "Meta+Alt+K" << "L";
    QTest::newRow("Control 或徽标键加 Ctrl") << "Meta+Ctrl+A" << "L";
    QTest::newRow("清除了") << "" << "未设置";
}

// 备份里只有另一个系统的快捷键时，截图时用的沿用它的，不能用的回到默认。
void BackupTest::captureShortcutsComeFromOtherSystem()
{
    QFETCH(QString, saved);
    QFETCH(QString, shown);
    openShortcuts();
    changeShortcut("长截图", Qt::Key_X);
    writeBackup({{"language", "zh-Hans"}}, {{kOtherSystem, QJsonObject{{"shortcuts/longCapture", saved}}}});
    openBackups();
    importSettings();
    QVERIFY(shows("已换成备份里的设置\n" + kBorrowed));
    openShortcuts();
    QCOMPARE(shownShortcut("长截图"), shown);
}

// 同一种情况下，全局快捷键保持这台电脑上现有的。
void BackupTest::globalShortcutsStayWithoutOwnBackup()
{
    openShortcuts();
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("直线", Qt::Key_K);
    const QJsonObject other{{"shortcuts/capture", "F5"},
                            {"shortcuts/history", "F6"},
                            {"shortcuts/arrow", "J"},
                            {"shortcuts/longCapture", "F1"}};
    writeBackup({{"language", "zh-Hans"}}, {{kOtherSystem, other}});
    openBackups();
    importSettings();
    QVERIFY(shows("已换成备份里的设置\n" + kBorrowed));
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
    QCOMPARE(registeredShortcut(historyCommand()), historyCommand().defaultShortcut);
    openShortcuts();
    QCOMPARE(shownShortcut("截图"), "F1");
    QCOMPARE(shownShortcut("箭头"), "J");
    QCOMPARE(shownShortcut("直线"), "2");
    // 和现有的全局快捷键相同的不能用。
    QCOMPARE(shownShortcut("长截图"), "L");
}

// 备份里没有任何系统的快捷键时，全部保持现有的。
void BackupTest::shortcutsStayWithoutAnyBackup()
{
    openShortcuts();
    changeShortcut("截图", Qt::Key_F1);
    changeShortcut("箭头", Qt::Key_J);
    writeBackup({{"language", "zh-Hans"}});
    openBackups();
    importSettings();
    QVERIFY(shows("已换成备份里的设置"));
    QCOMPARE(registeredShortcut(captureCommand()), QKeySequence(Qt::Key_F1));
    openShortcuts();
    QCOMPARE(shownShortcut("箭头"), "J");
}

// 有这个系统的一组时，文件夹换成里面的，没有选过的回到默认。
void BackupTest::ownFoldersAreRestored()
{
    const QString folder = m_dataDir.filePath("备份里的");
    QVERIFY(QDir().mkpath(folder));
    writeBackup({{"language", "zh-Hans"}}, {{kThisSystem, QJsonObject{{"output/imageDirectory", folder}}}});
    openBackups();
    importSettings();
    QCOMPARE(shownFolder("截图", "imageDirectory"), folder);
    QCOMPARE(shownFolder("录屏", "recordingDirectory"),
             QStandardPaths::writableLocation(QStandardPaths::MoviesLocation));
}

// 只有另一个系统的一组时，文件夹保持这台电脑上选的，就算那个文件夹这里也有。
void BackupTest::foldersStayWithoutOwnBackup()
{
    const QString folder = m_dataDir.filePath("备份里的");
    QVERIFY(QDir().mkpath(folder));
    const QJsonObject other{{"output/imageDirectory", folder}, {"recording/directory", folder}};
    writeBackup({{"language", "zh-Hans"}}, {{kOtherSystem, other}});
    openBackups();
    importSettings();
    QCOMPARE(shownFolder("截图", "imageDirectory"), m_imageDir);
    QCOMPARE(shownFolder("录屏", "recordingDirectory"), m_recordingDir);
}

void BackupTest::backupKeepsOtherSystem_data()
{
    QTest::addColumn<QString>("file");
    QTest::newRow("有时间") << kBackup;
    QTest::newRow("服务器没有给时间") << kBackupWithoutTime;
}

// 备份时换掉这个系统自己的一组，另一个系统的原样留着。
void BackupTest::backupKeepsOtherSystem()
{
    QFETCH(QString, file);
    forgetFolders();
    openShortcuts();
    changeShortcut("箭头", Qt::Key_J);
    connectWith(false);
    clickPushButton(m_settings.get(), "立即备份");
    FakeHttpRequest::answer(listing(file));
    QCOMPARE(FakeHttpRequest::current->call.method, "GET");
    QCOMPARE(FakeHttpRequest::current->call.url, QUrl(kFolder + "stasis-settings.json"));
    // 这个版本不认识的也留着，另一台电脑上可能是更新的版本。
    const QJsonObject other{
        {"shortcuts/capture", "F5"}, {"shortcuts/fromTheFuture", "Z"}, {"output/imageDirectory", "D:/截图"}};
    const QJsonObject old{{"shortcuts/line", "K"}};
    const QJsonObject backup{{"stasisSettings", QJsonObject{{"output/savesCopies", true}}},
                             {"systemSettings", QJsonObject{{kThisSystem, old}, {kOtherSystem, other}}}};
    FakeHttpRequest::answer({.status = 200, .body = QJsonDocument(backup).toJson()});
    const platform::HttpCall upload = FakeHttpRequest::current->call;
    QCOMPARE(upload.method, "PUT");
    const QJsonObject uploaded = QJsonDocument::fromJson(upload.body).object();
    QCOMPARE(uploaded["systemSettings"],
             (QJsonObject{{kThisSystem, QJsonObject{{"shortcuts/arrow", "J"}}}, {kOtherSystem, other}}));
    QVERIFY(!uploaded["stasisSettings"].toObject().contains("output/savesCopies"));
    FakeHttpRequest::answer({.status = 204});
    QVERIFY(shows("已备份"));
}

// 服务器上同名的文件不是 Stasis 的备份时，直接换掉。
void BackupTest::wrongServerFileIsReplaced()
{
    forgetFolders();
    connectWith(true);
    clickPushButton(m_settings.get(), "立即备份");
    FakeHttpRequest::answer(listing(kBackup));
    FakeHttpRequest::answer({.status = 200, .body = "<html></html>"});
    QCOMPARE(FakeHttpRequest::current->call.method, "PUT");
    QCOMPARE(QJsonDocument::fromJson(FakeHttpRequest::current->call.body)["systemSettings"],
             (QJsonObject{{kThisSystem, QJsonObject()}}));
    FakeHttpRequest::answer({.status = 204});
    QVERIFY(shows("已备份"));
}

// 读不到已有的备份时不上传，免得丢掉另一个系统的快捷键。
void BackupTest::failedDownloadStopsBackup()
{
    connectWith(true);
    clickPushButton(m_settings.get(), "立即备份");
    FakeHttpRequest::answer(listing(kBackup));
    FakeHttpRequest::answer({.status = 503});
    QCOMPARE(problem(), "没能下载备份，服务器返回错误 503。");
    QVERIFY(!FakeHttpRequest::current);
    QVERIFY(!shows("已备份"));
}

void BackupTest::addressIsCompleted_data()
{
    QTest::addColumn<QString>("typed");
    QTest::addColumn<QUrl>("folder");
    QTest::newRow("没有写协议") << " dav.example.com/dav/ " << QUrl(kFolder);
    QTest::newRow("只有域名") << "https://dav.example.com" << QUrl("https://dav.example.com/Stasis/");
    QTest::newRow("局域网里的 NAS") << "http://192.168.1.5:5005/home" << QUrl("http://192.168.1.5:5005/home/Stasis/");
    QTest::newRow("有中文和空格") << "https://dav.example.com/我的 文件"
                                  << QUrl("https://dav.example.com/我的 文件/Stasis/");
    QTest::newRow("带着密码") << "https://me:secret@dav.example.com/dav" << QUrl(kFolder);
    QTest::newRow("空的") << "" << QUrl();
    QTest::newRow("别的协议") << "ftp://dav.example.com" << QUrl();
}

void BackupTest::addressIsCompleted()
{
    QFETCH(QString, typed);
    QFETCH(QUrl, folder);
    // 启动时检查更新的请求还没有回答。
    const FakeHttpRequest *before = FakeHttpRequest::current;
    connectTo(typed);
    if (folder.isEmpty()) {
        QCOMPARE(FakeHttpRequest::current, before);
        QCOMPARE(problem(), "地址不对，要像 https://dav.example.com/dav/ 这样写");
        return;
    }
    QCOMPARE(FakeHttpRequest::current->call.url, folder);
    QCOMPARE(problem(), "");
}

void BackupTest::serverCanBeDisconnected()
{
    connectWith(true);
    clickPushButton(m_settings.get(), "断开");
    QVERIFY(FakePasswords::kept.isEmpty());
    QVERIFY(!shows(kFolder));
    // 只忘掉密码，地址和用户名还在框里，方便重新连接。
    QCOMPARE(m_settings->findChild<QLineEdit *>("address")->text(), "https://dav.example.com/dav");
    QCOMPARE(m_settings->findChild<QLineEdit *>("user")->text(), "小明");
    QCOMPARE(m_settings->findChild<QLineEdit *>("password")->text(), "");
    // 重新打开设置也不再连接。
    openBackups();
    QVERIFY(!FakeHttpRequest::current);
    QVERIFY(m_settings->findChild<QLineEdit *>("address")->isVisible());
}

void BackupTest::serverProblemsAreExplained_data()
{
    QTest::addColumn<QList<platform::HttpResponse>>("responses");
    QTest::addColumn<QString>("expected");
    using Responses = QList<platform::HttpResponse>;
    QTest::newRow("没有联网") << Responses{{.error = "似乎已断开与互联网的连接。"}}
                              << "连不上服务器：似乎已断开与互联网的连接。";
    QTest::newRow("密码不对") << Responses{{.status = 401}} << "用户名或密码不对。有的网盘要用它另外生成的应用密码。";
    QTest::newRow("不是 WebDAV") << Responses{{.status = 405}}
                                 << "这个地址不能存备份，服务器返回错误 405。看看是不是服务商给的 WebDAV 地址。";
    QTest::newRow("上一级不存在") << Responses{{.status = 404}, {.status = 409}}
                                  << "这个地址不能存备份，服务器返回错误 409。看看是不是服务商给的 WebDAV 地址。";
}

// 连不上时说明原因，填好的内容还在，可以改了再连。
void BackupTest::serverProblemsAreExplained()
{
    QFETCH(QList<platform::HttpResponse>, responses);
    QFETCH(QString, expected);
    connectTo("https://dav.example.com/dav");
    // 正在连接时不能再点。
    QVERIFY(!m_settings->findChild<QLineEdit *>("address")->isEnabled());
    for (const platform::HttpResponse &response : responses)
        FakeHttpRequest::answer(response);
    QCOMPARE(problem(), expected);
    QVERIFY(!shows("正在连接…"));
    QVERIFY(FakePasswords::kept.isEmpty());
    QCOMPARE(m_settings->findChild<QLineEdit *>("address")->text(), "https://dav.example.com/dav");
    // 在框里按回车也能连接。
    auto *password = m_settings->findChild<QLineEdit *>("password");
    QVERIFY(password->isEnabled());
    QTest::keyClick(password, Qt::Key_Return);
    FakeHttpRequest::answer(listing({}));
    QCOMPARE(problem(), "");
    QVERIFY(shows("还没有备份"));
}

void BackupTest::backupProblemsAreExplained_data()
{
    QTest::addColumn<bool>("restores");
    QTest::addColumn<platform::HttpResponse>("response");
    QTest::addColumn<QString>("expected");
    QTest::newRow("空间满了") << false << platform::HttpResponse{.status = 507}
                              << "没能存到服务器，服务器返回错误 507。";
    QTest::newRow("上传时断网") << false << platform::HttpResponse{.error = "网络连接已中断。"}
                                << "连不上服务器：网络连接已中断。";
    QTest::newRow("备份已经删掉") << true << platform::HttpResponse{.status = 404}
                                  << "没能下载备份，服务器返回错误 404。";
}

void BackupTest::backupProblemsAreExplained()
{
    QFETCH(bool, restores);
    QFETCH(platform::HttpResponse, response);
    QFETCH(QString, expected);
    connectWith(true);
    if (restores) {
        clickPushButton(m_settings.get(), "恢复…");
    } else {
        clickPushButton(m_settings.get(), "立即备份");
        FakeHttpRequest::answer(listing(kBackup));
        FakeHttpRequest::answer({.status = 200, .body = R"({"stasisSettings": {}})"});
    }
    FakeHttpRequest::answer(response);
    QCOMPARE(problem(), expected);
    QVERIFY(!shows("已备份"));
    QVERIFY(restoreButton()->isEnabled());
}

// 密码平时看不到，点框里的眼睛显示出来，再点一次又看不到。连上以后再断开，重新输入时也看不到。
void BackupTest::passwordCanBeShown()
{
    connectTo("https://dav.example.com/dav");
    FakeHttpRequest::answer({.status = 401});
    auto *password = m_settings->findChild<QLineEdit *>("password");
    auto *eye = password->findChild<QToolButton *>();
    QVERIFY(eye && eye->isVisible());
    QVERIFY(!password->displayText().contains("应用密码"));
    QCOMPARE(eye->toolTip(), "显示密码");
    const QImage closed = eye->grab().toImage();
    QTest::mouseClick(eye, Qt::LeftButton);
    QCOMPARE(password->displayText(), "应用密码");
    QCOMPARE(eye->toolTip(), "隐藏密码");
    QVERIFY(eye->grab().toImage() != closed);
    QTest::mouseClick(eye, Qt::LeftButton);
    QVERIFY(!password->displayText().contains("应用密码"));

    QTest::mouseClick(eye, Qt::LeftButton);
    clickPushButton(m_settings.get(), "连接");
    FakeHttpRequest::answer(listing({}));
    clickPushButton(m_settings.get(), "断开");
    QTest::mouseClick(password, Qt::LeftButton);
    typeText("新的密码");
    QVERIFY(!password->displayText().contains("新的密码"));
}

void BackupTest::passwordMayNotBeSaved()
{
    FakePasswords::error = "用户取消了操作。";
    connectWith(false);
    QCOMPARE(problem(), "没能保存密码：用户取消了操作。");
    QVERIFY(m_settings->findChild<QLineEdit *>("address")->isVisible());
    openBackups();
    QVERIFY(!FakeHttpRequest::current);
}

void BackupTest::wrongServerFileChangesNothing()
{
    QSettings().setValue("output/savesDirectly", true);
    connectWith(true);
    clickPushButton(m_settings.get(), "恢复…");
    QString shown;
    answerDialogs({answerMessage("好", &shown)});
    FakeHttpRequest::answer({.status = 200, .body = "<html></html>"});
    QTRY_VERIFY(shown.startsWith("读不出里面的设置"));
    QVERIFY(QSettings().value("output/savesDirectly").toBool());
}

static const bool registered = registerTest<BackupTest>();

#include "BackupTest.moc"
