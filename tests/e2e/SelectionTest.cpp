#include "support/Fixture.h"

#include <QClipboard>
#include <QCursor>
#include <QSignalSpy>

// 选区：框选、调整、后退和工具栏的位置。
class SelectionTest : public Fixture {
    Q_OBJECT

private slots:
    void exportKeepsScreenPixels();
    void selectionCanBeAdjusted_data() { selectionEdges_data(); }
    void selectionCanBeAdjusted();
    void selectionStaysOnScreen();
    void movingRepaintsOnlyChanges_data() { everyVariant_data(); }
    void movingRepaintsOnlyChanges();
    void windowCannotBeResized();
    void toolbarStaysVisible_data();
    void toolbarStaysVisible();
    void rightClickGoesBack();
    void rightClickKeepsAnnotations();
    void reselectingKeepsAnnotations();
    void outsideClickExtendsSelection_data();
    void outsideClickExtendsSelection();
    void outsideClickIsNotADrag();
    void rightClickLeavesLongCapture();
    void rightClickLeavesScrolling_data();
    void rightClickLeavesScrolling();
    void rightClickKeepsLongImage();
    void doubleClickCopies();
    void onlyOneScreenHasSelection();
};

void SelectionTest::exportKeepsScreenPixels()
{
    const auto frame = gradientFrame();
    open({frame});
    drag(m_overlay, {101, 83}, {334, 260});

    const QImage image = exported();
    QCOMPARE(image.size(), QSize(233, 177) * kScale);
    QCOMPARE(image.devicePixelRatio(), kScale);
    QCOMPARE(image.colorSpace(), QColorSpace(QColorSpace::DisplayP3));
    QCOMPARE(qRound(image.dotsPerMeterX() * 0.0254), kImageDpi);
    const QImage source = frame.image.copy(QRect(QPoint(101, 83) * kScale, image.size()));
    QVERIFY(changedPixels(source, image).isEmpty());
}

void SelectionTest::selectionCanBeAdjusted()
{
    QFETCH(QPoint, from);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    const auto frame = gradientFrame();
    open({frame});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));

    QTest::mouseMove(m_overlay, from);
    QCOMPARE(m_overlay->cursor().shape(), cursor);
    drag(m_overlay, from, from + QPoint(30, 20));
    const QImage source = frame.image.copy(QRect(expected.topLeft() * kScale, expected.size() * kScale));
    QCOMPARE(exported().size(), source.size());
    QVERIFY(changedPixels(source, exported()).isEmpty());
}

void SelectionTest::selectionStaysOnScreen()
{
    // 整个选区移到屏幕外时停在边上，大小不变。
    drag(m_overlay, kSelection.center(), kSelection.center() + QPoint(2000, 2000));
    QCOMPARE(exported().size(), kSelection.size() * kScale);
    // 右边拖到和左边重合时选区不消失。
    const QPoint corner(kScreenSize.width() - kSelection.width(), kScreenSize.height() - kSelection.height());
    const int middle = corner.y() + kSelection.height() / 2;
    drag(m_overlay, {corner.x(), middle}, {kScreenSize.width(), middle});
    QVERIFY(m_overlay->hasSelection());
}

// 选区很大时，每帧都重绘整个选区会跟不上屏幕的刷新。
void SelectionTest::movingRepaintsOnlyChanges()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    openWithSelection(gradientFrame());
    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    // 一部分在选区外面，拖动时会露出来或者被裁掉。
    draw(spec, {300, 180}, {630, 300});
    const auto follows = [this](const QPoint &from, const QPoint &to) {
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, from);
        const bool clean = repaintsEverythingChangedBy([&] { QTest::mouseMove(m_overlay, (from + to) / 2); });
        QCoreApplication::processEvents();
        m_monitor.painted = {};
        QTest::mouseMove(m_overlay, to);
        const bool painted = QTest::qWaitFor([this] { return !m_monitor.painted.isEmpty(); });
        const QRegion region = m_monitor.painted.value(m_overlay);
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, to);
        return clean && painted && !region.intersects(QRect(200, 150, 300, 150));
    };
    // 选了工具时拖动右边，标注还选中着。
    const QPoint edge(kSelection.x() + kSelection.width(), 350);
    QVERIFY(follows(edge, edge + QPoint(40, 0)));
    closeTool();
    QVERIFY(follows({150, 350}, {180, 370}));
    QCOMPARE(m_overlay->selection(), kSelection.adjusted(30, 20, 70, 20));
}

void SelectionTest::windowCannotBeResized()
{
    // 系统按这两个尺寸判断窗口能不能缩放。能缩放时，从屏幕边缘按下鼠标是在缩放截图窗口，不会框选。
    const QWindow *window = m_overlay->windowHandle();
    QCOMPARE(window->minimumSize(), kScreenSize);
    QCOMPARE(window->maximumSize(), kScreenSize);
}

void SelectionTest::toolbarStaysVisible_data()
{
    QTest::addColumn<QRect>("selection");
    QTest::addColumn<bool>("inside");
    QTest::newRow("下方放得下") << QRect(100, 80, 500, 300) << false;
    QTest::newRow("只有上方放得下") << QRect(100, 200, 500, 395) << false;
    QTest::newRow("上下都放不下") << QRect(1, 0, 799, 600) << true;
}

void SelectionTest::toolbarStaysVisible()
{
    QFETCH(QRect, selection);
    QFETCH(bool, inside);
    open({plainFrame()});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    QVERIFY(openTool(toolSpecs().first()));
    for (const QWidget *panel : QList<QWidget *>{toolbar(), propertyBar()}) {
        QVERIFY(panel->isVisible());
        QVERIFY(m_overlay->rect().contains(panel->geometry()));
        QCOMPARE(panel->geometry().intersects(selection), inside);
    }
    // 选区贴着屏幕上边时，尺寸标签显示在选区里面。
    const QImage screen = m_overlay->grab().toImage();
    const QRect labelInside(selection.topLeft() + QPoint(8, 8), QSize(20, 8));
    const QImage plain(labelInside.size(), screen.format());
    QImage expected = plain;
    expected.fill(screen.pixelColor(selection.x() + 200, selection.y() + 100));
    QCOMPARE(!changedPixels(expected, screen.copy(labelInside)).isEmpty(), inside);
}

void SelectionTest::rightClickGoesBack()
{
    constexpr QRect window(300, 200, 300, 200);
    const platform::ScreenFrame frame = gradientFrame();
    const auto openPicking = [&] {
        open({frame, plainFrame({kScreenSize.width(), 0})}, {{window, 0}});
        hover(m_overlay, {400, 300});
    };
    const auto isPicking = [this] {
        return m_overlay->isVisible() && !m_overlay->hasSelection() && !toolbar()->isVisible()
            && !propertyBar()->isVisible() && magnifier(m_overlay);
    };
    const auto rightClick = [](QWidget *widget, const QPoint &pos) {
        QTest::mouseClick(widget, Qt::RightButton, {}, pos);
    };

    // 点选了识别出的窗口，右键回到识别，马上又能看到鼠标下面的窗口；再按一次退出截图。
    openPicking();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    skipMotion();
    const QImage picking = shown();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), window);
    rightClick(m_overlay, {400, 300});
    QVERIFY(isPicking());
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    skipMotion();
    QCOMPARE(difference(shown(), picking), "");
    QCOMPARE(finished.count(), 0);
    rightClick(m_overlay, {400, 300});
    QCOMPARE(finished.count(), 1);
    QVERIFY(!m_overlay->isVisible());

    // 手动框选的区域也一样，在选区外面或者另一块屏幕上按也可以，打开的工具一起收起。
    for (const bool onOther : {false, true}) {
        openPicking();
        drag(m_overlay, {100, 80}, {600, 380});
        QVERIFY(openTool(toolSpec(Tool::Rectangle)));
        rightClick(onOther ? secondOverlay() : m_overlay, {20, 20});
        if (onOther)
            hover(m_overlay, {20, 20});
        QVERIFY(isPicking());
        drag(m_overlay, {100, 80}, {600, 380});
        QVERIFY(!propertyBar()->isVisible());
    }

    // 工具栏和二级菜单上的右键没有操作。
    QVERIFY(openTool(toolSpecs().first()));
    const QImage before = exported();
    for (QWidget *panel : QList<QWidget *>{toolbar(), propertyBar(), toolbar()->findChild<QToolButton *>()})
        rightClick(panel, {3, 3});
    QCOMPARE(exported(), before);
    QVERIFY(m_overlay->hasSelection() && propertyBar()->isVisible());

    // 按着左键框选到一半时按右键，放弃这个选区，再松开左键也不会留下什么。
    openPicking();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {100, 80});
    QTest::mouseMove(m_overlay, {250, 180});
    QVERIFY(m_overlay->hasSelection());
    rightClick(m_overlay, {250, 180});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {250, 180});
    QVERIFY(isPicking());
}

// 标注可能画了很久，不小心按到右键不能丢。
void SelectionTest::rightClickKeepsAnnotations()
{
    open({gradientFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const auto rightClickEverywhere = [this] {
        for (const QPoint &pos : {QPoint(250, 200), kSelection.center(), QPoint(20, 20)})
            QTest::mouseClick(m_overlay, Qt::RightButton, {}, pos);
        QTest::mouseClick(secondOverlay(), Qt::RightButton, {}, {20, 20});
    };
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    rightClickEverywhere();
    QCOMPARE(m_overlay->selection(), kSelection);
    QVERIFY(propertyBar()->isVisible());
    QCOMPARE(difference(exported(), drawn), "");

    // 画到一半时按了右键，接着画，结果和没有按过一样。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150});
    QTest::mouseMove(m_overlay, {240, 200});
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {240, 200});
    QTest::mouseMove(m_overlay, {300, 250});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 250});
    QCOMPARE(difference(exported(), drawn), "");

    // 正在写的文字也一样，之后接着写。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    clickAndType({400, 200}, "文");
    rightClickEverywhere();
    QVERIFY(textEditor());
    typeText("字");
    QCOMPARE(textEditor()->toPlainText(), "文字");

    // 标注都删掉以后，又可以用右键后退。
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {250, 200});
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(finished.count(), 0);
}

// 收起工具后在选区外按左键本来是重新框选，有标注时不能因此丢掉它们。
void SelectionTest::reselectingKeepsAnnotations()
{
    open({gradientFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    closeTool();
    const QImage drawn = exported();
    // 在另一块屏幕上点一下也没有作用，指针不提示可以框选。
    hover(secondOverlay(), {20, 20});
    QCOMPARE(secondOverlay()->cursor().shape(), Qt::ArrowCursor);
    QTest::mouseClick(secondOverlay(), Qt::LeftButton, {}, {20, 20});
    for (CaptureOverlay *overlay : {m_overlay, secondOverlay()}) {
        drag(overlay, {20, 20}, {60, 50});
        QCOMPARE(m_overlay->selection(), kSelection);
        QVERIFY(!secondOverlay()->hasSelection());
        QCOMPARE(difference(exported(), drawn), "");
    }
    // 选区仍然可以移动和调整。
    drag(m_overlay, {550, 330}, {560, 330});
    QCOMPARE(m_overlay->selection(), kSelection.translated(10, 0));
    drag(m_overlay, {110, 80}, {100, 80});
    QCOMPARE(m_overlay->selection(), kSelection.adjusted(0, 0, 10, 0));

    // 标注删掉以后又可以重新框选。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {250, 200});
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    hover(m_overlay, {20, 20});
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    drag(m_overlay, {20, 20}, {60, 50});
    QCOMPARE(m_overlay->selection(), QRect(20, 20, 40, 30));
    drag(secondOverlay(), {30, 30}, {90, 80});
    QCOMPARE(secondOverlay()->selection(), QRect(30, 30, 60, 50));
    QVERIFY(!m_overlay->hasSelection());
}

void SelectionTest::outsideClickExtendsSelection_data()
{
    QTest::addColumn<QPoint>("pos");
    QTest::addColumn<QRect>("extended");
    // 点到的像素也在选区里。只有一个方向在外面时，另一个方向不变。
    QTest::newRow("右") << QPoint(700, 200) << QRect(QPoint(100, 80), QPoint(700, 379));
    QTest::newRow("左") << QPoint(30, 200) << QRect(QPoint(30, 80), QPoint(599, 379));
    QTest::newRow("上") << QPoint(300, 20) << QRect(QPoint(100, 20), QPoint(599, 379));
    QTest::newRow("下") << QPoint(300, 500) << QRect(QPoint(100, 80), QPoint(599, 500));
    QTest::newRow("右下") << QPoint(700, 500) << QRect(QPoint(100, 80), QPoint(700, 500));
    QTest::newRow("左上") << QPoint(30, 20) << QRect(QPoint(30, 20), QPoint(599, 379));
    QTest::newRow("屏幕右边缘") << QPoint(799, 200) << QRect(QPoint(100, 80), QPoint(799, 379));
    // QTest 把 (0, 0) 当成没有指定位置。
    QTest::newRow("屏幕左边缘") << QPoint(0, 1) << QRect(QPoint(0, 1), QPoint(599, 379));
}

void SelectionTest::outsideClickExtendsSelection()
{
    QFETCH(QPoint, pos);
    QFETCH(QRect, extended);
    const platform::ScreenFrame frame = gradientFrame();
    const auto original = [&](const QRect &rect) {
        return frame.image.copy(QRect(rect.topLeft() * kScale, rect.size() * kScale));
    };
    openWithSelection(frame);
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mouseClick(m_overlay, Qt::LeftButton, {}, pos); }));
    QCOMPARE(m_overlay->selection(), extended);
    QCOMPARE(difference(exported(), original(extended)), "");

    // 有标注时也可以延长，标注留在原来的内容上。
    openWithSelection(frame);
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    closeTool();
    const QImage drawn = exported();
    hover(m_overlay, pos);
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, pos);
    QCOMPARE(m_overlay->selection(), extended);
    const QPoint offset = kSelection.topLeft() - extended.topLeft();
    QCOMPARE(difference(exported().copy(QRect(offset * kScale, drawn.size())), drawn), "");
}

// 在选区外按下以后，松开才知道是点击还是拖动。
void SelectionTest::outsideClickIsNotADrag()
{
    openWithSelection();
    // 按下时选区不变，手抖了几个像素仍然是点击。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {700, 200});
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::mouseMove(m_overlay, {702, 201});
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {702, 201});
    const QRect extended(QPoint(100, 80), QPoint(702, 379));
    QCOMPARE(m_overlay->selection(), extended);

    // 拖动是从按下的地方重新框选。用按键只移动了 1 像素也是拖动。
    drag(m_overlay, {20, 420}, {90, 500});
    QCOMPARE(m_overlay->selection(), QRect(20, 420, 70, 80));
    pressMouse(m_overlay, {300, 100});
    tapKey(m_overlay, Qt::Key_D, 2);
    tapKey(m_overlay, Qt::Key_S);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(300, 100, 2, 1));

    // 按着左键时用右键放弃了选区，松开左键不会再选中什么。
    openWithSelection();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {700, 200});
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {700, 200});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {700, 200});
    QVERIFY(!m_overlay->hasSelection());

    // 选了工具时，在选区外点击仍然属于工具。
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {700, 200});
    QCOMPARE(m_overlay->selection(), kSelection);
}

void SelectionTest::rightClickLeavesLongCapture()
{
    ScrollingPage page({5000, 5000});
    startLongCapture(page);
    const QImage frozen = page.screen().copy(QRect(kSelection.topLeft() * kScale, kSelection.size() * kScale));
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 600));

    // 还没有滚动过，没有东西会丢。回到识别时，显示的是原来定格的画面，长图和缩略图都收起。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, kSelection.center());
    QVERIFY(!m_overlay->hasSelection());
    QVERIFY(!m_overlay->findChild<QWidget *>("scrollPreview")->isVisible());
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QCOMPARE(difference(exported(), frozen), "");
    // 选区又可以调整了。
    drag(m_overlay, kSelection.center(), kSelection.center() + QPoint(50, 0));
    QCOMPARE(m_overlay->selection(), kSelection.translated(50, 0));

    // 可以重新开始长截图，只有新的内容，滚动方向沿用刚才选的。
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    page.sendFrame();
    page.scrollTo({200, 0});
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), QSize(1200, 600));
    QCOMPARE(difference(image, page.content(page.visible(kSelection.translated(50, 0), {}).adjusted(0, 0, 200, 0))),
             "");
}

void SelectionTest::rightClickLeavesScrolling_data()
{
    QTest::addColumn<bool>("stopped");
    QTest::newRow("正在滚动") << false;
    QTest::newRow("停下来以后") << true;
}

void SelectionTest::rightClickLeavesScrolling()
{
    QFETCH(bool, stopped);
    constexpr QRect window(300, 200, 300, 200);
    ScrollingPage page;
    open({{QRect({}, kScreenSize), page.screen()}, plainFrame({kScreenSize.width(), 0})}, {{window, 0}});
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QCursor::setPos(400, 300);
    QCoreApplication::processEvents();
    hover(m_overlay, {400, 300});
    skipMotion();
    const QImage picking = shown();
    drag(m_overlay, {100, 80}, {600, 380});
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    QVERIFY(!secondOverlay()->isVisible());
    page.sendFrame();
    outsideMenusClosed = false;
    // 滚动时点击落在下面的程序上。在别的屏幕上点右键和截图无关。
    FakeOutsideClicks::press(Qt::RightButton, {kScreenSize.width() + 10, 200});
    QVERIFY(scrollToolbar() && FakeOutsideClicks::reachedPage);
    if (stopped) {
        clickButton(scrollToolbar(), "长截图");
        QTest::mouseClick(m_overlay, Qt::RightButton, {}, {400, 300});
    } else {
        FakeOutsideClicks::press(Qt::RightButton, {400, 300});
        QVERIFY(!FakeOutsideClicks::reachedPage);
        // 截图窗口出现时右键还按着，松开不能再算一次后退。
        QTest::mouseRelease(m_overlay, Qt::RightButton, {}, {400, 300});
    }

    // 回到识别窗口的阶段，每块屏幕都能识别，截图界面重新接收键盘输入。
    QCOMPARE(finished.count(), 0);
    // 下面的程序弹出的菜单要关掉。
    QCOMPARE(outsideMenusClosed, !stopped);
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeOutsideClicks::current);
    QVERIFY(!FakeStream::current);
    QVERIFY(m_overlay->isVisible() && !m_overlay->hasSelection() && !toolbar()->isVisible());
    QVERIFY(secondOverlay()->isVisible());
    QVERIFY(QTest::qWaitForWindowActive(m_overlay));
    skipMotion();
    QCOMPARE(difference(shown(), picking), "");

    // 可以重新框选，长截图的按钮没有停在按下的样子，再开始时是新的一张。
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    page.sendFrame();
    QCOMPARE(stoppedLongCapture().size(), kSelection.size() * kScale);
    // 很快地连按两下，先退回，再退出。Qt 把第二次按下报告为双击。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {400, 300});
    QCOMPARE(finished.count(), 0);
    QTest::mouseDClick(m_overlay, Qt::RightButton, {}, {400, 300});
    QTest::mouseRelease(m_overlay, Qt::RightButton, {}, {400, 300});
    QCOMPARE(finished.count(), 1);
}

// 长图可能滚了很久，按右键只停下来，不丢掉它。
void SelectionTest::rightClickKeepsLongImage()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 300});
    const QImage expected = page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 300));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const auto rightClickPage = [this] {
        appActivated = false;
        outsideMenusClosed = false;
        FakeOutsideClicks::press(Qt::RightButton, {300, 200});
        QTest::mouseRelease(m_overlay, Qt::RightButton, {}, {300, 200});
        // 点的是下面的程序，要重新成为前台程序，关掉它弹出的菜单。
        QVERIFY(appActivated && outsideMenusClosed);
        QVERIFY(!scrollToolbar());
        QVERIFY(QTest::qWaitForWindowActive(m_overlay));
        QCOMPARE(m_overlay->selection(), kSelection);
    };
    rightClickPage();
    QCOMPARE(difference(exported(), expected), "");
    // 停下来以后按右键没有作用。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 200});
    QCOMPARE(difference(exported(), expected), "");
    // 可以接着滚动。
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    page.scrollTo({0, 500});
    rightClickPage();
    QCOMPARE(exported().size(), expected.size() + QSize(0, 200));

    // 画好标注以后才开始长截图，还没有滚动时也只是停下来，标注还在。
    ScrollingPage other;
    open({{QRect({}, kScreenSize), other.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    other.sendFrame();
    rightClickPage();
    QCOMPARE(difference(exported(), drawn), "");
    QCOMPARE(finished.count(), 0);
}

void SelectionTest::doubleClickCopies()
{
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const QPoint point = kSelection.center();
    // 选了工具时双击是在画标注。
    QVERIFY(openTool(toolSpecs().first()));
    doubleClick(m_overlay, point);
    QCOMPARE(finished.count(), 0);
    QTest::mouseClick(toolbar()->findChild<QToolButton *>(), Qt::LeftButton, {}, {10, 10});
    QVERIFY(!propertyBar()->isVisible());

    const QImage image = exported();
    doubleClick(m_overlay, point);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
}

void SelectionTest::onlyOneScreenHasSelection()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    CaptureOverlay *second = secondOverlay();
    QVERIFY(second);
    drag(m_overlay, {100, 80}, {400, 300});
    QVERIFY(m_overlay->hasSelection());
    drag(second, {100, 80}, {400, 300});
    QVERIFY(second->hasSelection());
    QVERIFY(!m_overlay->hasSelection());
}

static const bool registered = registerTest<SelectionTest>();

#include "SelectionTest.moc"
