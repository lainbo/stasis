#include "support/Fixture.h"
#include "support/Releases.h"
#include "support/TextCheck.h"

#include "capture/HistoryStrip.h"
#include "platform/Translation.h"
#include "ui/AccessGuide.h"
#include "ui/Language.h"

#include <QApplication>
#include <QHelpEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QStackedWidget>

#include <algorithm>

using platform::tr;

namespace {

// 界面文字的大小，单位是磅，离屏模式里一英寸是 96 像素。
#ifdef Q_OS_MACOS
constexpr qreal kFontSize = 9.75;
#else
constexpr qreal kFontSize = 9;
#endif
// 检查时文字大一成，给更宽的字体留出余量。
constexpr qreal kFontMargin = 1.1;

} // namespace

// 每种语言的文字都要放得下，没有截断、省略和重叠。translations/ 里新增的语言自动检查。
class TextFitTest : public Fixture {
    Q_OBJECT

private slots:
    void settingsFit_data() { everyLanguage_data(); }
    void settingsFit();
    void shortcutProblemsFit_data() { everyLanguage_data(); }
    void shortcutProblemsFit();
    void updatesFit_data() { everyLanguage_data(); }
    void updatesFit();
    void toolbarsFit_data() { everyLanguage_data(); }
    void toolbarsFit();
    void captureHintsFit_data() { everyLanguage_data(); }
    void captureHintsFit();
    void recordingFits_data() { everyLanguage_data(); }
    void recordingFits();
    void accessStepsFit_data() { everyLanguage_data(); }
    void accessStepsFit();
    void pinsFit_data() { everyLanguage_data(); }
    void pinsFit();
    void historyStripFits_data() { everyLanguage_data(); }
    void historyStripFits();
    void collageFits_data() { everyLanguage_data(); }
    void collageFits();

private:
    // translations/ 里的每一种语言，不包括只用来测试的。
    void everyLanguage_data();
    // 换成这一轮要检查的语言。
    void useLanguage();
    // 前面每次 check() 都没有发现问题。
    void verifyAllFit() const { QVERIFY2(m_problems.isEmpty(), qPrintable("\n" + m_problems.join('\n'))); }
    // 检查 window 里现在显示的文字，有问题时记下来，where 说明是什么时候。
    void check(const QString &where, QWidget *window);
    // 逐个显示 window 里控件的提示，检查上面的文字。
    void checkToolTips(const QString &where, QWidget *window);
    // 检查 action 弹出的提示框，再点写着 choice 的按钮。
    void checkMessage(const QString &where, const QString &choice, const std::function<void()> &action);
    // 展开 bar 里有菜单的按钮，检查菜单。
    void checkMenus(const QString &where, QWidget *bar);

    QStringList m_problems;
};

void TextFitTest::everyLanguage_data()
{
    QTest::addColumn<QString>("language");
    for (const ui::Language &language : ui::languages()) {
        // 只用来测试的语言。
        if (language.tag != "zh-SG")
            QTest::newRow(language.tag.toUtf8()) << language.tag;
    }
}

void TextFitTest::useLanguage()
{
    QFETCH(QString, language);
    ui::setLanguage(language);
    QFont font = QApplication::font();
    font.setPointSizeF(kFontSize * kFontMargin);
    QApplication::setFont(font);
    m_problems.clear();
}

void TextFitTest::check(const QString &where, QWidget *window)
{
    QVERIFY2(window, qPrintable("没有显示：" + where));
    // 刚换过文字时，布局还没有调整。里层调整好以后外层才调整。
    for (int i = 0; i < 3; ++i)
        QCoreApplication::processEvents();
    for (const QString &problem : textProblems(window)) {
        // 同一处问题只写第一次遇到的时候。
        if (m_problems.filter(QRegularExpression("：" + QRegularExpression::escape(problem) + '$')).isEmpty())
            m_problems.append(where + "：" + problem);
    }
}

void TextFitTest::checkToolTips(const QString &where, QWidget *window)
{
    for (QWidget *widget : window->findChildren<QWidget *>()) {
        if (!widget->isVisible() || widget->toolTip().isEmpty())
            continue;
        const QPoint pos = widget->rect().center();
        QHelpEvent event(QEvent::ToolTip, pos, widget->mapToGlobal(pos));
        QCoreApplication::sendEvent(widget, &event);
        check(where + "的提示", m_toolTip.get());
        if (!widget->screen()->geometry().contains(m_toolTip->geometry()))
            m_problems.append(where + "的提示超出了屏幕：" + widget->toolTip());
    }
    m_toolTip->hide();
}

void TextFitTest::checkMessage(const QString &where, const QString &choice, const std::function<void()> &action)
{
    // 提示框没有弹出时，等着它的定时器比这个函数活得久。
    const auto shown = std::make_shared<QString>();
    answerDialogs({[this, where, choice, shown](QDialog *dialog) {
        check(where, dialog);
        answerMessage(choice, shown.get())(dialog);
    }});
    action();
    QTRY_VERIFY2(!shown->isEmpty() && !QApplication::activeModalWidget(), qPrintable("没有弹出：" + where));
}

void TextFitTest::checkMenus(const QString &where, QWidget *bar)
{
    for (QToolButton *button : bar->findChildren<QToolButton *>()) {
        if (!button->menu() || !button->isVisible())
            continue;
        QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(button->width() - 5, button->height() / 2));
        QVERIFY(QTest::qWaitFor([&] { return button->menu()->isVisible(); }));
        check(where + "的菜单", button->menu());
        button->menu()->close();
        m_view->activateWindow();
    }
}

// 设置窗口的每一页。
void TextFitTest::settingsFit()
{
    useLanguage();
    openSettings();
    // 每种语言打开时都这么大，放不下先换短一点的说法，内容多了就滚动。
    QCOMPARE(m_settings->size(), QSize(760, 660));
    auto *menu = m_settings->findChild<QListWidget *>();
    for (int i = 0; i < menu->count(); ++i) {
        menu->setCurrentRow(i);
        const QString page = "设置 " + menu->item(i)->text();
        check(page, m_settings.get());
        checkToolTips(page, m_settings->findChild<QStackedWidget *>());
        m_settings->resize(1300, 640);
        check("拉宽以后的" + page, m_settings.get());
        m_settings->resize(620, 640);
    }

    // 列表项需要的宽度，控件自己不会算。
    openSettingsPage(tr("settings.mosaic.title"));
    for (const QString &rule : {"*", "(abc", "/abc/g"}) {
        auto *field = m_settings->findChild<QStackedWidget *>()->currentWidget()->findChild<QLineEdit *>();
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, rule);
        QTest::keyClick(field, Qt::Key_Return);
        check("写错的规则 " + rule, m_settings.get());
    }

    Shortcuts::shared()->setShortcut(earlierCaptureCommand(), {});
    openSettingsPage(tr("settings.screenshots.title"));
    check("没有翻到上一张截过的图的快捷键", m_settings.get());
    checkMessage("清空历史截图", tr("alert.cancel"),
                 [this] { clickPushButton(m_settings.get(), tr("settings.archive.clear.button")); });

    openSettingsPage(tr("settings.toolbar.title"));
    const auto *toolbarPage = m_settings->findChild<QStackedWidget *>()->currentWidget();
    for (auto *cell : toolbarPage->findChildren<QAbstractButton *>()) {
        if (cell->text() == copyCommand().name)
            QTest::mouseClick(cell, Qt::LeftButton);
    }
    check("移除复制", m_settings.get());

    openSettingsPage(tr("settings.general.title"));
    const auto clickLaunch = [this] {
        QTest::mouseClick(settingsOption(tr("settings.general.launchAtLogin")), Qt::LeftButton, {}, {10, 10});
    };
    loginItemError = tr("launchAtLogin.registryFailed");
    checkMessage("不能更改自动启动", tr("alert.ok"), clickLaunch);
    loginItemError.clear();
    loginItemDenied = true;
    checkMessage("自动启动被关掉", tr("alert.cancel"), clickLaunch);
    verifyAllFit();
}

// 快捷键的两个标签页，等着按键时和每一种问题。
void TextFitTest::shortcutProblemsFit()
{
    useLanguage();
    openShortcuts();
    openTab(tr("settings.shortcuts.annotation"));
    check("标注的快捷键", m_settings.get());
    openTab(tr("settings.shortcuts.capture"));

    const QList<Command> commands = globalCommands() + beforeSelectionCommands() + outputCommands() + toolCommands();
    for (const Command &command : commands) {
        startChanging(command.name);
        check("等着按键，" + command.name, m_settings.get());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
    }
    for (const Command &command : {longCaptureCommand(), windowsOnlyCommand()}) {
        for (const Command &other : commands) {
            if (other.settingsKey == command.settingsKey || other.defaultShortcut.isEmpty())
                continue;
            const QKeyCombination keys = other.defaultShortcut[0];
            changeShortcut(command.name, keys.key(), keys.keyboardModifiers());
            QVERIFY2(!shortcutProblem(command.name).isEmpty(), qPrintable(other.name));
            check("快捷键已经用于 " + other.name, m_settings.get());
        }
        for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Delete, Qt::Key_Left}) {
            changeShortcut(command.name, key);
            check("快捷键固定不变", m_settings.get());
        }
    }
    changeShortcut(windowsOnlyCommand().name, Qt::Key_C);
    check("快捷键已经用于放大镜", m_settings.get());
    changeShortcut(windowsOnlyCommand().name, Qt::Key_P);
    check("快捷键已经用于放大镜", m_settings.get());
    changeShortcut(captureCommand().name, Qt::Key_B);
    QVERIFY(!shortcutProblem(captureCommand().name).isEmpty());
    check("全局快捷键没有修饰键", m_settings.get());
    takenHotkeys = {QKeySequence(Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::Key_B)};
    changeShortcut(captureCommand().name, Qt::Key_B, Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier);
    QVERIFY(!shortcutProblem(captureCommand().name).isEmpty());
    check("快捷键被其他程序占用", m_settings.get());

    changeShortcut(windowsOnlyCommand().name, Qt::Key_K);
    checkMessage("全部恢复默认", tr("alert.cancel"),
                 [this] { clickPushButton(m_settings.get(), tr("settings.shortcuts.restoreAll")); });
    verifyAllFit();
}

// 更新的每个阶段和每一种问题。
void TextFitTest::updatesFit()
{
    useLanguage();
    QCoreApplication::setApplicationVersion("10.10.10");
    const QString version = "10.11.12";
    const auto checkNow = [&] { clickPushButton(m_settings.get(), tr("settings.updates.check")); };
    openSettingsPage(tr("settings.updates.title"));
    m_updater->setDownloadsAutomatically(false);
    check("更新", m_settings.get());
    checkNow();
    check("正在检查更新", m_settings.get());
    FakeHttpRequest::answer({.status = 503});
    check("检查更新失败", m_settings.get());
    checkNow();
    FakeHttpRequest::answer(latestRelease(version, {}, {kForeignPlatform}));
    check("安装包还没传完", m_settings.get());
    checkNow();
    FakeHttpRequest::signature = {.status = 200};
    FakeHttpRequest::answer(latestRelease(version));
    FakeHttpRequest::signature.reset();
    check("更新清单的签名不对", m_settings.get());
    checkNow();
    FakeHttpRequest::answer(latestRelease("10.10.10"));
    check("已经是最新版本", m_settings.get());
    checkNow();
    FakeHttpRequest::answer(latestRelease(version, "- 1\n- 2"));
    check("有新版本", m_settings.get());

    m_updater->setInstallsAutomatically(false);
    m_updater->setDownloadsAutomatically(true);
    FakeHttpRequest::receive(kPackage.first(100));
    check("正在自动下载", m_settings.get());
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    check("正在自动安装", m_settings.get());
    FakeInstaller::finish();
    check("准备重启", m_settings.get());
    m_updater->setDownloadsAutomatically(false);
    checkNow();
    FakeHttpRequest::answer(latestRelease("10.10.10"));
    checkNow();
    FakeHttpRequest::answer(latestRelease(version, "- 1\n- 2"));

    clickPushButton(m_settings.get(), tr("settings.updates.update"));
    FakeHttpRequest::answer(latestRelease(version));
    FakeHttpRequest::receive(kPackage.first(100));
    check("正在下载", m_settings.get());
    FakeHttpRequest::answer({.status = 200, .body = QByteArray(200, 'x')});
    check("下载的内容不对", m_settings.get());
    for (const QString &problem : {tr("update.wrongSignature"), tr("update.wrongApp").arg(version),
                                   tr("update.oldSystem").arg("26.0"), tr("update.cannotOpen")}) {
        clickPushButton(m_settings.get(), tr("settings.updates.update"));
        FakeHttpRequest::answer(latestRelease(version));
        FakeHttpRequest::answer({.status = 200, .body = kPackage});
        check("正在安装", m_settings.get());
        FakeInstaller::finish(problem);
        check("安装失败", m_settings.get());
    }
    for (const QString &problem : {tr("update.notInstalled.macos"), tr("update.notInstalled.windows"),
                                   tr("update.noPermission").arg("/Applications")}) {
        FakeInstaller::obstacle = problem;
        clickPushButton(m_settings.get(), tr("settings.updates.update"));
        FakeHttpRequest::answer(latestRelease(version));
        check("不能更新", m_settings.get());
    }
    FakeInstaller::obstacle.clear();

    m_updater->setCapturing(true);
    clickPushButton(m_settings.get(), tr("settings.updates.update"));
    FakeHttpRequest::answer(latestRelease(version));
    FakeHttpRequest::answer({.status = 200, .body = kPackage});
    FakeInstaller::finish();
    check("截图结束后更新", m_settings.get());
    verifyAllFit();
}

// 截图工具栏，每个工具的二级菜单，以及从那里展开的面板。
void TextFitTest::toolbarsFit()
{
    useLanguage();
    openWithSelection();
    checkToolTips("工具栏", toolbar());
    checkMenus("工具栏", toolbar());
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        for (qsizetype i = 0; i < spec.variants.size(); ++i) {
            if (spec.variants.size() > 1)
                QTest::mouseClick(variantButtons()[i], Qt::LeftButton);
            check(spec.name() + " " + spec.variants[i].name(), m_view);
            checkToolTips(spec.name(), propertyBar());
        }
    }

    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    typeColor("#8a2be2");
    QWidget *picker = openColorPicker();
    picker->findChild<QLineEdit *>()->clear();
    check("选色面板", picker);
    checkToolTips("选色面板", picker);
    picker->close();
    QVERIFY(openTool(toolSpec(Tool::Text)));
    pointAt(variantButtons()[0]);
    check("描边", outlineMenu());
    checkToolTips("描边", outlineMenu());
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    check("字体", fontList());
    typeKeys("zzqqzz");
    check("没有匹配的字体", fontList());
    verifyAllFit();
}

// 截图时画面上的提示：放大镜，长截图，延时截图，二维码，智能打码和文字识别。
void TextFitTest::captureHintsFit()
{
    useLanguage();
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    for (int i = 0; i < 2; ++i) {
        hover(m_overlay, {200 + i, 200});
        check("放大镜", magnifier(m_overlay));
        QTest::keyClick(m_overlay, Qt::Key_P);
    }

    openWithSelection();
    QTest::keyClick(m_view, Qt::Key_T);
    auto *delayMenu = m_view->findChild<CaptureToolbar *>("delayMenu");
    check("延时截图", m_view);
    checkToolTips("延时截图", delayMenu);

    ScrollingPage page;
    startLongCapture(page);
    page.scroll = {0, 1500};
    page.sendFrame();
    check("滚得太快", scrollWindow("scrollPreview"));
    check("长截图", scrollToolbar());
    checkToolTips("长截图", scrollToolbar());

    openWithSelection(qrFrame({{{300, 200}, "https://example.com"}}));
    QVERIFY(openQrCard({300, 200}));
    check("二维码", qrCard());

    openWithSelection(textFrame({{{200, 200}, "13800138000"}}, 20));
    runSmartMosaic();
    check("盖住了隐私信息", m_view);
    openWithSelection(textFrame({{{200, 200}, "Hello"}}, 20));
    runSmartMosaic();
    check("没有隐私信息", m_view);
    openWithSelection();
    runSmartMosaic();
    check("没有文字", m_view);
    openWithSelection();
    startSmartMosaic();
    check("正在识别", m_view);
    openWithSelection();
    setMemoryFull(true);
    runSmartMosaic();
    check("没能识别文字", m_view);
    setMemoryFull(false);
    checkMessage("没有识别到文字", tr("alert.ok"), [this] { clickButton(toolbar(), tr("command.extractText")); });
    verifyAllFit();
}

// 系统设置旁边的步骤。最长的在 800 像素高的屏幕上也要看得全。
void TextFitTest::accessStepsFit()
{
    useLanguage();
    systemSettingsOpen = true;
    systemSettingsPlace = QRect(40, 0, 340, 500);
    const auto checkSteps = [this](const QString &where, ui::Access access) {
        ui::showAccessGuide(access);
        QWidget *guide = nullptr;
        QTRY_VERIFY((guide = scrollWindow("accessGuide")));
        check(where, guide);
        QVERIFY(guide->screen()->geometry().contains(guide->geometry()));
        // 标题比步骤长时换行，不把编号和步骤撑开。
        const QList<QLabel *> labels = guide->findChildren<QLabel *>();
        const auto number = std::ranges::find(labels, "1", &QLabel::text);
        QVERIFY(number != labels.end());
        QVERIFY((*std::next(number))->x() - (*number)->x() < 30);
    };
    checkSteps("允许录屏的步骤", ui::Access::Screen);
    checkSteps("允许显示按键的步骤", ui::Access::KeyPresses);
    checkSteps("允许识别元素的步骤", ui::Access::Elements);
    elementAccessNeedsAdding = true;
    checkSteps("macOS 27.3 上允许识别元素的步骤", ui::Access::Elements);
    verifyAllFit();
}

// 录屏的工具栏和各种提示。
void TextFitTest::recordingFits()
{
    useLanguage();
    openRecorder();
    check("录屏", recordingBar());
    checkToolTips("录屏", recordingBar());
    checkMessage("不能使用麦克风", tr("alert.cancel"),
                 [this] { clickButton(recordingBar(), tr("recording.microphone")); });
    checkMessage("不能显示按键", tr("alert.cancel"), [this] { clickButton(recordingBar(), tr("recording.keys")); });

    clickButton(recordingBar(), tr("recording.start"));
    check("正在录屏", recordingBar());
    checkToolTips("正在录屏", recordingBar());
    // 超过一小时时显示的时间最宽。
    FakeRecording::send(FakeRecording::blank(), 3725000);
    check("录了一个多小时", recordingBar());
    clickButton(recordingBar(), tr("recording.pause"));
    check("暂停录屏", recordingBar());
    checkToolTips("暂停录屏", recordingBar());
    checkMessage("录制中断", tr("alert.ok"), [] { FakeRecording::current->handlers.onStopped(tr("screen.missing")); });

    FakeRecording::error = tr("recording.failed.nothing");
    openRecorder();
    clickButton(recordingBar(), tr("recording.start"));
    checkMessage("录屏失败", tr("alert.ok"), [this] { clickButton(recordingBar(), tr("recording.finish")); });
    verifyAllFit();
}

// 贴图的右键菜单、标注工具栏和不透明度。
void TextFitTest::pinsFit()
{
    useLanguage();
    PinnedImage *pin = pinSelection(plainFrame());
    QContextMenuEvent event(QContextMenuEvent::Mouse, pin->rect().center(), pin->mapToGlobal(pin->rect().center()));
    QTimer::singleShot(100, this, [this] {
        QWidget *menu = QApplication::activePopupWidget();
        check("贴图的右键菜单", menu);
        menu->close();
    });
    QCoreApplication::sendEvent(pin, &event);
    QTRY_VERIFY(!QApplication::activePopupWidget());
    turnWheel(pin, pin->rect().center(), -1, Qt::ControlModifier);
    check("不透明度", pin->findChild<QLabel *>("opacity")->window());
    annotatePin(pin);
    check("标注贴图", pin);
    checkToolTips("标注贴图", toolbar());
    verifyAllFit();
}

// 拼图窗口的每种排列和提示。
void TextFitTest::historyStripFits()
{
    useLanguage();
    HistoryStrip::toggle(*m_archive);
    check("没有历史截图", historyStrip());
    QTest::mouseClick(historyStrip()->findChild<QAbstractButton *>("keepOpen"), Qt::LeftButton);
    m_archive->setEnabled(false);
    check("历史截图已经关闭", historyStrip());
    m_archive->setEnabled(true);
    openWithSelection();
    clickButton(toolbar(), tr("command.copy"));
    QTRY_VERIFY(historyStrip()->findChild<QAbstractButton *>("historyCard"));
    auto *card = historyStrip()->findChild<QAbstractButton *>("historyCard");
    check("历史截图", historyStrip());
    pointAt(card);
    checkToolTips("历史截图", historyStrip());
    QTest::mouseClick(card, Qt::LeftButton, {}, {20, 20});
    check("历史截图已复制", historyStrip());
    verifyAllFit();
}

void TextFitTest::collageFits()
{
    useLanguage();
    openCollage();
    collage::CollageWindow *window = collage::collageWindow();
    window->resize(window->minimumSize());
    check("空的拼图", window);

    const ScrollingPage page({1360, 1400});
    collage::showCollage({page.content({0, 0, 600, 700}), page.content({0, 500, 600, 800})});
    QVERIFY(window->findChild<QWidget *>("suggestion")->isVisible());
    check("可以合成", window);
    checkToolTips("拼图", window);
    for (const auto &[name, alignment] : {std::pair("horizontal", tr("collage.alignment.right")),
                                          std::pair("vertical", tr("collage.alignment.center"))}) {
        clickInCollage(alignment);
        checkMessage("改变排列", tr(qPrintable(QString("collage.rearrange.%1.accept").arg(name))),
                     [&] { clickInCollage(tr(qPrintable(QString("collage.arrangement.%1").arg(name)))); });
        check(QString("拼图的排列 %1").arg(name), window);
    }
    clickInCollage(tr("collage.copy"));
    check("复制了拼图", window);
    clickInCollage(tr("collage.arrangement.free"));
    check("自由摆", window);
    checkMessage("关闭拼图", tr("alert.dontSave"), [window] { window->close(); });
    QTRY_VERIFY(!collage::collageWindow());

    const QColor above = QColor::fromRgb(200, 40, 40);
    openCollage({solidPicture({300, 200}, above), solidPicture({300, 200}, Qt::blue)});
    collage::collageWindow()->resize(collage::collageWindow()->minimumSize());
    typeInCollage("spacing", "999");
    const QRect image = shownInCollage(above);
    const QPoint gap(image.center().x(), image.bottom() + 1);
    drag(collageCanvas(), gap, gap + QPoint(0, -30));
    check("单独调过间距", collage::collageWindow());
    checkMessage("统一间距", tr("collage.spacing.unify.accept"),
                 [this] { clickInCollage(tr("collage.spacing.unify").arg(999)); });
    verifyAllFit();
}

static const bool registered = registerTest<TextFitTest>();

#include "TextFitTest.moc"
