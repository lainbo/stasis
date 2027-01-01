#include "support/Fixture.h"

#include "app/Application.h"
#include "platform/Translation.h"
#include "ui/Language.h"

#include <QComboBox>
#include <QLabel>
#include <QMenu>
#include <QSettings>
#include <QStackedWidget>

#include <private/qlocale_p.h>

// 界面语言：在设置里选，跟随系统，以及只翻译了一部分的语言。
class LanguageTest : public Fixture {
    Q_OBJECT

private slots:
    void chosenLanguageAppliesImmediately();
    void languageCanBeChosenWithKeyboard();
    void menuBarFollowsLanguage();
    void languageFollowsSystem_data();
    void languageFollowsSystem();
    void missingTextsAreEnglish();
    void savedFilesAreNamedInLanguage();
    void mosaicRulesFollowLanguage();
    void openPinsFollowLanguage();
    void openSourceListIsInEnglishByDefault();

private:
    QComboBox *languageMenu() const { return m_settings->findChild<QComboBox *>("language"); }
    // 在“语言”里选 name，等设置窗口换好。
    void chooseLanguage(const QString &name) const;
    // 打开着的一页的标题。
    QString pageTitle() const;
    QStringList menuItems() const;
    // 点菜单栏图标时展开的菜单。
    static QMenu *menuBar();
    // 展开它，看得到的每一项。
    static QStringList menuBarItems();
};

namespace {

// 代替系统的语言设置。用户在系统里按顺序选了 languages。
class FakeLocale : public QSystemLocale {
public:
    explicit FakeLocale(const QStringList &languages)
        : m_languages(languages)
    {
    }

    QVariant query(QueryType type, QVariant &&in) const override
    {
        if (type == UILanguages)
            return m_languages;
        // Qt 还会把日期和数字用的语言排在最后，这里让它和界面的第一种语言相同。
        if (type == LanguageId)
            return QLocale(m_languages.first()).language();
        return QSystemLocale::query(type, std::move(in));
    }

private:
    QStringList m_languages;
};

} // namespace

void LanguageTest::chooseLanguage(const QString &name) const
{
    const int item = languageMenu()->findText(name);
    QVERIFY2(item >= 0, qPrintable("“语言”里没有：" + name));
    QMenu *list = openList(languageMenu());
    QVERIFY(list);
    QTest::mouseClick(list, Qt::LeftButton, {}, list->actionGeometry(list->actions().at(item)).center());
    QCoreApplication::processEvents();
}

QString LanguageTest::pageTitle() const
{
    const auto *page = m_settings->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly)->currentWidget();
    return page->findChild<QLabel *>(Qt::FindDirectChildrenOnly)->text();
}

QStringList LanguageTest::menuItems() const
{
    const auto *menu = m_settings->findChild<QListWidget *>();
    QStringList items;
    for (int i = 0; i < menu->count(); ++i)
        items.append(menu->item(i)->text());
    return items;
}

QMenu *LanguageTest::menuBar()
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (auto *menu = qobject_cast<QMenu *>(window); menu && !menu->parentWidget())
            return menu;
    }
    return nullptr;
}

QStringList LanguageTest::menuBarItems()
{
    QMenu *menu = menuBar();
    // 真实的菜单由系统显示，不用设置层级。
    preparedWindows.insert(menu);
    menu->popup({});
    QStringList items;
    for (const QAction *action : menu->actions()) {
        if (action->isVisible() && !action->isSeparator())
            items.append(action->text());
    }
    menu->close();
    return items;
}

// 选好后设置窗口马上换成新的语言，还在同一页，位置和大小不变，之后的截图界面也是新的语言。
void LanguageTest::chosenLanguageAppliesImmediately()
{
    openSettingsPage("通用");
    m_settings->setGeometry(40, 30, m_settings->width(), 500);
    const QRect place = m_settings->geometry();
    QCOMPARE(languageMenu()->currentText(), "简体中文");

    chooseLanguage("English");
    QCOMPARE(m_settings->windowTitle(), "Stasis settings");
    QCOMPARE(pageTitle(), "General");
    QCOMPARE(languageMenu()->currentText(), "English");
    QCOMPARE(m_settings->geometry(), place);
    QCOMPARE(menuItems(),
             QStringList({"Shortcuts", "Screenshots", "Toolbar", "Smart redact", "Recordings", "Appearance", "General",
                          "Updates", "About"}));
    QTRY_VERIFY(settingsOption("Launch at login"));

    m_settings->close();
    openWithSelection();
    QVERIFY(buttonIn(toolbar(), "Arrow") && buttonIn(toolbar(), "Copy"));
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QCOMPARE(variantButtons()[kFilled]->toolTip(), "Filled rectangle");
    openRecorder();
    QVERIFY(buttonIn(recordingBar(), "Start recording"));

    openSettingsPage("General");
    chooseLanguage("简体中文");
    QCOMPARE(m_settings->windowTitle(), "Stasis 设置");
    QCOMPARE(pageTitle(), "通用");
    m_settings->close();
    openWithSelection();
    QVERIFY(buttonIn(toolbar(), "箭头"));
}

// 用键盘换语言时，焦点还在“语言”上，可以接着换。
void LanguageTest::languageCanBeChosenWithKeyboard()
{
    openSettingsPage("通用");
    languageMenu()->setFocus();
    const int current = languageMenu()->currentIndex();
    for (int index = current - 1; index >= 0; --index) {
        QTest::keyClick(m_settings->windowHandle(), Qt::Key_Up);
        QCoreApplication::processEvents();
        QCOMPARE(languageMenu()->currentIndex(), index);
    }
    // 第一项是跟随系统。
    QCOMPARE(QSettings().value("language").toString(), "");
}

// 菜单栏图标的菜单也马上换，里面的功能照常能用。退出再打开，还是选的语言。
void LanguageTest::menuBarFollowsLanguage()
{
#ifdef Q_OS_WIN
    const QString chineseCapture = "截图\tCtrl+Alt+A";
    const QString englishCapture = "Take screenshot\tCtrl+Alt+A";
#else
    const QString chineseCapture = "截图（Ctrl+Opt+A）";
    const QString englishCapture = "Take screenshot (Ctrl+Opt+A)";
#endif
    const QStringList chinese{chineseCapture, "图片拼接…",  "视频剪辑…",
                              "历史截图…",    "设置…",      "允许识别窗口里的按钮和图片…",
                              "重启 Stasis",  "退出 Stasis"};
    const QStringList english{englishCapture,        "Image collage…", "Trim video…",
                              "Screenshot history…", "Settings…",      "Allow detecting buttons and images in windows…",
                              "Restart Stasis",      "Quit Stasis"};
    m_session.reset();
    // 前面的用例注册过全局快捷键，同一个不能注册两次。
    m_globalShortcuts.unregisterAll();
    auto application = std::make_unique<Application>();
    QCOMPARE(menuBarItems(), chinese);

    openSettingsPage("通用");
    chooseLanguage("English");
    QCOMPARE(menuBarItems(), english);
    menuBar()->actions().at(2)->trigger();
    QCOMPARE(collage::collageWindow()->windowTitle(), "Image collage");
    // 再点一次收起。
    menuBar()->actions().at(4)->trigger();
    QVERIFY(historyStrip());
    menuBar()->actions().at(4)->trigger();
    QVERIFY(!historyStrip());

    // 退出以后只剩下保存的设置。
    application.reset();
    const QVariant saved = QSettings().value("language");
    ui::setLanguage("zh-Hans");
    QSettings().setValue("language", saved);
    application = std::make_unique<Application>();
    QCOMPARE(menuBarItems(), english);

    const FakeLocale locale({"zh-CN"});
    openSettingsPage("General");
    chooseLanguage("Match system");
    QCOMPARE(menuBarItems(), chinese);
    QCOMPARE(m_settings->windowTitle(), "Stasis 设置");
}

void LanguageTest::languageFollowsSystem_data()
{
    QTest::addColumn<QStringList>("system");
    QTest::addColumn<QString>("title");
    const QString chinese = "Stasis 设置";
    const QString english = "Stasis settings";
    QTest::newRow("zh-Hans") << QStringList{"zh-Hans"} << chinese;
    QTest::newRow("zh-CN") << QStringList{"zh-CN"} << chinese;
    QTest::newRow("zh-Hans-CN") << QStringList{"zh-Hans-CN"} << chinese;
    QTest::newRow("zh-TW") << QStringList{"zh-TW"} << chinese;
    QTest::newRow("zh-Hant-TW") << QStringList{"zh-Hant-TW"} << chinese;
    // 有完全一样的，不用别的中文。
    QTest::newRow("zh-SG") << QStringList{"zh-SG"} << "Stasis 设定";
    QTest::newRow("en-US") << QStringList{"en-US"} << english;
    QTest::newRow("en-GB") << QStringList{"en-GB"} << english;
    QTest::newRow("fr") << QStringList{"fr"} << english;
    QTest::newRow("第一种没有翻译") << QStringList{"fr", "zh-CN", "en-US"} << chinese;
}

void LanguageTest::languageFollowsSystem()
{
    QFETCH(QStringList, system);
    QFETCH(QString, title);
    const FakeLocale locale(system);
    ui::setLanguage({});
    openSettings();
    QCOMPARE(m_settings->windowTitle(), title);
}

// 没有翻译的显示英文。保存的语言在这个版本里没有时，跟随系统。
void LanguageTest::missingTextsAreEnglish()
{
    openSettingsPage("通用");
    chooseLanguage("中文（新加坡）");
    QCOMPARE(m_settings->windowTitle(), "Stasis 设定");
    QCOMPARE(pageTitle(), "General");

    const FakeLocale locale({"zh-CN"});
    ui::setLanguage("tlh");
    QCoreApplication::processEvents();
    QCOMPARE(m_settings->windowTitle(), "Stasis 设置");
}

// 截图和拼图的默认文件名也用现在的语言。
void LanguageTest::savedFilesAreNamedInLanguage()
{
    ui::setLanguage("en");
    openWithSelection();
    QString name;
    QString title;
    saveWith([&](QFileDialog *dialog) {
        name = fileName(dialog);
        title = dialog->windowTitle();
        dialog->reject();
    });
    QVERIFY2(QRegularExpression(R"(^Screenshot \d{4}-\d\d-\d\d \d\d\.\d\d\.\d\d\.png$)").match(name).hasMatch(),
             qPrintable(name));
    QCOMPARE(title, "Save screenshot");
}

// 没有改过智能打码的规则时，用的是这种语言的例子。
void LanguageTest::mosaicRulesFollowLanguage()
{
    ui::setLanguage("en");
    openSettingsPage("Smart redact");
    QCOMPARE(m_settings->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly)
                 ->currentWidget()
                 ->findChild<QLineEdit *>()
                 ->text(),
             R"(Employee ID:\s*(\w+))");
}

// 已经在屏幕上的贴图，右键菜单也换成新的语言。
void LanguageTest::openPinsFollowLanguage()
{
    PinnedImage *pin = pinSelection(plainFrame());
    ui::setLanguage("en");
    choosePinMenu(pin, "Annotate");
    QVERIFY(pin->findChild<CaptureToolbar *>()->isVisible());
    choosePinMenu(pin, "Done annotating");
    QVERIFY(!pin->findChild<CaptureToolbar *>()->isVisible());
}

// 语言文件里没有写自己的 README 时，“用到的开源软件”打开英文的。
void LanguageTest::openSourceListIsInEnglishByDefault()
{
    FakeBrowser browser;
    for (const QString &language : {"en", "zh-SG"}) {
        ui::setLanguage(language);
        openSettingsPage("About");
        for (QLabel *label : m_settings->findChildren<QLabel *>()) {
            if (label->text().contains("View list"))
                QTest::mouseClick(label, Qt::LeftButton);
        }
        QCOMPARE(browser.opened, QList{QUrl("https://github.com/lainbo/stasis/blob/main/README.md#license")});
        browser.opened.clear();
    }
}

static const bool registered = registerTest<LanguageTest>();

#include "LanguageTest.moc"
