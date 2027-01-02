#include "support/Fixture.h"

#include <QApplication>
#include <QLabel>
#include <QSettings>

namespace {

// 鼠标停下来以后，最多等这么久就应该显示提示，单位是毫秒。
constexpr int kToolTipDelay = 2000;

} // namespace

// 鼠标停留时的提示。
class ToolTipTest : public Fixture {
    Q_OBJECT

private slots:
    void toolTipsExplainButtons();
    void toolTipsGetOutOfTheWay_data();
    void toolTipsGetOutOfTheWay();
    void toolTipsKeepPanelsVisible();
    void toolTipsShowWholeText();
    void toolTipsFollowAppearance();

private:
    // 现在显示的提示，没有时为空。
    static QWidget *toolTip();
    // 提示里的文字，依次是名称、快捷键和说明，没有的不算。有文字显示不全时换成说明问题的一句话。
    static QStringList toolTipTexts();
};

QWidget *ToolTipTest::toolTip()
{
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->objectName() == "toolTip" && window->isVisible())
            return window;
    }
    return nullptr;
}

QStringList ToolTipTest::toolTipTexts()
{
    QStringList texts;
    if (!toolTip())
        return texts;
    for (const QLabel *label : toolTip()->findChildren<QLabel *>()) {
        if (!label->isVisible())
            continue;
        const QRect area = label->contentsRect();
        const QSize needed =
            label->fontMetrics().boundingRect(QRect(0, 0, area.width(), 1000), Qt::TextWordWrap, label->text()).size();
        const bool isComplete = needed.width() <= area.width() && needed.height() <= area.height()
            && toolTip()->rect().contains(QRect(label->mapTo(toolTip(), QPoint()), label->size()));
        texts.append(isComplete ? label->text() : "显示不全：" + label->text());
    }
    return texts;
}

// 鼠标停在按钮上，旁边显示它的名称、快捷键和说明。
void ToolTipTest::toolTipsExplainButtons()
{
    // 工具栏两边留出地方，提示不用躲开屏幕的边。
    open({plainFrame()});
    drag(m_overlay, {180, 80}, {700, 380});

    // 在工具栏下面，和按钮的中间对齐，大小正好放下内容。
    const auto isBelow = [this](const QWidget *button) {
        const QRect area = onScreen(toolTip());
        return area.top() > onScreen(toolbar()).bottom()
            && std::abs(area.center().x() - onScreen(button).center().x()) <= 1
            && toolTip()->size() == toolTip()->sizeHint();
    };
    const QToolButton *arrow = buttonIn(toolbar(), "箭头");
    pointAt(arrow);
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"箭头", "1"}), kToolTipDelay);
    QVERIFY(isBelow(arrow));

    // 移到别的按钮上，马上换成它的，中间不消失，大小跟着变。
    const QToolButton *longCapture = buttonIn(toolbar(), "长截图");
    pointAt(longCapture);
    QVERIFY(toolTip());
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"长截图", "L", "自己滚动页面，看到的内容会拼成一张长图"}),
                              300);
    QVERIFY(isBelow(longCapture));
    const QToolButton *leave = buttonIn(toolbar(), "退出截图");
    pointAt(leave);
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"退出截图", "Esc"}), 300);
    QVERIFY(isBelow(leave));

    // 移到没有提示的地方就收起。
    pointAt(m_overlay);
    QTRY_VERIFY_WITH_TIMEOUT(!toolTip(), 500);

    // 只有说明，没有快捷键。
    openRecorder();
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()));
    // 离屏模式仍然把指针的移动发给已经收起的截图窗口，这里直接发给录屏的窗口。
    QTest::mouseMove(recordingBar()->window()->windowHandle(), buttonIn(recordingBar(), "GIF")->geometry().center());
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList({"GIF", "动图，没有声音，适合录几秒钟"}), kToolTipDelay);
}

void ToolTipTest::toolTipsGetOutOfTheWay_data()
{
    QTest::addColumn<std::function<void(ToolTipTest *)>>("act");
    const auto add = [](const char *name, const std::function<void(ToolTipTest *)> &act) {
        QTest::newRow(name) << act;
    };
    add("点击", [](ToolTipTest *test) { test->clickButton(test->toolbar(), "箭头"); });
    add("按键", [](ToolTipTest *test) { QTest::keyClick(test->m_overlay, Qt::Key_3); });
    add("滚动", [](ToolTipTest *test) { turnWheel(test->m_overlay, {300, 200}, 1); });
    add("截图结束", [](ToolTipTest *test) { test->m_session.reset(); });
}

// 开始操作以后，提示马上收起，不挡着画面。
void ToolTipTest::toolTipsGetOutOfTheWay()
{
    QFETCH(const std::function<void(ToolTipTest *)>, act);
    pointAt(m_overlay);
    pointAt(buttonIn(toolbar(), "箭头"));
    QTRY_VERIFY_WITH_TIMEOUT(toolTip(), kToolTipDelay);
    act(this);
    QVERIFY(!toolTip());
}

// 提示不挡住打开的二级菜单，也不超出屏幕。
void ToolTipTest::toolTipsKeepPanelsVisible()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    pointAt(buttonIn(toolbar(), "保存"));
    QTRY_VERIFY_WITH_TIMEOUT(toolTip(), kToolTipDelay);
    QVERIFY(onScreen(toolTip()).bottom() < onScreen(toolbar()).top());
    pointAt(propertyBar()->findChild<QToolButton *>("brush"));
    QTRY_VERIFY_WITH_TIMEOUT(onScreen(toolTip()).top() > onScreen(propertyBar()).bottom(), kToolTipDelay);

    // 画面分别在屏幕的最下面和最上面。选区很矮时，工具栏上面放不下提示。
    const QRect screen = m_overlay->screen()->geometry();
    const QPoint lowest(0, screen.height() - kScreenSize.height());
    for (const auto &[origin, selection] :
         {std::pair(lowest, QRect(1, 1, 798, 598)), std::pair(QPoint(), QRect(1, 1, 300, 4)),
          std::pair(QPoint(), QRect(700, 1, 99, 4))}) {
        open({plainFrame(origin)});
        drag(m_overlay, selection.topLeft(), selection.bottomRight());
        QVERIFY(openTool(toolSpec(Tool::Rectangle)));
        for (const QAbstractButton *button :
             QList<QAbstractButton *>{buttonIn(toolbar(), "箭头"), buttonIn(toolbar(), "复制"),
                                      variantButtons().first(), colorButtons().last()}) {
            // 工具栏的提示可能盖住二级菜单，真实系统里鼠标能穿过它，离屏模式不能，先等它收起。
            pointAt(m_overlay);
            QTRY_VERIFY_WITH_TIMEOUT(!toolTip(), kToolTipDelay);
            pointAt(button);
            const QString name = button->toolTip().section(u'\t', 0, 0);
            QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts().value(0), name, kToolTipDelay);
            QVERIFY2(screen.contains(onScreen(toolTip())), qPrintable(name));
        }
    }
}

// 说明太长时换行，每个字都看得到。
void ToolTipTest::toolTipsShowWholeText()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    const auto *smartMosaic = propertyBar()->findChild<QToolButton *>("smartMosaic");
    pointAt(smartMosaic);
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList{smartMosaic->toolTip()}, kToolTipDelay);
    QVERIFY(toolTip()->width() <= 320);

    // 名字中间没有可以换行的地方，也不当作网页的标签。
    const QString folder = QDir::toNativeSeparators("/录屏/<b>") + QString("a").repeated(60);
    QSettings().setValue("recording/directory", folder);
    openSettingsPage("录屏");
    pointAt(m_settings->findChild<QLabel *>("recordingDirectory"));
    QTRY_COMPARE_WITH_TIMEOUT(toolTipTexts(), QStringList{folder}, kToolTipDelay);
    QCOMPARE(toolTip()->findChild<QLabel *>()->textFormat(), Qt::PlainText);
}

void ToolTipTest::toolTipsFollowAppearance()
{
    const auto background = [this] {
        pointAt(m_overlay);
        pointAt(buttonIn(toolbar(), "箭头"));
        return QTest::qWaitFor([] { return toolTip(); }) ? qGray(toolTip()->grab().toImage().pixel(12, 2)) : -1;
    };
    QVERIFY(background() > 200);
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    const int dark = background();
    QVERIFY(dark >= 0 && dark < 70);
}

static const bool registered = registerTest<ToolTipTest>();

#include "ToolTipTest.moc"
