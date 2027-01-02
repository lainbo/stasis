#include "support/Fixture.h"

#include "ui/Appearance.h"
#include "ui/Panel.h"

#include <QHelpEvent>
#include <QWindow>

// 浮岛样式的面板四周的阴影。
class ShadowTest : public Fixture {
    Q_OBJECT

private slots:
    void islandPanelsCastShadows();
    void shadowsStayOffSelection();
    void shadowsFollowLook();
    void shadowsIgnoreMouse();
    void smallWindowsCastShadows();
    void pinShadowsFollowPanels();
};

// 截图窗口里浮岛样式的面板下面有阴影，左右两边的淡一些，收起以后不留痕迹。面板的边框因此可以淡一些。
void ShadowTest::islandPanelsCastShadows()
{
    const auto expectShadow = [this](const QWidget *panel) {
        QVERIFY(panel && panel->isVisible());
        finishFades(m_overlay);
        const int below = shadowAt(m_overlay, belowPanel(panel));
        const int beside = shadowAt(m_overlay, {panel->x() - 6, panel->geometry().center().y()});
        QVERIFY2(below >= 15 && beside >= 4 && beside < below,
                 qPrintable(QString("%1：下面 %2，左边 %3").arg(panel->objectName()).arg(below).arg(beside)));
    };
    // 选区在上面，字体列表在下面放得下。
    open({plainFrame()});
    drag(m_overlay, {100, 80}, {600, 200});
    expectShadow(toolbar());

    QTest::keyClick(m_overlay, Qt::Key_T);
    const auto *delayMenu = m_overlay->findChild<CaptureToolbar *>("delayMenu");
    expectShadow(delayMenu);
    const QPoint belowDelayMenu = belowPanel(delayMenu);
    QTest::keyClick(m_overlay, Qt::Key_T);
    QVERIFY(!delayMenu->isVisible());
    finishFades(m_overlay);
    // 工具栏的阴影也铺到这里一点，向下越来越淡。
    QVERIFY(shadowAt(m_overlay, belowDelayMenu) <= 3);

    QVERIFY(openTool(toolSpec(Tool::Text)));
    expectShadow(propertyBar());
    pointAt(variantButtons()[0]);
    expectShadow(outlineMenu());
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    expectShadow(fontList());

    // 上边的正中是边框。贴图的工具栏也有阴影，边框和截图窗口里的一样淡。
    const auto border = [this](const QWidget *panel) {
        const QPoint top = panel->mapTo(m_view, QPoint(panel->width() / 2, 0));
        return qGray(m_view->grab().toImage().pixel(top));
    };
    const int bar = border(toolbar());
    annotatePin(pinSelection(plainFrame(), QRect(300, 200, 200, 100)));
    finishFades(m_view);
    const int pinned = border(toolbar());
    QVERIFY2(bar == pinned && bar < 240, qPrintable(QString("截图窗口 %1，贴图 %2").arg(bar).arg(pinned)));
}

// 面板在选区外面时，阴影不盖到选区里，选区里看到的和要导出的一样。面板在选区里时，四周照样有阴影。
void ShadowTest::shadowsStayOffSelection()
{
    chooseAppearance("深色");
    open({plainFrame()});
    drag(m_overlay, {100, 80}, {600, 200});
    finishFades(m_overlay);
    QVERIFY(toolbar()->y() > 200);
    const int middle = toolbar()->geometry().center().x();
    QImage image = m_overlay->grab().toImage();
    // 选区下边往里 3 个点，离工具栏 11 个点。
    QCOMPARE(image.pixel(middle, 196), image.pixel(middle, 140));
    // 选区和工具栏之间有阴影。
    QVERIFY(shadowAt(m_overlay, {middle, toolbar()->y() - 3}) > 0);

    // 选区几乎铺满屏幕，工具栏只能放在选区里。
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    drag(m_overlay, {10, 10}, {790, 590});
    finishFades(m_overlay);
    QVERIFY(QRect(10, 10, 780, 580).contains(toolbar()->geometry()));
    image = m_overlay->grab().toImage();
    const QPoint below = belowPanel(toolbar());
    const QPoint above(below.x(), toolbar()->y() - 3);
    QVERIFY(qGray(image.pixel(below)) < qGray(image.pixel(300, 300)) - 15);
    QVERIFY(qGray(image.pixel(above)) < qGray(image.pixel(300, 300)));
}

// 深色外观的阴影更浓，经典样式没有阴影。截图时换了外观或样式，阴影马上跟着变。
void ShadowTest::shadowsFollowLook()
{
    const auto shadow = [this] { return shadowAt(m_overlay, belowPanel(toolbar())); };
    const int light = shadow();
    QVERIFY(repaintsEverythingChangedBy([] { FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark); }));
    const int dark = shadow();
    QVERIFY2(dark > light * 3 / 2, qPrintable(QString("浅色 %1，深色 %2").arg(light).arg(dark)));
    // 深色的面板外面有一圈半个点宽的黑线，在 Retina 屏幕上正好是一个像素。
    const QImage sharp = shown();
    const int edge = (toolbar()->geometry().bottom() + 1) * kScale;
    const auto gray = [&](int y) { return qGray(sharp.pixel(toolbar()->geometry().center().x() * kScale, y)); };
    QVERIFY2(gray(edge) < gray(edge + 1) - 20, qPrintable(QString("%1，%2").arg(gray(edge)).arg(gray(edge + 1))));
    QVERIFY(repaintsEverythingChangedBy([] { ui::setPanelTheme(ui::PanelTheme::Classic); }));
    QCOMPARE(shadow(), 0);
    ui::setPanelTheme(ui::PanelTheme::Island);
    QCOMPARE(shadow(), dark);

    chooseOption("通用", "经典");
    m_settings->close();
    openWithSelection();
    QCOMPARE(shadow(), 0);

    // 经典样式里换工具，二级菜单切换的中途四周也有边框，上边那一行比面板里面亮。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    finishFades(m_overlay);
    QVERIFY(openTool(toolSpec(Tool::Text)));
    const QPoint top = propertyBar()->geometry().topLeft() + QPoint(40, 0);
    const auto border = [&] {
        const QImage image = m_overlay->grab().toImage();
        return qGray(image.pixel(top)) - qGray(image.pixel(top + QPoint(0, 1)));
    };
    auto *motion =
        runningAnimation(m_overlay->findChild<QWidget *>(QString("stasisSlide%1").arg(int(ui::PanelLayer::Secondary)),
                                                         Qt::FindDirectChildrenOnly),
                         "stasisMotion");
    QVERIFY(motion);
    motion->setCurrentTime(motion->duration() / 2);
    QVERIFY2(border() > 20, qPrintable(QString::number(border())));
    finishFades(m_overlay);
    QVERIFY2(border() > 20, qPrintable(QString::number(border())));
}

// 阴影盖住的地方和没有阴影时一样，能从那里画标注、重新框选。
void ShadowTest::shadowsIgnoreMouse()
{
    // 像系统那样把鼠标交给窗口，由窗口决定是哪个控件的。
    const auto dragOnScreen = [this](const QPoint &from, const QPoint &to) {
        QWindow *window = m_overlay->windowHandle();
        QTest::mousePress(window, Qt::LeftButton, {}, from);
        QTest::mouseMove(window, (from + to) / 2);
        QTest::mouseMove(window, to);
        QTest::mouseRelease(window, Qt::LeftButton, {}, to);
        finishFades(m_overlay);
    };
    QPoint from = belowPanel(toolbar());
    QVERIFY(shadowAt(m_overlay, from) > 0);
    dragOnScreen(from, from + QPoint(100, 100));
    QCOMPARE(m_overlay->selection(), QRect(from, QSize(100, 100)));

    // 上下都放不下工具栏，它在选区里面。
    open({plainFrame()});
    drag(m_overlay, {40, 20}, {760, 580});
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    finishFades(m_overlay);
    from = QPoint(toolbar()->x() - 6, toolbar()->geometry().center().y());
    QVERIFY(m_overlay->selection().contains(from));
    const QImage blank = exported();
    dragOnScreen(from, {60, 300});
    QVERIFY(difference(exported(), blank) != "");
}

// 自己是一个小窗口的面板：提示、选色面板、贴图的工具栏和二级菜单、录屏条、长截图的工具栏和缩略图。它们的阴影在
// 另一个不接收鼠标的窗口里，跟着面板移动和收起，不盖到旁边的面板上。经典样式没有阴影。
void ShadowTest::smallWindowsCastShadows()
{
    const auto expectShadow = [](const QString &name, const QWidget *panel) {
        QVERIFY2(panel && panel->isVisible(), qPrintable(name));
        const int below = windowShadowAt(panel, {panel->width() / 2, panel->height() + 6});
        const int beside = windowShadowAt(panel, {-6, panel->height() / 2});
        // 阴影的窗口可能排在面板的上面，面板的边框上也不能有阴影。
        const int inside =
            std::max(windowShadowAt(panel, panel->rect().center()), windowShadowAt(panel, {0, panel->height() / 2}));
        QVERIFY2(below >= 15 && beside >= 4 && beside < below && inside == 0,
                 qPrintable(QString("%1：下面 %2，左边 %3，面板上 %4").arg(name).arg(below).arg(beside).arg(inside)));
        QVERIFY(shadowWindow(panel)->windowFlags().testFlag(Qt::WindowTransparentForInput));
    };
    // 小窗口里的那块面板。
    const auto panelIn = [](const QWidget *window) -> QWidget * {
        for (QWidget *child : window->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
            if (ui::isPanel(child))
                return child;
        }
        return nullptr;
    };
    const auto shadowCount = [] {
        return std::ranges::count_if(QApplication::topLevelWidgets(), [](const QWidget *window) {
            return window->isVisible() && window->objectName() == "panelShadow";
        });
    };

    QToolButton *arrows = buttonIn(toolbar(), "箭头");
    QHelpEvent help(QEvent::ToolTip, arrows->rect().center(), arrows->mapToGlobal(arrows->rect().center()));
    QApplication::sendEvent(arrows, &help);
    expectShadow("提示", panelIn(m_toolTip.get()));
    m_toolTip->hide();
    QCOMPARE(shadowCount(), 0);

    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QWidget *picker = openColorPicker();
    expectShadow("选色面板", panelIn(picker));
    picker->hide();
    QCOMPARE(shadowCount(), 0);
    m_view->activateWindow();

    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    // 贴图平时用系统给窗口的阴影。标注时工具栏和图片在同一个窗口里，面板有自己的阴影，就不要系统的那一圈。
    const auto hasSystemShadow = [pin] { return !pin->windowHandle()->flags().testFlag(Qt::NoDropShadowWindowHint); };
    QVERIFY(hasSystemShadow());
    annotatePin(pin);
    finishFades(pin);
    QVERIFY(!hasSystemShadow());
    expectShadow("贴图的工具栏", toolbar());
    // 二级菜单紧挨在工具栏下面，两块面板共用一个阴影的窗口，工具栏的阴影不盖到二级菜单上。
    QVERIFY(openTool(toolSpec(Tool::Pen)));
    finishFades(pin);
    expectShadow("贴图的二级菜单", propertyBar());
    QCOMPARE(windowShadowAt(toolbar(), propertyBar()->geometry().center() - toolbar()->pos()), 0);
    QCOMPARE(shadowCount(), 1);
    // 字体列表也一样。它在二级菜单上面，下边挨着二级菜单，看它左边的阴影。
    QVERIFY(openTool(toolSpec(Tool::Text)));
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    finishFades(pin);
    QVERIFY(fontList());
    QVERIFY(windowShadowAt(fontList(), {-6, fontList()->height() / 2}) >= 4);
    QCOMPARE(windowShadowAt(fontList(), fontList()->rect().center()), 0);
    QCOMPARE(shadowCount(), 1);
    closeTool();
    finishFades(pin);
    // 贴图移到哪里，阴影跟到哪里。
    pin->move(pin->pos() + QPoint(30, 20));
    expectShadow("移动后的工具栏", toolbar());
    // 深色外观的阴影更浓。换成经典样式就没有了。
    const auto below = [this] { return windowShadowAt(toolbar(), {toolbar()->width() / 2, toolbar()->height() + 6}); };
    const int light = below();
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Dark);
    QVERIFY2(below() > light * 3 / 2, qPrintable(QString("浅色 %1，深色 %2").arg(light).arg(below())));
    FakeAppearance::current->changeSystem(Qt::ColorScheme::Light);
    ui::setPanelTheme(ui::PanelTheme::Classic);
    QCOMPARE(shadowCount(), 0);
    QVERIFY(hasSystemShadow());
    ui::setPanelTheme(ui::PanelTheme::Island);
    expectShadow("换回浮岛的工具栏", toolbar());
    QVERIFY(!hasSystemShadow());
    // 标注完，工具栏收起，阴影也收起，图片又用系统的阴影。
    choosePinMenu(pin, "完成标注");
    finishFades(pin);
    QCOMPARE(shadowCount(), 0);
    QVERIFY(hasSystemShadow());
    pin->close();

    openRecorder({});
    expectShadow("录屏条", recordingBar());
    // 开始以后工具栏换了一块，阴影跟着新的。
    clickButton(recordingBar(), "开始录制");
    QCoreApplication::processEvents();
    expectShadow("录制时的录屏条", recordingBar());
    QCOMPARE(shadowCount(), 1);

    // 开始别的截图时录屏条收起，它的阴影也收起，剩下长截图的两块面板的。
    ScrollingPage page;
    startLongCapture(page);
    expectShadow("长截图的工具栏", scrollToolbar());
    QTRY_VERIFY(scrollWindow("scrollPreview"));
    expectShadow("长截图的缩略图", panelIn(scrollWindow("scrollPreview")));
    QCOMPARE(shadowCount(), 2);
}

// 贴图标注时，面板淡入、滑动和切换，另一个窗口里的阴影也和面板一起出现、一起消失。
void ShadowTest::pinShadowsFollowPanels()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 300, 100));
    annotatePin(pin);
    // animation 依次走到开头、中间和快要结束时，以及结束以后，工具栏坐标 pos 处的阴影有多浓。
    const auto follow = [this](QVariantAnimation *animation, const QPoint &pos) {
        QList<int> shadows;
        const int duration = animation->duration();
        for (const int time : {0, duration / 4, duration - 1, duration}) {
            animation->setCurrentTime(time);
            shadows.append(windowShadowAt(toolbar(), pos));
        }
        return shadows;
    };
    const auto text = [](const QList<int> &shadows) {
        QStringList numbers;
        for (const int shadow : shadows)
            numbers.append(QString::number(shadow));
        return numbers.join(u'，');
    };
    const auto appears = [](const QList<int> &shadows, int before) {
        return std::abs(shadows[0] - before) <= 1 && shadows[1] > before + 2 && shadows[3] >= before + 10
            && std::abs(shadows[3] - shadows[2]) <= 1;
    };
    const auto slide = [pin] {
        return runningAnimation(pin->findChild<QWidget *>(QString("stasisSlide%1").arg(int(ui::PanelLayer::Secondary)),
                                                          Qt::FindDirectChildrenOnly),
                                "stasisMotion");
    };

    auto *fade = runningAnimation(toolbar(), "stasisFade");
    QVERIFY(fade);
    QList<int> shadows = follow(fade, {toolbar()->width() / 2, toolbar()->height() + 6});
    QVERIFY2(appears(shadows, 0), qPrintable(text(shadows)));

    // 二级菜单滑入。它的下面原来有一点工具栏的阴影。
    const QPoint below(toolbar()->width() - 60, toolbar()->height() + 4 + 40 + 6);
    const int before = windowShadowAt(toolbar(), below);
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QCOMPARE(propertyBar()->geometry().bottom() + 6, toolbar()->pos().y() + below.y() - 1);
    shadows = follow(slide(), below);
    QVERIFY2(appears(shadows, before), qPrintable(text(shadows)));
    const int opened = shadows.last();

    // 换工具时，两块菜单都盖住的地方一直有阴影。
    QVERIFY(openTool(toolSpec(Tool::Text)));
    shadows = follow(slide(), below);
    for (const int shadow : shadows)
        QVERIFY2(std::abs(shadow - opened) <= 1, qPrintable(text(shadows)));

    // 收起时和菜单一起淡出。
    finishFades(pin);
    closeTool();
    shadows = follow(slide(), below);
    QVERIFY2(std::abs(shadows[0] - opened) <= 1 && shadows[1] < opened && std::abs(shadows[2] - before) <= 1
                 && shadows[3] == before,
             qPrintable(text(shadows)));
    pin->close();
}

static const bool registered = registerTest<ShadowTest>();

#include "ShadowTest.moc"
