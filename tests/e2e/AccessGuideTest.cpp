#include "support/Fixture.h"

#include "app/Application.h"

#include <QApplication>
#include <QLabel>
#include <QMenu>

#include <algorithm>

// 打开系统设置里的权限页面以后，窗口旁边的步骤。
class AccessGuideTest : public Fixture {
    Q_OBJECT

private slots:
    void stepsStayBesideSystemSettings();
    void stepsFitOnNarrowScreen();
    void stepsLeaveSystemSettingsInFront();
    void stepsMatchTheSystem_data();
    void stepsMatchTheSystem();
    void screenStepsFollowTheAlert();
    void keyStepsFollowTheAlert();
    void stepsHideBehindOtherPrograms();
    void stepsEndWithSystemSettings();
    void stepsEndWhenSystemSettingsNeverOpens();
    void stepsCanBeClosed();
    void askingAgainStartsOver();

private:
    // 点菜单栏图标里的“允许识别窗口里的按钮和图片…”。
    void allowElements();
    // 系统设置显示在最前面，占着 place。
    static void showSystemSettings(const QRect &place = kSystemSettings);
    // 显示着的步骤，没有显示时为空。
    static QWidget *guide();
    // 上面写的每一步。
    static QStringList shownSteps();
    // 还没有消失的有几块，包括暂时收起的。
    static int guideCount();

    // 左边放不下步骤，右边放得下。
    static constexpr QRect kSystemSettings{40, 60, 340, 500};
};

void AccessGuideTest::allowElements()
{
    m_session.reset();
    // 前面的用例注册过全局快捷键，同一个不能注册两次。
    m_globalShortcuts.unregisterAll();
    const Application application;
    QAction *allow = nullptr;
    for (QWidget *window : QApplication::topLevelWidgets()) {
        const auto *menu = qobject_cast<QMenu *>(window);
        if (!menu || menu->parentWidget())
            continue;
        for (QAction *action : menu->actions()) {
            if (action->text() == "允许识别窗口里的按钮和图片…")
                allow = action;
        }
    }
    QVERIFY(allow);
    allow->trigger();
    QVERIFY(accessSettingsOpened);
}

void AccessGuideTest::showSystemSettings(const QRect &place)
{
    systemSettingsOpen = true;
    systemSettingsPlace = place;
    QTRY_VERIFY(guide());
}

QWidget *AccessGuideTest::guide()
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->objectName() == "accessGuide" && window->isVisible())
            return window;
    }
    return nullptr;
}

QStringList AccessGuideTest::shownSteps()
{
    QStringList steps;
    const QList<QLabel *> labels = guide()->findChildren<QLabel *>();
    for (int number = 1;; ++number) {
        // 编号后面是这一步的文字。
        const auto label = std::ranges::find(labels, QString::number(number), &QLabel::text);
        if (label == labels.end())
            return steps;
        steps.append((*std::next(label))->text());
    }
}

int AccessGuideTest::guideCount()
{
    const QWidgetList windows = QApplication::topLevelWidgets();
    return std::ranges::count(windows, "accessGuide", &QWidget::objectName);
}

// 右边放得下就在右边，放不下时在左边，窗口移动时跟着走，不盖住它。
void AccessGuideTest::stepsStayBesideSystemSettings()
{
    allowElements();
    // 系统设置还没有打开。
    QVERIFY(!guide());
    showSystemSettings();
    QVERIFY(guide()->x() > kSystemSettings.right());
    QCOMPARE(guide()->y(), kSystemSettings.y());

    const QRect moved(420, 200, 340, 500);
    systemSettingsPlace = moved;
    QTRY_VERIFY(guide()->geometry().right() < moved.left());
    QCOMPARE(guide()->y(), moved.y());
    QVERIFY(guide()->screen()->geometry().contains(guide()->geometry()));

    // 窗口快要移出屏幕时，步骤仍然看得全。
    systemSettingsPlace = QRect(40, 780, 340, 500);
    QTRY_VERIFY(guide()->x() > kSystemSettings.right());
    QVERIFY(guide()->screen()->geometry().contains(guide()->geometry()));
}

// 两边都放不下时盖住左边的侧栏，要点的开关和按钮都在右边。
void AccessGuideTest::stepsFitOnNarrowScreen()
{
    allowElements();
    const QRect wide(100, 60, 650, 500);
    showSystemSettings(wide);
    QVERIFY(guide()->screen()->geometry().contains(guide()->geometry()));
    QVERIFY(guide()->geometry().right() < wide.center().x());
}

// 步骤显示出来时，系统设置仍然在最前面，可以接着操作。
void AccessGuideTest::stepsLeaveSystemSettingsInFront()
{
    allowElements();
    showSystemSettings();
    QVERIFY(guide()->testAttribute(Qt::WA_ShowWithoutActivating));
    QVERIFY(guide()->windowFlags().testFlag(Qt::WindowDoesNotAcceptFocus));
}

void AccessGuideTest::stepsMatchTheSystem_data()
{
    QTest::addColumn<bool>("needsAdding");
    QTest::addColumn<QStringList>("steps");
    QTest::newRow("macOS 27.3") << true
                                << QStringList{"点左下角的“+”，选 Stasis", "点“覆盖系统保护”", "依次点完所有的“好”",
                                               "点“允许系统与App保护覆盖”", "输入密码"};
    QTest::newRow("更早的 macOS") << false << QStringList{"打开 Stasis 的开关"};
}

// macOS 27.3 起要自己添加 Stasis，再允许它识别所有程序。更早的只有一个开关。
void AccessGuideTest::stepsMatchTheSystem()
{
    QFETCH(bool, needsAdding);
    elementAccessNeedsAdding = needsAdding;
    allowElements();
    showSystemSettings();
    QTEST(shownSteps(), "steps");
}

void AccessGuideTest::screenStepsFollowTheAlert()
{
    m_session.reset();
    m_globalShortcuts.unregisterAll();
    Application application;
    QString alert;
    answerDialogs({answerMessage("取消", &alert)});
    application.startCapture(&CaptureSession::start);
    QVERIFY(alert.startsWith("截图需要录屏权限"));
    QCOMPARE(guideCount(), 0);

    answerDialogs({answerMessage("打开系统设置", &alert)});
    application.startCapture(&CaptureSession::start);
    showSystemSettings();
    QCOMPARE(shownSteps(), QStringList({"打开 Stasis 的开关", "点“退出并重新打开”"}));
}

void AccessGuideTest::keyStepsFollowTheAlert()
{
    openRecorder();
    QString alert;
    answerDialogs({answerMessage("取消", &alert)});
    clickButton(recordingBar(), "按键");
    QCOMPARE(guideCount(), 0);

    answerDialogs({answerMessage("打开系统设置", &alert)});
    clickButton(recordingBar(), "按键");
    showSystemSettings();
    QCOMPARE(shownSteps(), QStringList({"打开 Stasis 的开关", "点“退出并重新打开”"}));
}

// 换到别的程序时不挡着它，回到系统设置时再显示。
void AccessGuideTest::stepsHideBehindOtherPrograms()
{
    allowElements();
    showSystemSettings();
    systemSettingsPlace = {};
    QTRY_VERIFY(!guide());
    showSystemSettings();
    QVERIFY(guide());
}

void AccessGuideTest::stepsEndWithSystemSettings()
{
    allowElements();
    showSystemSettings();
    systemSettingsOpen = false;
    systemSettingsPlace = {};
    QTRY_COMPARE(guideCount(), 0);
}

// 系统设置没能打开，用户过了很久才因为别的事打开它，这时不再显示。
void AccessGuideTest::stepsEndWhenSystemSettingsNeverOpens()
{
    allowElements();
    QCOMPARE(guideCount(), 1);
    for (const QWidget *window : QApplication::topLevelWidgets()) {
        if (window->objectName() == "accessGuide")
            window->findChild<QTimer *>("accessGuideWait")->start(0);
    }
    QTRY_COMPARE(guideCount(), 0);
}

void AccessGuideTest::stepsCanBeClosed()
{
    allowElements();
    showSystemSettings();
    clickButton(guide(), "关闭");
    QTRY_COMPARE(guideCount(), 0);
}

// 又点了一次时，只有一块。
void AccessGuideTest::askingAgainStartsOver()
{
    allowElements();
    showSystemSettings();
    allowElements();
    QTRY_COMPARE(guideCount(), 1);
    QTRY_VERIFY(guide());
}

static const bool registered = registerTest<AccessGuideTest>();

#include "AccessGuideTest.moc"
