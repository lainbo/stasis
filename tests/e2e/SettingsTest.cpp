#include "support/Fixture.h"
#include "support/TextCheck.h"
#include "support/VoiceOver.h"

#include "settings/PageLayout.h"
#include "ui/Appearance.h"
#include "ui/ShortcutField.h"

#include <QApplication>
#include <QComboBox>
#include <QCursor>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRawFont>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTabBar>
#include <QTextLayout>
#include <QWheelEvent>

// 设置窗口，不包括快捷键和更新。
class SettingsTest : public Fixture {
    Q_OBJECT

private slots:
    void ownRulesCoverText();
    void ownRulesCanBeDeleted();
#ifdef Q_OS_WIN
    void ownRulesAreEasyToRead();
#endif
    void wrongRuleIsExplained_data();
    void wrongRuleIsExplained();
    void ownRulesScrollIntoView();
    void wheelScrollsSmoothly();
    void smoothedWheelStopsAtOnce();
    void settingsAreGrouped();
    void switchingTabCancelsChange();
    void everyGroupIsExplained();
    void settingsFitOnScreen();
    void pagesFillTheWindow();
    void pagesFillTheWindowInNewLanguage();
    void historyHintFollowsShortcut();
    void scrollingKeepsScreenshots_data();
    void scrollingKeepsScreenshots();
    void appearanceCanBeChosen();
    void voiceOverCanChooseAppearance();
    void openingAtLoginCanBeChosen();
    void openingAtLoginMayFail();
    void voiceOverCanChooseOpeningAtLogin();
    void aboutShowsProject();
    void wordingSuitsTheSystem();
    void settingsAreReadable_data();
    void settingsAreReadable();
    void closingSettingsLeavesFront();

private:
    // 打开着的页面或标签页里可以滚动的部分。
    QScrollArea *shownContent() const;
    // 同上，里面的文字，从上到下，不包括按钮。
    QStringList shownTexts() const;
    // 像拖动窗口的边缘那样改变大小。
    void resizeWindow(int width, int height) const;
    // 点左边菜单里的第 row 项。
    void clickMenu(int row) const;
    // 打开着的一页里，没有从侧栏右边一直排到窗口右边的标题、说明、标签和底板。
    QStringList misplacedParts() const;
    // 打开设置窗口里的“智能打码”。
    void openMosaicSettings() { openSettingsPage("智能打码"); }
    // 打开设置窗口里的“通用”，返回开机时自动启动的勾选框。
    QCheckBox *openLoginOption();
    // “智能打码”里的规则，从上到下，空着的也算。
    QList<QLineEdit *> ruleFields() const;
    // 点“添加规则”，再输入 rule。
    void addRule(const QString &rule);
    // 点 field 右边的“删除”。
    void deleteRule(const QLineEdit *field) const;
    // field 下面显示的问题，没有时为空。
    QString ruleProblem(const QLineEdit *field) const;
};

QScrollArea *SettingsTest::shownContent() const
{
    const auto areas = m_settings->findChildren<QScrollArea *>();
    return *std::ranges::find_if(areas, &QWidget::isVisible);
}

QStringList SettingsTest::shownTexts() const
{
    const QWidget *content = shownContent()->widget();
    QList<QLabel *> labels = content->findChildren<QLabel *>();
    labels.removeIf([](const QLabel *label) { return !label->isVisible(); });
    std::ranges::sort(labels, {}, [content](const QLabel *label) { return label->mapTo(content, QPoint()).y(); });
    QStringList texts;
    for (const QLabel *label : std::as_const(labels))
        texts.append(label->text());
    return texts;
}

void SettingsTest::resizeWindow(int width, int height) const
{
    m_settings->windowHandle()->resize(width, height);
    // 里层调整好以后外层才调整。
    for (int i = 0; i < 3; ++i)
        QCoreApplication::processEvents();
}

void SettingsTest::clickMenu(int row) const
{
    const auto *menu = m_settings->findChild<QListWidget *>();
    QTest::mouseClick(menu->viewport(), Qt::LeftButton, {}, menu->visualItemRect(menu->item(row)).center());
    finishFades(m_settings.get());
    QCoreApplication::processEvents();
}

QStringList SettingsTest::misplacedParts() const
{
    constexpr int left = 188 + settings::kMargin;
    QStringList misplaced;
    const auto check = [&](const QWidget *parent, int right) {
        const auto parts = parent->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
        const bool hasButton = std::ranges::any_of(
            parts, [](const QWidget *part) { return part->isVisible() && qobject_cast<const QPushButton *>(part); });
        const QWidget *title = parent->findChild<QLabel *>(Qt::FindDirectChildrenOnly);
        for (const QWidget *part : parts) {
            // 可以滚动的部分占满整页，检查的是它里面的内容。
            const bool isContainer =
                qobject_cast<const QScrollArea *>(part) || qobject_cast<const QStackedWidget *>(part);
            if (!part->isVisible() || isContainer)
                continue;
            const int start = part->mapTo(m_settings.get(), QPoint()).x();
            // 标题右边有按钮时，两个合起来排满一行。
            const bool starts = start == left || qobject_cast<const QPushButton *>(part);
            const bool ends = start + part->width() == right || (hasButton && part == title);
            if (!starts || !ends)
                misplaced.append(QString("%1 从 %2 到 %3，应该从 %4 到 %5")
                                     .arg(part->metaObject()->className())
                                     .arg(start)
                                     .arg(start + part->width())
                                     .arg(left)
                                     .arg(right));
        }
    };
    const int right = m_settings->width() - settings::kMargin;
    const QWidget *page = m_settings->findChild<QStackedWidget *>(Qt::FindDirectChildrenOnly)->currentWidget();
    check(page, right);
    // 滚动条在右边的空隙里，出现时里面的内容不变窄。
    for (const QScrollArea *area : page->findChildren<QScrollArea *>()) {
        if (area->isVisible())
            check(area->widget(), right);
    }
    return misplaced;
}

QList<QLineEdit *> SettingsTest::ruleFields() const
{
    QList<QLineEdit *> fields = m_settings->findChildren<QLineEdit *>();
    fields.removeIf([](const QLineEdit *field) { return !field->isVisible(); });
    std::ranges::sort(fields, {},
                      [this](const QLineEdit *field) { return field->mapTo(m_settings.get(), QPoint()).y(); });
    return fields;
}

void SettingsTest::addRule(const QString &rule)
{
    clickPushButton(m_settings.get(), "添加规则");
    // 光标已经在新的一行里，直接输入。
    QTest::qWait(0);
    auto *field = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    QVERIFY(field);
    QCOMPARE(field, ruleFields().last());
    QCOMPARE(field->text(), "");
    typeText(rule);
    QCOMPARE(field->text(), rule);
}

void SettingsTest::deleteRule(const QLineEdit *field) const
{
    clickPushButton(field->parentWidget(), "删除");
}

QString SettingsTest::ruleProblem(const QLineEdit *field) const
{
    const auto *problem = field->parentWidget()->findChild<QLabel *>("problem");
    if (!problem->isVisible())
        return {};
    return problem->width() >= problem->sizeHint().width() ? problem->text() : "显示不全：" + problem->text();
}

// 用户自己写的规则和内置的规则一起用。
void SettingsTest::ownRulesCoverText()
{
    openMosaicSettings();
    // 默认有一个例子。
    QCOMPARE(ruleFields().size(), 1);
    QCOMPARE(ruleFields().first()->text(), R"(工号[:：]\s*(\w+))");
    // 写错的规则不影响其他规则，前后多出的空格不算，没有匹配到的括号也不算。
    for (const QString &rule :
         {R"((没写完)", " 张小明|李雷 ", R"(工位(\d+)|设备\s*(emp-\d{6}))", R"(从(\S+)到(\S+)出差)", R"(v1\.0)"})
        addRule(rule);
    QCOMPARE(ruleFields().size(), 6);
    QTest::keySequence(m_settings.get(), QKeySequence::Close);

    struct Line {
        QString before;
        QString secret;
        QString after;
    };
    const QList<Line> lines{
        {"我的工号：", "E10086", " 已经登记好了"},
        {"负责人 ", "张小明", " 今天在公司上班"},
        {"接手的是 ", "李雷", " 明天在公司上班"},
        // 不区分大小写。
        {"借出设备 ", "EMP-204815", " 已经还给公司了"},
        // 几对括号都盖住，括号外面的留着。
        {"下周从", "苏州", "到广州出差三天"},
        {"下周从苏州到", "广州", "出差，一共三天"},
        {"联系邮箱 ", "zhang.wei@example.com", " 用于接收各种通知"},
    };
    const auto place = [](qsizetype line) { return QPoint(120, 110 + int(line) * 30); };
    QList<std::pair<QPoint, QString>> texts;
    for (const Line &line : lines)
        texts.append({place(texts.size()), line.before + line.secret + line.after});
    // 圆点前面加了 \，只匹配圆点。
    const QPoint version = place(texts.size());
    texts.append({version, "版本 v1x0 可以正常使用"});
    openWithSelection(textFrame(texts));
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "盖住了 9 处，漏掉的点一下补上");
    const QImage covered = exported();
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const auto &[before, secret, after] = lines[i];
        QVERIFY2(isCovered(partOf(covered, textArea(place(i), before, secret))), qPrintable(secret));
        const QRect start = textArea(place(i), {}, before.first(2));
        const QRect end = textArea(place(i), before + secret + after.chopped(3), after.last(3));
        QCOMPARE(partOf(covered, start), partOf(blank, start));
        QCOMPARE(partOf(covered, end), partOf(blank, end));
    }
    const QRect plain = textArea(version, {}, "版本 v1x0 可以正常使用");
    QCOMPARE(partOf(covered, plain), partOf(blank, plain));
}

// 规则都能删，包括默认的例子。删光以后留一个空的框，里面提示怎么写。
void SettingsTest::ownRulesCanBeDeleted()
{
    openMosaicSettings();
    const QString example = ruleFields().first()->text();
    addRule("张小明");
    deleteRule(ruleFields().first());
    QCOMPARE(ruleFields().size(), 1);
    QCOMPARE(ruleFields().first()->text(), "张小明");
    deleteRule(ruleFields().first());
    const auto isEmpty = [&] {
        const QList<QLineEdit *> fields = ruleFields();
        return fields.size() == 1 && fields.first()->text().isEmpty()
            && fields.first()->placeholderText() == "例如 " + example
            && !fields.first()->parentWidget()->findChild<QPushButton *>()->isVisible();
    };
    QTRY_VERIFY(isEmpty());
    // 已经有空的框时，添加规则就用它。
    clickPushButton(m_settings.get(), "添加规则");
    QVERIFY(isEmpty());
    QCOMPARE(QApplication::focusWidget(), ruleFields().first());

    // 重新打开以后，删掉的例子不会回来。
    openMosaicSettings();
    QVERIFY(isEmpty());
    openWithSelection(textFrame({{{120, 110}, "我的工号：E10086，负责人张小明"}}));
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "没有找到隐私信息，点文字盖住整行");

    // 在空的框里输入就是一条新规则，清空文字等于删掉。
    openMosaicSettings();
    QTest::mouseClick(ruleFields().first(), Qt::LeftButton);
    typeText("张小明");
    openMosaicSettings();
    QCOMPARE(ruleFields().first()->text(), "张小明");
    QTest::keyClick(ruleFields().first(), Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(ruleFields().first(), Qt::Key_Backspace);
    openMosaicSettings();
    QVERIFY(isEmpty());
}

#ifdef Q_OS_WIN
// 规则里的英文用 Consolas，中文和界面上的其他文字用同一种字体。
void SettingsTest::ownRulesAreEasyToRead()
{
    const auto familyOf = [](const QString &text, const QFont &font) {
        QTextLayout layout(text, font);
        layout.beginLayout();
        layout.createLine();
        layout.endLayout();
        return layout.glyphRuns().first().rawFont().familyName();
    };
    openMosaicSettings();
    const QFont font = ruleFields().first()->font();
    QCOMPARE(familyOf("EMP", font), "Consolas");
    QCOMPARE(familyOf("工号", font), familyOf("工号", QApplication::font()));
}
#endif

void SettingsTest::wrongRuleIsExplained_data()
{
    QTest::addColumn<QString>("rule");
    QTest::addColumn<QString>("problem");
    QTest::newRow("星号开头") << "*@corp.cn" << "不起作用：开头不能是 *，任意内容要写成 .*";
    QTest::newRow("括号没写完") << R"(工号(\d+)" << "不起作用：第 6 个字附近写错了，看看括号是否成对";
    QTest::newRow("位置在最前面") << R"((?<=\d+)号)" << "不起作用：第 1 个字附近写错了，看看括号是否成对";
    QTest::newRow("两边有斜杠") << R"(/EMP-\d{6}/)" << "两边不用加 /，只写中间的部分";
    QTest::newRow("斜杠后面有选项") << R"(/a\/b/gi)" << "两边不用加 /，只写中间的部分";
    QTest::newRow("正常的路径") << R"(/Users/\w+/)" << "";
    QTest::newRow("正常的规则") << R"(EMP-\d{6})" << "";
}

// 规则写错了，写完时在下面说明，再改就收起。
void SettingsTest::wrongRuleIsExplained()
{
    QFETCH(QString, rule);
    QFETCH(QString, problem);
    openMosaicSettings();
    addRule(rule);
    QLineEdit *field = ruleFields().last();
    // 还在输入时不打扰。
    QCOMPARE(ruleProblem(field), "");
    QTest::keyClick(field, Qt::Key_Return);
    QCOMPARE(ruleProblem(field), problem);
    QTest::keyClick(field, Qt::Key_End);
    QTest::keyClicks(field, "x");
    QCOMPARE(ruleProblem(field), "");
    QTest::keyClick(field, Qt::Key_Backspace);
    // 点空白处也算写完。
    QTest::mouseClick(m_settings.get(), Qt::LeftButton, {}, m_settings->rect().bottomLeft() + QPoint(3, -3));
    QCOMPARE(ruleProblem(field), problem);
    // 重新打开设置时，写错的规则还在，问题也还显示着。
    openMosaicSettings();
    QCOMPARE(ruleFields().last()->text(), rule);
    QCOMPARE(ruleProblem(ruleFields().last()), problem);
}

// 规则很多时可以滚动，刚添加的一行自动露出来。
void SettingsTest::ownRulesScrollIntoView()
{
    openMosaicSettings();
    const QSize size = m_settings->size();
    for (int i = 0; i < 20; ++i) {
        addRule(QString("规则%1").arg(i));
        const QLineEdit *field = ruleFields().last();
        QCOMPARE(field->visibleRegion().boundingRect(), field->rect());
    }
    QCOMPARE(m_settings->size(), size);
    const QScrollArea *area = shownContent();
    QVERIFY(area->widget()->height() > area->viewport()->height());
    QVERIFY(area->widget()->width() <= area->viewport()->width());
}

// 滚轮每转一格，页面平滑地滚到和原来一样远的地方，连着转几格时距离加在一起。还在滚的时候添加规则，新的一行照样露出来。
void SettingsTest::wheelScrollsSmoothly()
{
    openMosaicSettings();
    for (int i = 0; i < 20; ++i)
        addRule(QString("规则%1").arg(i));
    finishFades(m_settings.get());
    QScrollArea *area = shownContent();
    QScrollBar *bar = area->verticalScrollBar();
    const int notch = QApplication::wheelScrollLines() * bar->singleStep();
    const int start = bar->value();
    QVERIFY(start > 4 * notch);
    const QPoint blank = area->mapTo(m_settings.get(), QPoint(settings::kMargin / 2, area->height() / 2));

    turnWheel(m_settings.get(), blank, 1);
    auto *scroll = runningAnimation(area, "stasisMotion");
    QVERIFY(scroll);
    scroll->setCurrentTime(scroll->duration() / 2);
    QVERIFY(bar->value() < start && bar->value() > start - notch);
    turnWheel(m_settings.get(), blank, 1);
    turnWheel(m_settings.get(), blank, 1);
    QTRY_VERIFY_WITH_TIMEOUT(!runningAnimation(area, "stasisMotion"), 1000);
    QCOMPARE(bar->value(), start - 3 * notch);

    // 滚到头就停下。
    for (int i = 0; i < start / notch; ++i)
        turnWheel(m_settings.get(), blank, 1);
    QTRY_VERIFY_WITH_TIMEOUT(!runningAnimation(area, "stasisMotion"), 1000);
    QCOMPARE(bar->value(), 0);

    // 按住 Ctrl 时和原来一样，一下滚过一页。
    turnWheel(m_settings.get(), blank, -1, Qt::ControlModifier);
    QCOMPARE(bar->value(), bar->pageStep());
    QVERIFY(!runningAnimation(area, "stasisMotion"));

    turnWheel(m_settings.get(), blank, -1);
    addRule("新规则");
    QTest::qWait(400);
    const QLineEdit *field = ruleFields().last();
    QCOMPARE(field->visibleRegion().boundingRect(), field->rect());
}

// Mos 这样的软件已经把滚轮的一格拆成越来越慢的很多小段，页面跟着每一段走，它停下时页面也停下。
void SettingsTest::smoothedWheelStopsAtOnce()
{
    openSettingsPage("截图");
    resizeWindow(m_settings->width(), 400);
    QWidget *page = shownContent()->viewport();
    const QScrollBar *bar = shownContent()->verticalScrollBar();
    const QPoint center = page->rect().center();
    int scrolled = 0;
    for (const int pixels : {24, 18, 11, 6, 3, 1, 1}) {
        // Qt 在 macOS 上把每个像素算成 2 的角度。Mos 默认不模拟触摸板，没有滚动阶段。
        QWheelEvent event(center, page->mapToGlobal(center), {0, -pixels}, {0, -2 * pixels}, Qt::NoButton,
                          Qt::NoModifier, Qt::NoScrollPhase, false, Qt::MouseEventSynthesizedBySystem);
        QCoreApplication::sendEvent(page, &event);
        scrolled += pixels;
        QCOMPARE(bar->value(), scrolled);
    }
    QTest::qWait(300);
    QCOMPARE(bar->value(), scrolled);
}

// 左边选一类设置，右边再按标签页分开，不排成很长的一列。整个程序的设置在最前面，常用的在不常用的前面。
void SettingsTest::settingsAreGrouped()
{
    openSettings();
    const auto *menu = m_settings->findChild<QListWidget *>();
    QStringList names;
    for (int row = 0; row < menu->count(); ++row)
        names.append(menu->item(row)->text());
    QCOMPARE(names, (QStringList{"通用", "快捷键", "截图", "录屏", "工具栏", "智能打码", "备份", "更新", "关于"}));
    QCOMPARE(menu->currentItem()->text(), "通用");
    // 打开就能看到语言、自动启动和外观，不用再找别的页。
    QVERIFY(settingsOption("开机时自动启动"));
    QCOMPARE(chosenOptions(), (QStringList{"跟随系统", "简体中文", "浮岛"}));

    openShortcuts();
    menu = m_settings->findChild<QListWidget *>();
    QVERIFY(menu->mapTo(m_settings.get(), menu->rect().topRight()).x()
            < shortcutRow("截图")->mapTo(m_settings.get(), QPoint()).x());

    const QSize size = m_settings->size();
    const auto shows = [this](bool capture, bool tools) {
        return std::ranges::all_of(QStringList{"截图", "从剪贴板贴图", "历史截图", "恢复上次的选区",
                                               "翻到上一张截过的图", "长截图", "贴到屏幕上", "复制识别到的文字", "保存",
                                               "复制"},
                                   [&](const QString &name) { return showsShortcut(name) == capture; })
            && std::ranges::all_of(toolSpecs(),
                                   [&](const ToolSpec &spec) { return showsShortcut(spec.name()) == tools; });
    };
    QVERIFY(shows(true, false));
    openTab("标注");
    QVERIFY(shows(false, true));
    openTab("截图");
    QVERIFY(shows(true, false));
    QCOMPARE(m_settings->size(), size);
}

// 每组上面有标题和说明，里面的功能符合说明。
void SettingsTest::everyGroupIsExplained()
{
    openShortcuts();
    const auto labels = m_settings->findChildren<QLabel *>();
    QVERIFY(std::ranges::any_of(labels, [](const QLabel *label) {
        return label->isVisible() && label->text() == "点一下右边的输入框，然后按下新的快捷键。按 Esc 取消。";
    }));
    QCOMPARE(shownTexts(),
             (QStringList{"全局快捷键",
                          "在任何程序里都能用",
                          "截图",
                          "全屏截图",
                          "从剪贴板贴图",
                          "历史截图",
                          "开始截图后",
                          "不用先选截图区域就能用",
                          "恢复上次的选区",
                          "只框出整个窗口",
                          "选截图区域之前可用。按一下，不再框出窗口里的按钮和图片；再按一下恢复",
                          "截图里带上鼠标指针",
                          "翻到上一张截过的图",
                          "翻到下一张截过的图",
                          "处理截图",
                          "选好截图区域后可用。贴图、复制文字、保存和复制不选也能用，处理的是蓝框里的画面。",
                          "长截图",
                          "录屏",
                          "延时截图",
                          "贴到屏幕上",
                          "复制识别到的文字",
                          "保存",
                          "复制"}));

    // 有两行字的一行，下面还能再显示不能用的原因。
    changeShortcut("只框出整个窗口", Qt::Key_C);
    QCoreApplication::processEvents();
    const QStringList texts = shownTexts();
    const auto first = texts.indexOf("只框出整个窗口");
    QCOMPARE(texts.mid(first, 3),
             (QStringList{"只框出整个窗口", "选截图区域之前可用。按一下，不再框出窗口里的按钮和图片；再按一下恢复",
                          "“C”已用于“复制颜色”，请换一个"}));
    QCOMPARE(textProblems(shortcutRow("只框出整个窗口")), QStringList());

    openSettingsPage("工具栏");
    QCOMPARE(shownTexts(),
             (QStringList{"工具栏上的按钮", "拖动换位置，点一下移除。移除以后，快捷键仍然可用。", "可以添加的按钮",
                          "点一下加到最后，或者拖到上面想放的位置。"}));
}

void SettingsTest::switchingTabCancelsChange()
{
    openShortcuts();
    changeShortcut("长截图", Qt::Key_1);
    QVERIFY(!shortcutProblem("长截图").isEmpty());
    openTab("标注");
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    // 切换以后按的键不会改掉任何快捷键。
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_J);
    for (const ToolSpec &spec : toolSpecs())
        QCOMPARE(shownShortcut(spec.name()), spec.defaultShortcut.toString(QKeySequence::NativeText));
    openTab("截图");
    QCOMPARE(shownShortcut("长截图"), "L");
    QCOMPARE(shortcutProblem("长截图"), "");
}

// 窗口不跟着最长的一页变高，放不下的可以滚动，用户也可以自己拉高。
void SettingsTest::settingsFitOnScreen()
{
    openShortcuts();
    QVERIFY(m_settings->screen()->availableGeometry().contains(m_settings->frameGeometry()));
    QCOMPARE(m_settings->height(), 660);
    for (const auto &[tab, last] : {std::pair("截图", "复制"), std::pair("标注", "马赛克")}) {
        openTab(tab);
        QScrollArea *area = shownContent();
        for (const int height : {660, m_settings->minimumHeight()}) {
            m_settings->resize(m_settings->width(), height);
            QCoreApplication::processEvents();
            QVERIFY(area->widget()->width() <= area->viewport()->width());
            QCOMPARE(area->verticalScrollBar()->maximum(), area->widget()->height() - area->viewport()->height());
            area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
            const QWidget *row = shortcutRow(last);
            QCOMPARE(row->visibleRegion(), QRegion(row->rect()));
            // 按了不能用的键，最后一项下面的说明也看得到。
            startChanging(last);
            QTest::keyClick(m_settings->windowHandle(), Qt::Key_W);
            QCoreApplication::processEvents();
            const auto *problem = row->findChild<QLabel *>("problem");
            QCOMPARE(problem->visibleRegion(), QRegion(problem->rect()));
            QTest::keyClick(m_settings->windowHandle(), Qt::Key_Escape);
        }
    }
    openTab("截图");
    m_settings->resize(m_settings->width(), 1400);
    QCoreApplication::processEvents();
    QCOMPARE(shownContent()->verticalScrollBar()->maximum(), 0);
}

// 拉宽窗口时侧栏不动，每一页都跟着变宽。窗口不能比刚打开时更窄。
void SettingsTest::pagesFillTheWindow()
{
    openShortcuts();
    const int width = m_settings->width();
    const int height = m_settings->height();
    QCOMPARE(m_settings->windowHandle()->minimumWidth(), width);
    const auto sidebar = [&] { return m_settings->grab(QRect(0, 0, 188, height)).toImage(); };
    const int pages = m_settings->findChild<QListWidget *>()->count();
    for (int row = 0; row < pages; ++row) {
        resizeWindow(width, height);
        clickMenu(row);
        const QImage before = sidebar();
        const bool hasTabs = m_settings->findChild<QTabBar *>()->isVisible();
        for (const QString &tab : hasTabs ? QStringList{"截图", "标注"} : QStringList{QString()}) {
            if (!tab.isEmpty())
                openTab(tab);
            for (const int wide : {900, 1300, 800}) {
                resizeWindow(wide, height);
                QCOMPARE(misplacedParts().join('\n'), "");
                QCOMPARE(difference(sidebar(), before), "");
            }
        }
        // 窗口已经拉宽以后才打开的一页也一样。
        clickMenu((row + 1) % pages);
        resizeWindow(1300, height);
        clickMenu(row);
        QCOMPARE(misplacedParts().join('\n'), "");
        QCOMPARE(difference(sidebar(), before), "");
    }
}

// 拉宽窗口以后换语言，重新排好的每一页仍然占满窗口。
void SettingsTest::pagesFillTheWindowInNewLanguage()
{
    openSettingsPage("通用");
    resizeWindow(1000, 640);
    QTest::keyClick(m_settings->findChild<QComboBox *>("language"), Qt::Key_Up);
    QCoreApplication::processEvents();
    QCOMPARE(m_settings->windowTitle(), "Stasis settings");
    QCOMPARE(m_settings->size(), QSize(1000, 640));
    QCOMPARE(misplacedParts().join('\n'), "");
    for (int row = 0; row < m_settings->findChild<QListWidget *>()->count(); ++row) {
        clickMenu(row);
        QCOMPARE(misplacedParts().join('\n'), "");
    }
    QCOMPARE(m_settings->windowHandle()->minimumWidth(), 760);
}

// 说明里写的键跟着设置变。
void SettingsTest::historyHintFollowsShortcut()
{
    openSettingsPage("截图");
    // 两种留着的截图各有一段说明，看得出区别。
    QCOMPARE(
        shownTexts().mid(shownTexts().indexOf("历史截图"), 2),
        (QStringList{"历史截图",
                     "复制、保存或贴到屏幕上的截图会存在这台电脑上，退出 Stasis 以后还在。按“历史截图”的快捷键，或者从 "
                     "Stasis 的菜单里打开，点一张就能再复制一次。"}));
    const auto hint = [this] {
        const QStringList texts = shownTexts();
        return texts.at(texts.indexOf("接着改截过的图") + 1);
    };
    const auto change = [](const QKeySequence &shortcut) {
        Shortcuts::shared()->setShortcut(earlierCaptureCommand(), shortcut);
        QCoreApplication::processEvents();
    };
    QCOMPARE(hint(), "截图时按“,”翻到上一张，截图区域和标注都还能改。退出 Stasis 后清空，“历史截图”不受影响。");
    change(Qt::Key_F5);
    QCOMPARE(hint(), "截图时按“F5”翻到上一张，截图区域和标注都还能改。退出 Stasis 后清空，“历史截图”不受影响。");

    change({});
    const QString unset = "在“快捷键”里设好“翻到上一张截过的图”，截图时就能打开截过的图接着改。";
    QCOMPARE(hint(), unset);
    change(Qt::MetaModifier | Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::Key_F12);
    QCOMPARE(hint(),
             nativeKeys("截图时按“Ctrl+Cmd+Opt+Shift+F12”翻到上一张，截图区域和标注都还能改。退出 Stasis "
                        "后清空，“历史截图”不受影响。"));
    // 一行放不下时换行，不会截断。
    for (QLabel *label : shownContent()->findChildren<QLabel *>()) {
        if (label->text() == hint()) {
            // 在这一页的下面，不一定全部露在外面。
            shownContent()->ensureWidgetVisible(label);
            QVERIFY(label->height() >= 2 * label->fontMetrics().height());
            QVERIFY(label->height() >= label->heightForWidth(label->width()));
            QCOMPARE(label->visibleRegion(), QRegion(label->rect()));
        }
    }

    // 重新打开设置，也按现在的显示。
    change({});
    openSettingsPage("截图");
    QCOMPARE(hint(), unset);
}

void SettingsTest::scrollingKeepsScreenshots_data()
{
    QTest::addColumn<QString>("name");
    for (const char *name : {"archiveDays", "archiveLimit", "historyLimit"})
        QTest::newRow(name) << name;
}

// 滚动这一页时鼠标停在数量上，数量不变，页面接着滚。改小会马上删掉较早的截图，找不回来。
void SettingsTest::scrollingKeepsScreenshots()
{
    QFETCH(QString, name);
    const qint64 fiveDaysAgo = QDateTime::currentDateTime().addDays(-5).toMSecsSinceEpoch();
    const QString old = QDir(m_archiveDir).filePath(QStringLiteral("%1.png").arg(fiveDaysAgo));
    QVERIFY(QDir().mkpath(m_archiveDir));
    QVERIFY(gradientFrame().image.save(old));

    openSettingsPage("截图");
    auto *number = m_settings->findChild<QSpinBox *>(name);
    const int value = number->value();
    shownContent()->ensureWidgetVisible(number);
    const QScrollBar *bar = shownContent()->verticalScrollBar();
    const int place = bar->value();
    // 已经滚到最下面的往回滚。
    const int step = place < bar->maximum() ? -1 : 1;
    for (int i = 0; i < 6; ++i)
        turnWheel(m_settings.get(), number->mapTo(m_settings.get(), number->rect().center()), step);
    QCOMPARE(number->value(), value);
    QVERIFY(QFile::exists(old));
    QTRY_VERIFY_WITH_TIMEOUT(bar->value() != place, 1000);
    QVERIFY(!number->hasFocus());
}

void SettingsTest::appearanceCanBeChosen()
{
    const auto isDark = [this] {
        // 窗口等到事件循环才换颜色。
        QCoreApplication::processEvents();
        const QImage window = m_settings->grab().toImage();
        return qGray(window.pixel(window.width() - 5, window.height() - 5)) < 100;
    };
    // 默认跟随系统，系统换了就跟着换。
    openSettingsPage("通用");
    QCOMPARE(chosenOption(), "跟随系统");
    QVERIFY(!isDark());
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    QVERIFY(isDark());

    // 选好马上生效，不再跟着系统换。
    chooseAppearance("浅色");
    QVERIFY(!isDark());
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
    chooseAppearance("深色");
    QVERIFY(isDark());

    // 重新打开设置、重新启动 Stasis 以后还是选好的外观。
    openSettingsPage("通用");
    QCOMPARE(chosenOption(), "深色");
    QGuiApplication::styleHints()->unsetColorScheme();
    QVERIFY(!isDark());
    ui::applySavedColorScheme();
    QVERIFY(isDark());

    chooseAppearance("跟随系统");
    QVERIFY(!isDark());
    openSettingsPage("通用");
    QCOMPARE(chosenOption(), "跟随系统");
}

// 旁白选外观时不经过鼠标点击，也要马上生效。
void SettingsTest::voiceOverCanChooseAppearance()
{
    openSettingsPage("通用");
    toggleByVoiceOver(m_settings.get(), "深色");
    QCOMPARE(QGuiApplication::styleHints()->colorScheme(), Qt::ColorScheme::Dark);
    openSettingsPage("通用");
    QCOMPARE(chosenOption(), "深色");
    toggleByVoiceOver(m_settings.get(), "浅色");
    QCOMPARE(QGuiApplication::styleHints()->colorScheme(), Qt::ColorScheme::Light);
}

QCheckBox *SettingsTest::openLoginOption()
{
    openSettingsPage("通用");
    return settingsOption("开机时自动启动");
}

void SettingsTest::openingAtLoginCanBeChosen()
{
    const auto click = [](QCheckBox *button) {
        QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
    };
    QCheckBox *button = openLoginOption();
    QCOMPARE(button->text(), "开机时自动启动");
    QVERIFY(!button->isChecked());
    click(button);
    QVERIFY(button->isChecked());
    QCOMPARE(loginItemState, platform::LoginItem::On);
    button = openLoginOption();
    QVERIFY(button->isChecked());
    click(button);
    QVERIFY(!button->isChecked());
    QCOMPARE(loginItemState, platform::LoginItem::Off);

    // 设置窗口开着时，在系统设置里打开，回来以后显示的跟着变。
    QWindowSystemInterface::handleApplicationStateChanged<QWindowSystemInterface::SynchronousDelivery>(
        Qt::ApplicationInactive);
    loginItemState = platform::LoginItem::On;
    QWindowSystemInterface::handleApplicationStateChanged<QWindowSystemInterface::SynchronousDelivery>(
        Qt::ApplicationActive);
    QVERIFY(button->isChecked());
}

void SettingsTest::openingAtLoginMayFail()
{
    QCheckBox *button = openLoginOption();
    // 点一下勾选框，在弹出的提示里点 choice，返回提示的内容。
    const auto clickAndAnswer = [&](const QString &choice) {
        QString shown;
        answerDialogs({[&](QDialog *dialog) {
            auto *box = qobject_cast<QMessageBox *>(dialog);
            shown = box->text() + box->informativeText();
            clickPushButton(box, choice);
        }});
        QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
        return shown;
    };
    // 在系统设置里关掉过，只能到那里打开。
    loginItemDenied = true;
    QVERIFY(clickAndAnswer("取消").contains("系统设置"));
    QVERIFY(!button->isChecked());
    QVERIFY(!accessSettingsOpened);
    clickAndAnswer("打开系统设置");
    QVERIFY(!button->isChecked());
    QVERIFY(accessSettingsOpened);

    loginItemState = platform::LoginItem::Off;
    loginItemError = "签名无效";
    QVERIFY(clickAndAnswer("好").contains("签名无效"));
    QVERIFY(!button->isChecked());
}

// 旁白切换选项时不经过鼠标点击，也要马上生效。
void SettingsTest::voiceOverCanChooseOpeningAtLogin()
{
    QCheckBox *button = openLoginOption();
    toggleByVoiceOver(button);
    QVERIFY(button->isChecked());
    QCOMPARE(loginItemState, platform::LoginItem::On);
    toggleByVoiceOver(button);
    QVERIFY(!button->isChecked());
    QCOMPARE(loginItemState, platform::LoginItem::Off);

    // 没有成功时只提示一次，勾选框变回来。
    loginItemDenied = true;
    int prompts = 0;
    answerDialogs({[&](QDialog *dialog) {
        ++prompts;
        clickPushButton(dialog, "取消");
    }});
    toggleByVoiceOver(button);
    QCOMPARE(prompts, 1);
    QVERIFY(!button->isChecked());
    QCOMPARE(loginItemState, platform::LoginItem::Denied);
}

// “关于”里写着版本和项目的地址，点链接在浏览器里打开。
void SettingsTest::aboutShowsProject()
{
    openSettingsPage("关于");
    // 显示着的写着 text 的文字，没有时为空。显示不全的不算。
    const auto shown = [this](const QString &text) -> QLabel * {
        for (QLabel *label : m_settings->findChildren<QLabel *>()) {
            if (label->isVisible() && label->text().contains(text) && label->width() >= label->sizeHint().width())
                return label;
        }
        return nullptr;
    };
    QVERIFY(shown("版本 0.1.0"));

    // 图标是深色的底，中间是白色的画面。
    const QImage icon = m_settings->findChild<QLabel *>("appIcon")->grab().toImage();
    QVERIFY(qGray(icon.pixel(icon.rect().center())) > 200);
    QVERIFY(qGray(icon.pixel(icon.width() / 2, icon.height() / 8)) < 80);

    FakeBrowser browser;
    for (const auto &[text, url] : {
             std::pair("github.com/lainbo/stasis<", "https://github.com/lainbo/stasis"),
             std::pair("MIT", "https://github.com/lainbo/stasis/blob/main/LICENSE"),
             std::pair("查看列表", "https://github.com/lainbo/stasis/blob/main/README.zh-Hans.md#许可证"),
         }) {
        QLabel *link = shown(text);
        QVERIFY2(link, text);
        browser.opened.clear();
        QTest::mouseClick(link, Qt::LeftButton);
        QCOMPARE(browser.opened, QList{QUrl(url)});
    }
}

// 界面上不出现只有另一个系统才有的键和说法，按键写英文名，不用符号。
void SettingsTest::wordingSuitsTheSystem()
{
#ifdef Q_OS_WIN
    const QRegularExpression foreign("[⌘⌃⌥⇧⇥⌫⎋]|Cmd|Opt|菜单栏|程序坞|访达|登录项");
#else
    // 备份的说明里有 Windows 这个名字。
    const QRegularExpression foreign("[⌘⌃⌥⇧⇥⌫⎋]|Alt|Win(?!dows)|任务栏");
#endif
    const auto check = [&] {
        for (const QWidget *widget : QApplication::allWidgets()) {
            QStringList texts{widget->toolTip()};
            if (const auto *label = qobject_cast<const QLabel *>(widget))
                texts.append(label->text());
            if (const auto *button = qobject_cast<const QAbstractButton *>(widget))
                texts.append(button->text());
            for (const QString &text : std::as_const(texts))
                QVERIFY2(!text.contains(foreign), qPrintable(text));
        }
    };
    open({plainFrame()});
    hover(m_overlay, {30, 20});
    QVERIFY(magnifierText("originHint").startsWith("P"));
    check();
    openRecorder();
    check();
    openSettings();
    check();

    // 自动启动被系统关掉时，提示里说的位置也要对得上。
    loginItemDenied = true;
    QCheckBox *button = openLoginOption();
    answerDialogs({[&](QDialog *dialog) {
        check();
        clickPushButton(dialog, "取消");
    }});
    QTest::mouseClick(button, Qt::LeftButton, {}, QPoint(10, button->height() / 2));
}

void SettingsTest::settingsAreReadable_data()
{
    QTest::addColumn<QString>("appearance");
    for (const char *appearance : {"浅色", "深色"})
        QTest::newRow(appearance) << appearance;
}

// 图标、文字和按键的框在浅色和深色外观下都看得清。
void SettingsTest::settingsAreReadable()
{
    QFETCH(QString, appearance);
    chooseAppearance(appearance);
    // 窗口打开时鼠标不在它上面。
    QCursor::setPos(QGuiApplication::primaryScreen()->geometry().bottomRight());
    openShortcuts();
    openTab("标注");
    // 看得出现在是哪个标签页。
    const auto *tabs = m_settings->findChild<QTabBar *>();
    const QImage tabsImage = m_settings->grab(QRect(tabs->mapTo(m_settings.get(), QPoint()), tabs->size())).toImage();
    const auto tabColor = [&](int index) {
        return tabsImage.pixelColor(tabs->tabRect(index).center() - QPoint(40, 0));
    };
    QVERIFY(std::abs(qGray(tabColor(0).rgb()) - qGray(tabColor(1).rgb())) >= 15);
    const QImage image = shortcutRow("箭头")->grab().toImage();
    // 鼠标停在按键的框上时底色变化，看得出可以点。
    auto *field = shortcutRow("箭头")->findChild<ui::ShortcutField *>();
    QCursor::setPos(field->mapToGlobal(field->rect().center()));
    QTRY_VERIFY(field->grab().toImage().pixelColor(12, 12) != image.pixelColor(field->pos() + QPoint(12, 12)));
    startChanging("直线");
    const QImage recording = shortcutRow("直线")->grab().toImage();

    const auto darkness = [](const QColor &color) { return qGray(color.rgb()); };
    const int height = image.height();
    // 图标在最左边，名称在中间，按键的框在最右边。
    for (const QRect &part :
         {QRect(0, 0, 40, height), QRect(44, 0, 40, height), QRect(image.width() - 140, 0, 130, height)}) {
        const QColor plain = image.pixelColor(part.center().x(), 2);
        int contrast = 0;
        for (int y = part.top(); y <= part.bottom(); ++y) {
            for (int x = part.left(); x <= part.right(); ++x)
                contrast = std::max(contrast, std::abs(darkness(image.pixelColor(x, y)) - darkness(plain)));
        }
        QVERIFY2(contrast > 120, qPrintable(QString::number(contrast)));
    }
    QVERIFY(recording.pixelColor(0, 2) == image.pixelColor(0, 2));
}

void SettingsTest::closingSettingsLeavesFront()
{
    openSettings();
    frontLeft = false;
    QTest::keySequence(m_settings.get(), QKeySequence::Close);
    QVERIFY(!m_settings->isVisible());
    QVERIFY(frontLeft);
}

static const bool registered = registerTest<SettingsTest>();

#include "SettingsTest.moc"
