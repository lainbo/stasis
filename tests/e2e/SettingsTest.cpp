#include "support/Fixture.h"

#include "ui/Appearance.h"
#include "ui/ShortcutField.h"

#include <QApplication>
#include <QCursor>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRawFont>
#include <QRegularExpression>
#include <QScrollArea>
#include <QStyleHints>
#include <QTabBar>
#include <QTextLayout>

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
    void settingsAreGrouped();
    void switchingTabCancelsChange();
    void settingsFitOnScreen();
    void appearanceCanBeChosen();
    void openingAtLoginCanBeChosen();
    void openingAtLoginMayFail();
    void wordingSuitsTheSystem();
    void settingsAreReadable_data();
    void settingsAreReadable();
    void closingSettingsLeavesFront();

private:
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
        {"下周从", "上海", "到广州出差三天"},
        {"下周从上海到", "广州", "出差，一共三天"},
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
    const auto areas = m_settings->findChildren<QScrollArea *>();
    const QScrollArea *area = *std::ranges::find_if(areas, &QWidget::isVisible);
    QVERIFY(area->widget()->height() > area->viewport()->height());
    QVERIFY(area->widget()->width() <= area->viewport()->width());
}

// 左边选一类设置，右边再按标签页分开，不排成很长的一列。
void SettingsTest::settingsAreGrouped()
{
    openSettings();
    const auto *menu = m_settings->findChild<QListWidget *>();
    QCOMPARE(menu->count(), 7);
    QCOMPARE(menu->currentItem()->text(), "快捷键");
    QVERIFY(menu->mapTo(m_settings.get(), menu->rect().topRight()).x()
            < shortcutRow("截图")->mapTo(m_settings.get(), QPoint()).x());

    const QSize size = m_settings->size();
    const auto shows = [this](bool capture, bool tools) {
        return std::ranges::all_of(
                   QStringList{"截图", "固定上次复制的图片", "长截图", "固定在屏幕", "OCR 提取文字", "保存", "复制"},
                   [&](const QString &name) { return showsShortcut(name) == capture; })
            && std::ranges::all_of(toolSpecs(),
                                   [&](const ToolSpec &spec) { return showsShortcut(spec.name) == tools; });
    };
    QVERIFY(shows(true, false));
    openTab("标注");
    QVERIFY(shows(false, true));
    openTab("截图");
    QVERIFY(shows(true, false));
    QCOMPARE(m_settings->size(), size);
}

void SettingsTest::switchingTabCancelsChange()
{
    openSettings();
    changeShortcut("长截图", Qt::Key_1);
    QVERIFY(!shortcutProblem("长截图").isEmpty());
    openTab("标注");
    QCOMPARE(registeredShortcut(captureCommand()), captureCommand().defaultShortcut);
    // 切换以后按的键不会改掉任何快捷键。
    QTest::keyClick(m_settings->windowHandle(), Qt::Key_J);
    for (const ToolSpec &spec : toolSpecs())
        QCOMPARE(shownShortcut(spec.name), spec.defaultShortcut.toString(QKeySequence::NativeText));
    openTab("截图");
    QCOMPARE(shownShortcut("长截图"), "L");
    QCOMPARE(shortcutProblem("长截图"), "");
}

void SettingsTest::settingsFitOnScreen()
{
    openSettings();
    const QRect usable = m_settings->screen()->availableGeometry();
    QVERIFY(usable.contains(m_settings->frameGeometry()));
    const QSize size = m_settings->size();
    for (const auto &[tab, last] : {std::pair("截图", "显示鼠标指针"), std::pair("标注", "马赛克")}) {
        openTab(tab);
        const auto areas = m_settings->findChildren<QScrollArea *>();
        QScrollArea *area = *std::ranges::find_if(areas, &QWidget::isVisible);
        // 平时不用滚动，在下面显示一行说明时也不用。
        m_settings->resize(size);
        QCoreApplication::processEvents();
        startChanging(last);
        QTest::keyClick(m_settings->windowHandle(), Qt::Key_W);
        QVERIFY(!shortcutProblem(last).isEmpty());
        QCoreApplication::processEvents();
        QVERIFY(area->widget()->height() <= area->viewport()->height());
        // 窗口很矮时可以滚动到最后一项，不需要左右滚动。
        m_settings->resize(m_settings->minimumSize());
        QCoreApplication::processEvents();
        QVERIFY(area->widget()->height() > area->viewport()->height());
        QVERIFY(area->widget()->width() <= area->viewport()->width());
        area->ensureWidgetVisible(shortcutRow(last));
        QVERIFY(!shortcutRow(last)->visibleRegion().isEmpty());
    }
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
    openSettingsPage("外观");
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
    openSettingsPage("外观");
    QCOMPARE(chosenOption(), "深色");
    QGuiApplication::styleHints()->unsetColorScheme();
    QVERIFY(!isDark());
    ui::applySavedColorScheme();
    QVERIFY(isDark());

    chooseAppearance("跟随系统");
    QVERIFY(!isDark());
    openSettingsPage("外观");
    QCOMPARE(chosenOption(), "跟随系统");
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

// 界面上不出现只有另一个系统才有的键和说法。
void SettingsTest::wordingSuitsTheSystem()
{
#ifdef Q_OS_WIN
    const QRegularExpression foreign("[⌘⌃⌥⇧]|菜单栏|程序坞|访达|登录项");
#else
    const QRegularExpression foreign("Ctrl|Alt|Shift|任务栏");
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
    openSettings();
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
