#include "support/Fixture.h"

#include <QApplication>
#include <QCursor>
#include <QElapsedTimer>
#include <QVariantAnimation>
#include <QWheelEvent>

// 框选之前，预览鼠标所指的窗口和界面元素。
class PreviewTest : public Fixture {
    Q_OBJECT

private slots:
    void windowUnderMouseIsPreviewed();
    void previewShowsPositionAndSize();
    void elementUnderMouseIsPreviewed();
    void previewCanBeSelected();
    void previewDoesNotBlockDragging();
    void wheelChangesPreviewLevel();
    void tabSwitchesToWholeWindows();
    void slowProgramsDoNotBlockPreview();
    void fastAnswersDoNotFloodPrograms();
    void elementsAreLookedUpAgainWhileResting();
    void previewWorksOnEveryScreen();
    void previewGlidesBetweenTargets();
    void previewIgnoresPassedTargets();
    void clickSelectsWhatIsUnderMouse();
};

void PreviewTest::windowUnderMouseIsPreviewed()
{
    open({plainFrame()}, kWindows);
    // 重叠的地方是上面的窗口。
    hover(m_overlay, {400, 300});
    QCOMPARE(brightArea(), kFrontWindow);
    hover(m_overlay, {150, 300});
    QCOMPARE(brightArea(), kVisibleBackWindow);
    // 没有窗口的地方是整块屏幕。
    hover(m_overlay, {20, 20});
    QCOMPARE(brightArea(), QRect({}, kScreenSize));
    QVERIFY(!m_overlay->hasSelection());
    QVERIFY(!toolbar()->isVisible());

    // 从大到小、从小到大，动画的每一步都要重绘变过的地方。
    for (const QPoint &pos : {QPoint(400, 300), QPoint(150, 300)}) {
        QVERIFY(repaintsEverythingChangedBy([&] {
            hover(m_overlay, pos);
            skipMotion(20);
        }));
        QVERIFY(repaintsEverythingChangedBy([&] { skipMotion(60); }));
        QVERIFY(repaintsEverythingChangedBy([&] { skipMotion(); }));
    }
}

void PreviewTest::previewShowsPositionAndSize()
{
    // 只有位置不同的两个窗口，标签上的字也不同。
    const auto label = [this](const QRect &window) {
        open({plainFrame()}, {{window, 0}});
        hover(m_overlay, window.center());
        skipMotion();
        return m_overlay->grab(QRect(window.topLeft() - QPoint(0, 28), QSize(200, 26))).toImage();
    };
    const QImage first = label({100, 100, 300, 200});
    QVERIFY(first != label({130, 100, 300, 200}));
    QVERIFY(first != label({100, 100, 330, 200}));
    QCOMPARE(first, label({100, 100, 300, 200}));

    // 边框是蓝色，在范围的内侧，铺满屏幕的窗口也看得到。
    hover(m_overlay, {700, 500});
    skipMotion();
    const QColor corner = shown().pixelColor(1, kScreenSize.height() * kScale - 2);
    QVERIFY(corner.blue() > 200 && corner.red() < 100);
}

void PreviewTest::elementUnderMouseIsPreviewed()
{
    // 一打开就会问鼠标下面的元素，那时已经在这里。
    QCursor::setPos(kInPost);
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    // 程序回答之前先显示整个窗口。
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QCOMPARE(FakeFinder::current->processId, 22);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);

    // 移到旁边的头像上。
    constexpr QRect avatar(300, 420, 40, 40);
    hover(m_overlay, avatar.center());
    FakeFinder::current->answer({avatar, kPost, kPage});
    QCOMPARE(brightArea(), avatar);
    // 认不出元素时显示整个窗口。
    hover(m_overlay, {750, 450});
    FakeFinder::current->answer({});
    QCOMPARE(brightArea(), kVisibleBackWindow);
}

void PreviewTest::previewCanBeSelected()
{
    const auto frame = gradientFrame();
    open({frame}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    // 点的时候手抖了几个像素，也是选中预览的范围。
    drag(m_overlay, kInPost, kInPost + QPoint(3, 2));
    QCOMPARE(m_overlay->selection(), kPostText);
    QVERIFY(toolbar()->isVisible());
    const QRect pixels(kPostText.topLeft() * kScale, kPostText.size() * kScale);
    QCOMPARE(difference(exported(), frame.image.copy(pixels)), "");

    // 选中以后和手动框选的一样，可以调整，也不再预览别的窗口。
    drag(m_overlay, kPostText.topLeft(), kPostText.topLeft() - QPoint(20, 10));
    const QRect adjusted = kPostText.adjusted(-20, -10, 0, 0);
    QCOMPARE(m_overlay->selection(), adjusted);
    hover(m_overlay, {400, 300});
    turnWheel(m_overlay, {400, 300}, 1);
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    QCOMPARE(m_overlay->selection(), adjusted);

    // 放弃选区以后重新预览。
    open({plainFrame()}, kWindows);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {150, 150});
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(brightArea(), kVisibleBackWindow);
    // 窗口有一部分在屏幕外面，只选中屏幕上的部分。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {150, 150});
    QCOMPARE(m_overlay->selection(), kVisibleBackWindow);
}

void PreviewTest::previewDoesNotBlockDragging()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    // 从预览框里拖到外面，得到的是拖出来的范围。
    drag(m_overlay, kInPost, {500, 550});
    QCOMPARE(m_overlay->selection(), QRect(kInPost, QPoint(499, 549)));

    // 水平拖出去又松开，没有框住任何内容，不能选中预览的窗口。
    open({plainFrame()}, kWindows);
    hover(m_overlay, {150, 150});
    drag(m_overlay, {150, 150}, {300, 150});
    QVERIFY(!m_overlay->hasSelection());

    // 按住的时候程序才回答，松开选中的仍然是按下时看到的范围。
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, kInPost);
    QCOMPARE(m_overlay->selection(), kVisibleBackWindow);
}

void PreviewTest::wheelChangesPreviewLevel()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    // 有的元素和外面一层一样大，有的不包含里面的元素（浮在外面的菜单），有的范围是空的，都不算单独的一层。
    FakeFinder::current->answer({kPostText, kPostText, {}, kPost, QRect(130, 415, 20, 20), kPage, kBackWindow});
    // 网页内容区比窗口长，只框窗口里的部分。
    constexpr QRect visiblePage(110, 120, 600, 380);
    for (const QRect &expected : {kPost, visiblePage, kVisibleBackWindow, kVisibleBackWindow}) {
        turnWheel(m_overlay, kInPost, 1);
        QCOMPARE(brightArea(), expected);
    }
    for (const QRect &expected : {visiblePage, kPost, kPostText, kPostText}) {
        turnWheel(m_overlay, kInPost, -1);
        QCOMPARE(brightArea(), expected);
    }

    // 扩大以后鼠标在这个范围里移动，预览的范围不变，移到别的地方才重新识别。
    turnWheel(m_overlay, kInPost, 1);
    constexpr QRect avatar(300, 420, 40, 40);
    hover(m_overlay, avatar.center());
    FakeFinder::current->answer({avatar, kPost, kPage});
    QCOMPARE(brightArea(), kPost);
    turnWheel(m_overlay, avatar.center(), -1);
    QCOMPARE(brightArea(), avatar);
    turnWheel(m_overlay, avatar.center(), 1);
    constexpr QRect nextPost(120, 300, 170, 100);
    constexpr QRect nextText(130, 310, 100, 30);
    hover(m_overlay, nextText.center());
    FakeFinder::current->answer({nextText, nextPost, kPage});
    QCOMPARE(brightArea(), nextText);

    // 触摸板滑动得够远才换一层，松手以后的惯性滚动不算。
    const auto swipe = [&](int pixels, Qt::ScrollPhase phase) {
        const QPoint pos = nextText.center();
        QWheelEvent event(pos, m_overlay->mapToGlobal(pos), {0, pixels}, {0, pixels * 8}, Qt::NoButton, Qt::NoModifier,
                          phase, false);
        QApplication::sendEvent(m_overlay, &event);
    };
    swipe(10, Qt::ScrollUpdate);
    QCOMPARE(brightArea(), nextText);
    swipe(200, Qt::ScrollMomentum);
    QCOMPARE(brightArea(), nextText);
    swipe(35, Qt::ScrollUpdate);
    QCOMPARE(brightArea(), nextPost);

    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, nextText.center());
    QCOMPARE(m_overlay->selection(), nextPost);
}

void PreviewTest::tabSwitchesToWholeWindows()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    // 只识别窗口时不去问程序。
    const int count = FakeFinder::current->count;
    hover(m_overlay, kInPost + QPoint(5, 5));
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QTest::qWait(200);
    QCOMPARE(FakeFinder::current->count, count);

    QTest::keyClick(m_overlay, Qt::Key_Tab);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);

    // 切换之前问的，切换以后才回答。
    hover(m_overlay, kInPost);
    QTRY_VERIFY(FakeFinder::current->done);
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kVisibleBackWindow);
}

// 有的程序界面元素极多，回答一次要很久。
void PreviewTest::slowProgramsDoNotBlockPreview()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, {150, 150});
    // 还没有回答时，鼠标怎么移动都不再问，也不影响识别别的窗口。
    for (int i = 0; i < 200; ++i)
        hover(m_overlay, {150 + i, 150});
    QCOMPARE(FakeFinder::current->count, 1);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    hover(m_overlay, {400, 300});
    QCOMPARE(brightArea(), kFrontWindow);
    hover(m_overlay, kInPost);

    // 终于回答了，但是鼠标早就不在那里，直接问现在的位置。
    FakeFinder::current->answer({QRect(140, 140, 30, 30)});
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QTRY_COMPARE(FakeFinder::current->count, 2);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    // 鼠标还在找到的元素里，先显示它。
    hover(m_overlay, kInPost + QPoint(3, 3));
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);
    QTRY_COMPARE(FakeFinder::current->count, 3);

    // 鼠标已经移到另一个窗口，前一个窗口的回答不能用。
    hover(m_overlay, {400, 300});
    FakeFinder::current->answer({QRect(100, 100, 500, 390)});
    QCOMPARE(brightArea(), kFrontWindow);
    QTRY_COMPARE(FakeFinder::current->processId, 11);

    // 选好以后才回答，不影响选区。
    drag(m_overlay, {50, 50}, {200, 200});
    FakeFinder::current->answer({kFrontWindow});
    QCOMPARE(m_overlay->selection(), QRect(50, 50, 150, 150));
    QVERIFY(!FakeFinder::current->done);
}

// 浏览器马上回答大概的元素，再让网页慢慢算准确的。回答得快不代表算得完，问得太密，网页里没算完的会越积越多。
void PreviewTest::fastAnswersDoNotFloodPrograms()
{
    open({plainFrame()}, kWindows);
    QPoint pos(110, 150);
    QElapsedTimer timer;
    for (timer.start(); !timer.hasExpired(500);) {
        pos.rx() = pos.x() < 700 ? pos.x() + 1 : 110;
        hover(m_overlay, pos);
        if (FakeFinder::current->done)
            FakeFinder::current->answer({});
        QTest::qWait(1);
    }
    QVERIFY2(FakeFinder::current->count <= 11, qPrintable(QString::number(FakeFinder::current->count)));
    // 停下来的位置一定会问到。
    QTRY_COMPARE(FakeFinder::current->asked, pos);
}

// 网页第一次只给出大概的元素，准确的结果要再问一次才有；还没打开辅助功能的程序，过一会才有元素。
void PreviewTest::elementsAreLookedUpAgainWhileResting()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer({kPage});
    QCOMPARE(FakeFinder::current->count, 1);
    QTRY_COMPARE(FakeFinder::current->count, 2);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);

    // 鼠标一直不动时，问的次数越来越少，最后不再问。
    QElapsedTimer sinceLast;
    int count = 2;
    for (sinceLast.start(); !sinceLast.hasExpired(2500);) {
        QTest::qWait(10);
        if (!FakeFinder::current->done)
            continue;
        FakeFinder::current->answer(kPostElements);
        ++count;
        sinceLast.start();
    }
    QVERIFY(count <= 6);
}

void PreviewTest::previewWorksOnEveryScreen()
{
    // 窗口横跨两块屏幕，每块屏幕只框自己的部分。
    const int width = kScreenSize.width();
    constexpr QRect window(500, 100, 600, 300);
    open({plainFrame(), plainFrame({width, 0})}, {{window, 0}});
    CaptureOverlay *second = secondOverlay();
    hover(m_overlay, {700, 200});
    QCOMPARE(brightArea(), QRect(500, 100, 300, 300));
    // 键盘在哪块屏幕上都有效，和鼠标的位置无关。
    QTest::keyClick(second, Qt::Key_Tab);
    hover(second, {100, 200});
    QTest::mouseClick(second, Qt::LeftButton, {}, {100, 200});
    QCOMPARE(second->selection(), QRect(0, 100, 300, 300));

    // 一块屏幕上有了选区，另一块不再预览。
    hover(m_overlay, {20, 20});
    QVERIFY(brightArea().isEmpty());
}

// 换到另一个范围时平滑地移过去。大小不同的窗口之间瞬间切换，屏幕会一明一暗地闪。
void PreviewTest::previewGlidesBetweenTargets()
{
    // 刚打开时没有上一个范围，直接显示鼠标所在的窗口。
    QCursor::setPos(150, 300);
    open({plainFrame()}, kWindows);
    QCOMPARE(shownArea(), kVisibleBackWindow);

    // 换到小的窗口：从原来的范围开始，越来越小。
    hover(m_overlay, {400, 300});
    QRect last = kVisibleBackWindow;
    for (int time : {20, 50, 80}) {
        skipMotion(time);
        const QRect area = shownArea();
        QVERIFY(area != last && last.contains(area));
        QVERIFY(area != kFrontWindow && area.contains(kFrontWindow));
        last = area;
    }
    // 不用再动鼠标，很快就到。
    QTRY_COMPARE_WITH_TIMEOUT(shownArea(), kFrontWindow, 400);

    // 还没移到就换了方向，从现在的位置接着走，不跳回去。
    hover(m_overlay, {150, 300});
    skipMotion(40);
    const QRect halfway = shownArea();
    QVERIFY(halfway.contains(kFrontWindow) && halfway != kFrontWindow && halfway != kVisibleBackWindow);
    hover(m_overlay, {400, 300});
    skipMotion(0);
    const QRect turned = shownArea();
    QVERIFY(halfway.contains(turned) && turned != kFrontWindow);

    // 动画没播完就点击，选中的是要去的范围。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(shownArea(), kFrontWindow);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);
    QCursor::setPos(0, 0);
}

// 鼠标扫过一排按钮时，指到的一会是小按钮，一会是空隙后面的大容器。跟着每一个变，亮的地方就忽大忽小。
void PreviewTest::previewIgnoresPassedTargets()
{
    QCursor::setPos(400, 300);
    open({plainFrame()}, kWindows);
    QCOMPARE(shownArea(), kFrontWindow);

    QElapsedTimer timer;
    for (timer.start(); !timer.hasExpired(300);) {
        for (const QPoint &pos : {QPoint(150, 300), QPoint(400, 300)}) {
            hover(m_overlay, pos);
            QTest::qWait(5);
        }
    }
    QCOMPARE(shownArea(), kFrontWindow);
    // 经过别处又回来，停下以后也没有多余的动作。先画完鼠标移动时的变化。
    QCoreApplication::processEvents();
    m_monitor.painted = {};
    QTest::qWait(200);
    QVERIFY(m_monitor.painted.isEmpty());

    // 停在新的地方，很快就移过去。
    hover(m_overlay, {150, 300});
    QTRY_COMPARE_WITH_TIMEOUT(shownArea(), kVisibleBackWindow, 500);

    // 滚轮和 Tab 是明确的操作，不用等。
    hover(m_overlay, kInPost);
    // 先回答之前经过的位置，才会问现在的。
    FakeFinder::current->answer({});
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(FakeFinder::current->asked, kInPost);
    QCOMPARE(brightArea(), kPostText);
    const auto *motion = m_session->findChild<QVariantAnimation *>();
    turnWheel(m_overlay, kInPost, 1);
    QCOMPARE(motion->state(), QAbstractAnimation::Running);
    skipMotion();
    QTest::keyClick(m_overlay, Qt::Key_Tab);
    QCOMPARE(motion->state(), QAbstractAnimation::Running);
    QCursor::setPos(0, 0);
}

// 移过去马上点击，预览框还没跟上，选中的也是鼠标下面的，不会是上一个。
void PreviewTest::clickSelectsWhatIsUnderMouse()
{
    open({plainFrame()}, kWindows);
    hover(m_overlay, {150, 300});
    QCOMPARE(brightArea(), kVisibleBackWindow);
    hover(m_overlay, {400, 300});
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(shownArea(), kFrontWindow);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);

    // 程序还没回答新位置的元素：上一个位置的正文不在鼠标下面，外面的帖子还在。
    open({plainFrame()}, kWindows);
    hover(m_overlay, kInPost);
    FakeFinder::current->answer(kPostElements);
    QCOMPARE(brightArea(), kPostText);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {450, 430});
    QCOMPARE(m_overlay->selection(), kPost);
}

static const bool registered = registerTest<PreviewTest>();

#include "PreviewTest.moc"
