#include "support/Fixture.h"

#include "capture/CopiedScreenshot.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QMenu>
#include <QSignalSpy>

// 固定在屏幕上的贴图。
class PinTest : public Fixture {
    Q_OBJECT

private slots:
    void pinAppearsInPlace_data();
    void pinAppearsInPlace();
    void middleClickElsewhereDoesNothing();
    void longCaptureCanBePinned_data();
    void longCaptureCanBePinned();
    void pinCanBeResized_data();
    void pinCanBeResized();
    void pinIsSharpAtFractionalScale_data();
    void pinIsSharpAtFractionalScale();
    void pinFollowsWindowMovedBySystem_data();
    void pinFollowsWindowMovedBySystem();
    void pinSizeIsLimited();
    void pinCanBeMoved();
    void pinFollowsMouseAcrossScreens_data();
    void pinFollowsMouseAcrossScreens();
    void pinEdgeFollowsMouseAcrossScreens();
    void wheelZoomsPinAtPointer();
    void modifiedWheelChangesPinOpacity();
    void middleClickResetsPin();
    void opacityIsShownWhileScrolling();
    void annotatingCanBeLeftFromMenu();
    void pinMenuCopiesAndSaves();
    void pinCanBeFlippedAndRotated();
    void doubleClickClosesPin();
    void pinCanBeClosedFromMenu_data();
    void pinCanBeClosedFromMenu();
    void copiedScreenshotCanBePinnedLater();
    void copiedPinCanBePinnedAgain();
    void copiedScreenshotOutlivesItsScreen();
};

void PinTest::pinAppearsInPlace_data()
{
    QTest::addColumn<bool>("middleClick");
    QTest::newRow("工具栏的按钮") << false;
    QTest::newRow("鼠标中键") << true;
}

void PinTest::pinAppearsInPlace()
{
    QFETCH(bool, middleClick);
    openWithSelection(gradientFrame());
    // 选了标注工具时也能固定，画好的标注一起固定。
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 200}, {420, 260});
    const QImage expected = exported();
    QGuiApplication::clipboard()->clear();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    if (middleClick)
        QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, {300, 150});
    else
        clickButton(toolbar(), "贴到屏幕上");
    QCOMPARE(finished.count(), 1);
    QTRY_VERIFY(!m_overlay->isVisible());
    QVERIFY(previousAppRestored);
    QVERIFY(QGuiApplication::clipboard()->image().isNull());
    // 截图界面销毁以后贴图还在，位置、大小和内容都和选区一样。
    m_session.reset();
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    QVERIFY(pin->isVisible());
    QCOMPARE(pin->geometry(), kSelection);
    QCOMPARE(difference(shownPin(pin), expected), "");

    // 可以同时有多张贴图。
    PinnedImage *second = pinSelection(plainFrame({}), QRect(20, 30, 100, 60));
    QCOMPARE(pins().size(), 2);
    QCOMPARE(second->geometry(), QRect(20, 30, 100, 60));
    QCOMPARE(pin->geometry(), kSelection);
}

// 点在工具栏上，或者选区在另一块屏幕上时，中键没有作用。
void PinTest::middleClickElsewhereDoesNothing()
{
    QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, toolbar()->geometry().topLeft() + QPoint(2, 2));
    QVERIFY(m_overlay->isVisible());
    QVERIFY(pins().isEmpty());

    screensCanJoin = false;
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})}, kWindows);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);
    QTest::mouseClick(secondOverlay(), Qt::MiddleButton, {}, {300, 200});
    QVERIFY(pins().isEmpty());
    QCOMPARE(m_overlay->selection(), kFrontWindow);
}

void PinTest::longCaptureCanBePinned_data()
{
    QTest::addColumn<int>("way");
    QTest::newRow("滚动时点按钮") << 0;
    QTest::newRow("滚动时按中键") << 1;
    QTest::newRow("停下来以后按中键") << 2;
}

void PinTest::longCaptureCanBePinned()
{
    QFETCH(int, way);
    // 还没有开始滚动时，其他程序里的中键和截图无关。
    QVERIFY(!FakeOutsideClicks::current);
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 1700});
    // 滚动时鼠标直接操作下面的网页，截图的窗口收不到点击。在别的屏幕上按中键没有作用。
    FakeOutsideClicks::press(Qt::MiddleButton, {kScreenSize.width() + 10, 200});
    QVERIFY(scrollToolbar());
    QVERIFY(pins().isEmpty());
    if (way == 0) {
        clickButton(scrollToolbar(), "贴到屏幕上");
    } else if (way == 1) {
        FakeOutsideClicks::press(Qt::MiddleButton, {300, 200});
        QVERIFY(!FakeOutsideClicks::reachedPage);
    } else {
        clickButton(scrollToolbar(), "长截图");
        QVERIFY(!FakeOutsideClicks::current);
        QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, {300, 200});
    }
    QVERIFY(!FakeOutsideClicks::current);
    QTRY_VERIFY(!scrollToolbar());
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    // 长图比屏幕高，缩小到整张都在屏幕里，比例不变。复制出来的仍然是原来的像素。
    QCOMPARE(pin->geometry(), QRect(kSelection.x(), 0, qRound(500 * 600 / 1150.0), 600));
    QCOMPARE(difference(copiedPin(pin), page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1700))), "");
}

void PinTest::pinCanBeResized_data()
{
    QTest::addColumn<QPoint>("from");
    QTest::addColumn<QPoint>("offset");
    QTest::addColumn<QRect>("expected");
    QTest::addColumn<Qt::CursorShape>("cursor");
    // 贴图是 (300, 200) 处的 200×100。放大到 1.5 倍，拖动的边或角对面的位置不变。
    const QPoint middle(100, 50);
    QTest::newRow("左上角") << QPoint(1, 1) << QPoint(-100, -50) << QRect(200, 150, 300, 150) << Qt::SizeFDiagCursor;
    QTest::newRow("右上角") << QPoint(198, 1) << QPoint(100, -50) << QRect(300, 150, 300, 150) << Qt::SizeBDiagCursor;
    QTest::newRow("左下角") << QPoint(1, 98) << QPoint(-100, 50) << QRect(200, 200, 300, 150) << Qt::SizeBDiagCursor;
    QTest::newRow("右下角") << QPoint(198, 98) << QPoint(100, 50) << QRect(300, 200, 300, 150) << Qt::SizeFDiagCursor;
    QTest::newRow("左边") << QPoint(1, middle.y()) << QPoint(-100, 0) << QRect(200, 175, 300, 150) << Qt::SizeHorCursor;
    QTest::newRow("右边") << QPoint(198, middle.y()) << QPoint(100, 0) << QRect(300, 175, 300, 150)
                          << Qt::SizeHorCursor;
    QTest::newRow("上边") << QPoint(middle.x(), 1) << QPoint(0, -50) << QRect(250, 150, 300, 150) << Qt::SizeVerCursor;
    QTest::newRow("下边") << QPoint(middle.x(), 98) << QPoint(0, 50) << QRect(250, 200, 300, 150) << Qt::SizeVerCursor;
}

void PinTest::pinCanBeResized()
{
    QFETCH(QPoint, from);
    QFETCH(QPoint, offset);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    PinnedImage *pin = pinSelection(gradientFrame(), QRect(300, 200, 200, 100));
    const QImage image = copiedPin(pin);
    hover(pin, from);
    QCOMPARE(pin->cursor().shape(), cursor);
    dragPin(pin, from, offset);
    QCOMPARE(pin->geometry(), expected);
    // 画面铺满新的大小。
    QCOMPARE(shownPin(pin).pixel(0, 0), image.pixel(0, 0));
    QCOMPARE(shownPin(pin).pixel(599, 299), image.pixel(399, 199));
    // 只改变显示的大小，图片的像素不变。拖回原来的大小后，显示也和原来一样。
    QCOMPARE(copiedPin(pin), image);
    dragPin(pin, from + QPoint(from.x() > 150 ? 100 : 0, from.y() > 75 ? 50 : 0), -offset);
    QCOMPARE(pin->size(), QSize(200, 100));
    QCOMPARE(difference(shownPin(pin), image), "");
}

void PinTest::pinIsSharpAtFractionalScale_data()
{
    QTest::addColumn<qreal>("scale");
    for (const int percent : {125, 150, 175})
        QTest::addRow("%d%%", percent) << percent / 100.0;
}

// 显示比例带小数时，窗口的大小取整后可能比图片多或少一个像素。图片仍然一个像素对一个像素地显示，不会发虚。
void PinTest::pinIsSharpAtFractionalScale()
{
    QFETCH(qreal, scale);
    platform::ScreenFrame frame = gradientFrame();
    frame.image = frame.image.copy({QPoint(), (QSizeF(kScreenSize) * scale).toSize()});
    frame.image.setDevicePixelRatio(scale);
    PinnedImage *pin = pinSelection(frame, QRect(101, 83, 233, 177));
    const QImage image = copiedPin(pin);

    QImage shown((QSizeF(pin->size()) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    shown.setDevicePixelRatio(scale);
    pin->render(&shown);
    const QRect common = shown.rect() & image.rect();
    QCOMPARE(difference(shown.copy(common), image.copy(common)), "");
}

void PinTest::pinFollowsWindowMovedBySystem_data()
{
    QTest::addColumn<bool>("annotating");
    QTest::newRow("平时") << false;
    QTest::newRow("标注时") << true;
}

// 改显示缩放或拔掉显示器时，系统会移动贴图的窗口，改变它的大小。
void PinTest::pinFollowsWindowMovedBySystem()
{
    QFETCH(bool, annotating);
    const QRect before(300, 200, 200, 100);
    PinnedImage *pin = pinSelection(gradientFrame(), before);
    const QImage image = copiedPin(pin);
    if (annotating)
        annotatePin(pin);
    const QRect window = pin->geometry();
    const QPoint moved(10, 50);
    pin->windowHandle()->setGeometry({moved, window.size() * 2});
    // 图片跟着窗口放大，仍然全部看得见。
    const QRect place(moved + (before.topLeft() - window.topLeft()) * 2, before.size() * 2);
    const QImage larger = image.scaled(place.size() * kScale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const auto shown = [&] {
        return shownPin(pin).copy({(place.topLeft() - pin->pos()) * kScale, place.size() * kScale});
    };
    QTRY_COMPARE_WITH_TIMEOUT(difference(shown(), larger), "", 500);
    if (annotating) {
        // 工具栏重新放好，标注画在鼠标的位置。
        QVERIFY(toolbar()->isVisible());
        QVERIFY(pin->rect().contains(toolbar()->geometry()));
        clickButton(toolbar(), "矩形");
        const QPoint start = place.topLeft() - pin->pos();
        drag(pin, start + QPoint(100, 50), start + QPoint(300, 150));
        QRect drawn;
        for (const QPoint &pixel : changedPixels(image, copiedPin(pin)))
            drawn |= QRect(pixel, QSize(1, 1));
        QCOMPARE(drawn, QRect(100, 50, 200, 100));
        return;
    }
    QCOMPARE(pin->geometry(), place);
    dragPin(pin, {200, 100}, {30, 20});
    QCOMPARE(pin->geometry(), place.translated(30, 20));
}

void PinTest::pinSizeIsLimited()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    // 缩到最小时仍然找得到，也拖得动。
    dragPin(pin, {199, 99}, {-1000, -1000});
    QCOMPARE(pin->geometry(), QRect(300, 200, 48, 24));
    dragPin(pin, {24, 12}, {10, 10});
    QCOMPARE(pin->geometry(), QRect(310, 210, 48, 24));
    // 再大系统就显示不了了。
    dragPin(pin, {47, 23}, {100000, 0});
    QCOMPARE(pin->size(), QSize(8192, 4096));

    // 本来就比最小的还小时，保持原来的大小，也拖得动。
    PinnedImage *thin = pinSelection(plainFrame(), QRect(100, 100, 200, 10));
    dragPin(thin, {199, 5}, {-150, 0});
    QCOMPARE(thin->geometry(), QRect(100, 100, 200, 10));
    dragPin(thin, {100, 5}, {0, 40});
    QCOMPARE(thin->geometry(), QRect(100, 140, 200, 10));
}

void PinTest::pinCanBeMoved()
{
    PinnedImage *pin = pinSelection(gradientFrame());
    const QImage image = shownPin(pin);
    hover(pin, {250, 150});
    QCOMPARE(pin->cursor().shape(), Qt::ArrowCursor);
    // 可以移出屏幕一部分，大小和内容不变。
    dragPin(pin, {250, 150}, {-200, 90});
    QCOMPARE(pin->geometry(), kSelection.translated(-200, 90));
    QCOMPARE(difference(shownPin(pin), image), "");
    // 松开以后，移动鼠标不再拖动它。其他键也不会拖动。
    hover(pin, {100, 100});
    QTest::mousePress(pin, Qt::MiddleButton, {}, {250, 150});
    QTest::mouseEvent(QTest::MouseMove, pin, Qt::MiddleButton, {}, {280, 180});
    QTest::mouseRelease(pin, Qt::MiddleButton, {}, {280, 180});
    QCOMPARE(pin->geometry(), kSelection.translated(-200, 90));
}

void PinTest::pinFollowsMouseAcrossScreens_data()
{
    QTest::addColumn<bool>("toSecond");
    QTest::addColumn<int>("grab");
    // grab 是抓在宽度的百分之几。靠边时，鼠标和贴图的中心在不同的时候越过边界。
    for (const int grab : {10, 50, 90}) {
        QTest::addRow("往 200%% 的屏幕拖，抓在 %d%%", grab) << true << grab;
        QTest::addRow("往 100%% 的屏幕拖，抓在 %d%%", grab) << false << grab;
    }
}

// 两块屏幕的缩放不同时，贴图换到另一块屏幕会变大或变小，但是一直在鼠标下面。
void PinTest::pinFollowsMouseAcrossScreens()
{
    QFETCH(bool, toSecond);
    QFETCH(int, grab);
    const SecondScreen second;
    const QRect selection(200, 100, 300, 150);
    PinnedImage *pin = pinSelection(plainFrame(toSecond ? QPoint() : QPoint(SecondScreen::kLeft, 0)), selection);
    QCOMPARE(SecondScreen::place(pin).size(), selection.size() * (toSecond ? 1 : 2));
    // 鼠标在贴图里的位置，单位是贴图宽和高的百分之一。
    const auto grabbed = [&](const QPoint &mouse) {
        const QRect place = SecondScreen::place(pin);
        return QPoint(qRound(100.0 * (mouse.x() - place.x()) / place.width()),
                      qRound(100.0 * (mouse.y() - place.y()) / place.height()));
    };
    const QRect before = SecondScreen::place(pin);
    const QPoint from = before.topLeft() + QPoint(before.width() * grab / 100, before.height() * 40 / 100);
    const QPoint to(toSecond ? 1600 : 300, 260);
    SecondScreen::moveMouse(pin, from, QEvent::MouseButtonPress);
    int switches = 0;
    constexpr int kSteps = 200;
    for (int step = 1; step <= kSteps; ++step) {
        const QScreen *screen = pin->screen();
        const QPoint mouse = from + (to - from) * step / kSteps;
        // 真正的鼠标每秒移动几百次，换屏幕后马上会有下一次移动。
        for (int i = 0; i < 2; ++i)
            SecondScreen::moveMouse(pin, mouse);
        switches += pin->screen() != screen;
        QVERIFY2(QRect(0, 0, 101, 101).contains(grabbed(mouse)), qPrintable(QString::number(step)));
        QVERIFY(std::abs(grabbed(mouse).y() - 40) <= 1);
        // 抓在右边时，有一段路贴图放在哪块屏幕上，中心都会落到另一块，要等鼠标再走远一点才换过去。
        if (grab <= 50)
            QVERIFY(std::abs(grabbed(mouse).x() - grab) <= 1);
    }
    SecondScreen::moveMouse(pin, to, QEvent::MouseButtonRelease);
    // 只换一次，不来回跳。
    QCOMPARE(switches, 1);
    QCOMPARE(SecondScreen::place(pin).size(), selection.size() * (toSecond ? 2 : 1));
    QVERIFY(std::abs(grabbed(to).x() - grab) <= 1);
}

// 贴图还在原来的屏幕，拖着的边已经到了另一块缩放不同的屏幕上。
void PinTest::pinEdgeFollowsMouseAcrossScreens()
{
    const SecondScreen second;
    PinnedImage *pin = pinSelection(plainFrame(), QRect(400, 100, 300, 150));
    const QPoint mouse(SecondScreen::kLeft + 100, 180);
    SecondScreen::moveMouse(pin, {699, 180}, QEvent::MouseButtonPress);
    SecondScreen::moveMouse(pin, mouse);
    SecondScreen::moveMouse(pin, mouse, QEvent::MouseButtonRelease);
    QCOMPARE(SecondScreen::place(pin).right(), mouse.x());
}

void PinTest::wheelZoomsPinAtPointer()
{
    const QRect place(300, 200, 300, 180);
    PinnedImage *pin = pinSelection(gradientFrame(), place);
    const QImage image = copiedPin(pin);
    const QPoint mouse(360, 320);
    turnWheel(pin, pin->mapFromGlobal(mouse), 1);
    QCOMPARE(pin->geometry(), QRect(288, 176, 360, 216));
    const QImage larger = image.scaled(pin->size() * kScale, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QCOMPARE(difference(shownPin(pin), larger), "");
    QCOMPARE(copiedPin(pin), image);
    turnWheel(pin, pin->mapFromGlobal(mouse), -1);
    QCOMPARE(pin->geometry(), place);
    QCOMPARE(difference(shownPin(pin), image), "");
    QCOMPARE(pin->windowOpacity(), 1.0);

    // 双指滑动时，手指离开触摸板后贴图就停在原处。
    const auto swipe = [&](int pixels, Qt::KeyboardModifiers modifiers, Qt::ScrollPhase phase) {
        QTest::wheelEvent(pin->windowHandle(), pin->mapFromGlobal(mouse), {0, pixels * 8}, {0, pixels}, modifiers,
                          phase);
    };
    swipe(-30, {}, Qt::ScrollUpdate);
    QCOMPARE(pin->geometry(), QRect(310, 220, 250, 150));
    swipe(-30, {}, Qt::ScrollMomentum);
    QCOMPARE(pin->geometry(), QRect(310, 220, 250, 150));
    QCOMPARE(pin->windowOpacity(), 1.0);

    // 缩放时还不够一格的滑动量不算进不透明度。
    swipe(-20, {}, Qt::ScrollUpdate);
    swipe(-10, Qt::ControlModifier, Qt::ScrollUpdate);
    QCOMPARE(qRound(pin->windowOpacity() * 100), 95);
    QCOMPARE(pin->geometry(), QRect(310, 220, 250, 150));

    turnWheel(pin, pin->mapFromGlobal(mouse), -100);
    QCOMPARE(pin->size(), QSize(40, 24));
    const QRect smallest = pin->geometry();
    turnWheel(pin, pin->mapFromGlobal(mouse), -1);
    QCOMPARE(pin->geometry(), smallest);
}

void PinTest::modifiedWheelChangesPinOpacity()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const auto percent = [&] { return qRound(pin->windowOpacity() * 100); };
    const QPoint center = pin->rect().center();
    QCOMPARE(percent(), 100);
    // 逐格往下滚，最低停在 10%，再往上滚能回到完全不透明。
    for (int expected = 95; expected >= 10; expected -= 5) {
        turnWheel(pin, center, -1, Qt::ControlModifier);
        QCOMPARE(percent(), expected);
    }
    turnWheel(pin, center, -10, Qt::ControlModifier);
    QCOMPARE(percent(), 10);
    QVERIFY(pin->isVisible());
    turnWheel(pin, center, 1, Qt::ControlModifier);
    QCOMPARE(percent(), 15);
    turnWheel(pin, center, 100, Qt::ControlModifier);
    QCOMPARE(percent(), 100);
    // 触摸板按滑动的距离算，松开手指后的惯性不算。
    const auto swipe = [&](Qt::ScrollPhase phase) {
        QTest::wheelEvent(pin->windowHandle(), center, {0, -320}, {0, -40}, Qt::ControlModifier, phase);
    };
    swipe(Qt::ScrollUpdate);
    QCOMPARE(percent(), 80);
    swipe(Qt::ScrollMomentum);
    QCOMPARE(percent(), 80);
    QCOMPARE(pin->geometry(), kSelection);
}

void PinTest::middleClickResetsPin()
{
    const QRect place(300, 200, 200, 100);
    PinnedImage *pin = pinSelection(gradientFrame(), place);
    const QImage image = copiedPin(pin);
    dragPin(pin, {199, 99}, {100, 50});
    turnWheel(pin, {75, 60}, -10, Qt::ControlModifier);
    QCOMPARE(pin->size(), QSize(300, 150));
    QCOMPARE(qRound(pin->windowOpacity() * 100), 50);
    QTest::mouseClick(pin, Qt::MiddleButton, {}, {75, 60});
    QCOMPARE(pin->geometry(), place.translated(25, 20));
    QCOMPARE(pin->windowOpacity(), 1.0);
    QVERIFY(!pin->findChild<QLabel *>("opacity")->isVisible());
    QCOMPARE(difference(shownPin(pin), image), "");

    // 重置缩放时保留按住 Shift 拉伸后的形状。
    dragPin(pin, {199, 50}, {100, 0}, Qt::ShiftModifier);
    const QImage stretched = copiedPin(pin);
    turnWheel(pin, {150, 50}, 2);
    QCOMPARE(pin->size(), QSize(432, 144));
    QTest::mouseClick(pin, Qt::MiddleButton, {}, {216, 72});
    QCOMPARE(pin->size(), QSize(300, 100));
    QCOMPARE(copiedPin(pin), stretched);
}

// 调不透明度时，贴图左上角显示现在的数值，停下几秒后消失。
void PinTest::opacityIsShownWhileScrolling()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const QPoint center = pin->rect().center();
    const auto *label = pin->findChild<QLabel *>("opacity");
    QVERIFY(label);
    QVERIFY(!label->isVisible());
    turnWheel(pin, center, -10, Qt::ControlModifier);
    QVERIFY(label->isVisible());
    QCOMPARE(label->text(), "不透明度：50%");
    // 贴图很透明时，数值仍然看得清，也不挡住对贴图的操作。
    turnWheel(pin, center, -10, Qt::ControlModifier);
    QCOMPARE(label->text(), "不透明度：10%");
    QCOMPARE(qRound(pin->windowOpacity() * 100), 10);
    QCOMPARE(label->window()->windowOpacity(), 1.0);
    QVERIFY(label->window()->windowFlags().testFlag(Qt::WindowTransparentForInput));
    const auto inCorner = [&](const QPoint &corner) {
        return QRect(corner, QSize(12, 12)).contains(onScreen(label).topLeft());
    };
    QVERIFY(inCorner(pin->geometry().topLeft()));
    // 贴图移动时跟着走。左上角在屏幕外时，留在看得见的部分里。
    dragPin(pin, {250, 150}, {40, 30});
    QVERIFY(label->isVisible());
    QVERIFY(inCorner(pin->geometry().topLeft()));
    dragPin(pin, {250, 150}, {-240, 0});
    QVERIFY(pin->x() < 0);
    QVERIFY(inCorner({0, pin->y()}));
    QTRY_VERIFY_WITH_TIMEOUT(!label->isVisible(), 4000);
    // 标注时贴图完全不透明，不再显示之前的数值。
    turnWheel(pin, center, 1, Qt::ControlModifier);
    QVERIFY(label->isVisible());
    annotatePin(pin);
    QVERIFY(!label->isVisible());
}

// 标注时双击不关闭贴图，右键菜单里可以退出标注。
void PinTest::annotatingCanBeLeftFromMenu()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const QImage blank = copiedPin(pin);
    annotatePin(pin);
    clickAndType({250, 200}, "文字");
    choosePinMenu(pin, "完成标注");
    QVERIFY(!toolbar()->isVisible());
    QCOMPARE(pin->geometry(), kSelection);
    QVERIFY(copiedPin(pin) != blank);
    // 退出以后，双击又能关闭贴图。
    const QPointer<PinnedImage> closed = pin;
    QTest::mouseDClick(pin, Qt::LeftButton, {}, pin->rect().center());
    QTRY_VERIFY(!closed);
}

void PinTest::pinMenuCopiesAndSaves()
{
    PinnedImage *pin = pinSelection(gradientFrame());
    const QImage image = m_overlay->selectedImage();
    // 不透明度和显示的大小不影响复制和保存的图片。
    pin->setWindowOpacity(0.5);
    dragPin(pin, {499, 299}, {-250, -150});
    QCOMPARE(copiedPin(pin), image);

    QTemporaryDir directory;
    const QString path = directory.filePath("贴图.png");
    previousAppRestored = false;
    QTimer::singleShot(0, this, [&] {
        auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    choosePinMenu(pin, "保存图片…");
    QVERIFY(QTest::qWaitFor([&] { return previousAppRestored; }));
    QThreadPool::globalInstance()->waitForDone();
    QImage saved = QImage(path).convertToFormat(image.format());
    saved.setDevicePixelRatio(kScale);
    QCOMPARE(saved, image);
    QCOMPARE(saved.dotsPerMeterX(), image.dotsPerMeterX());
    QVERIFY(pin->isVisible());
}

void PinTest::pinCanBeFlippedAndRotated()
{
    const QRect selection(300, 200, 200, 101);
    PinnedImage *pin = pinSelection(gradientFrame(), selection);
    const QImage image = copiedPin(pin);
    const int right = image.width() - 1;
    const int bottom = image.height() - 1;
    // 每个像素都要到它该去的地方，图片的缩放比例、DPI 和色彩空间不变。
    const auto matches = [&](const std::function<QPoint(int x, int y)> &source) {
        const QImage result = copiedPin(pin);
        if (result.devicePixelRatio() != kScale || result.dotsPerMeterX() != image.dotsPerMeterX()
            || result.colorSpace() != image.colorSpace() || !difference(shownPin(pin), result).isEmpty())
            return false;
        for (int y = 0; y < result.height(); ++y) {
            for (int x = 0; x < result.width(); ++x) {
                if (result.pixel(x, y) != image.pixel(source(x, y)))
                    return false;
            }
        }
        return true;
    };

    choosePinMenu(pin, "水平翻转");
    QCOMPARE(pin->geometry(), selection);
    QVERIFY(matches([&](int x, int y) { return QPoint(right - x, y); }));
    choosePinMenu(pin, "水平翻转");
    choosePinMenu(pin, "垂直翻转");
    QVERIFY(matches([&](int x, int y) { return QPoint(x, bottom - y); }));
    choosePinMenu(pin, "垂直翻转");

    // 绕中心旋转，宽和高互换。
    const QRect turned(349, 151, 101, 200);
    choosePinMenu(pin, "向左旋转 90°");
    QCOMPARE(pin->geometry(), turned);
    QVERIFY(matches([&](int x, int y) { return QPoint(right - y, x); }));
    choosePinMenu(pin, "向右旋转 90°");
    QCOMPARE(pin->geometry(), selection);
    QCOMPARE(copiedPin(pin), image);
    choosePinMenu(pin, "向右旋转 90°");
    QCOMPARE(pin->geometry(), turned);
    QVERIFY(matches([&](int x, int y) { return QPoint(y, bottom - x); }));
    // 一直往一个方向转，转满一圈后回到原样。
    for (int i = 0; i < 3; ++i)
        choosePinMenu(pin, "向右旋转 90°");
    QCOMPARE(pin->geometry(), selection);
    QCOMPARE(copiedPin(pin), image);
}

void PinTest::doubleClickClosesPin()
{
    PinnedImage *first = pinSelection(plainFrame());
    PinnedImage *second = pinSelection(plainFrame(), QRect(10, 10, 80, 60));
    // 双击右键、中键不关闭。
    QTest::mouseDClick(first, Qt::RightButton, {}, {200, 100});
    QTest::mouseRelease(first, Qt::RightButton, {}, {200, 100});
    QVERIFY(first->isVisible());
    QTest::mouseClick(first, Qt::LeftButton, {}, {200, 100});
    QVERIFY(first->isVisible());
    doubleClick(first, {200, 100});
    QVERIFY(QTest::qWaitFor([&] { return pins().size() == 1; }));
    QCOMPARE(pins().first(), second);
}

void PinTest::pinCanBeClosedFromMenu_data()
{
    QTest::addColumn<bool>("annotating");
    QTest::newRow("平时") << false;
    QTest::newRow("正在标注") << true;
}

// 右键菜单的最后一项关闭这张贴图，别的贴图还在。
void PinTest::pinCanBeClosedFromMenu()
{
    QFETCH(bool, annotating);
    PinnedImage *pin = pinSelection(plainFrame());
    PinnedImage *other = pinSelection(plainFrame(), QRect(10, 10, 80, 60));
    if (annotating) {
        annotatePin(pin);
        // 文字还没写完也能关闭。
        clickAndType({250, 200}, "文字");
    }
    keyboardReleased = false;
    const QPoint center = pin->rect().center();
    QContextMenuEvent event(QContextMenuEvent::Mouse, center, pin->mapToGlobal(center));
    QApplication::sendEvent(pin, &event);
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    QVERIFY(menu);
    QAction *last = menu->actions().last();
    QCOMPARE(last->text(), "关闭");
    QTest::mouseClick(menu, Qt::LeftButton, {}, menu->actionGeometry(last).center());
    QTRY_COMPARE(pins(), QList{other});
    // 标注时贴图接收键盘输入，关闭后交还给原来的程序。
    QCOMPARE(keyboardReleased, annotating);
}

// 先复制，去做别的事，之后再固定在屏幕上。
void PinTest::copiedScreenshotCanBePinnedLater()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 200}, {420, 260});
    const QImage expected = exported();
    clickButton(toolbar(), "复制");
    QTRY_VERIFY(!m_overlay->isVisible());
    QVERIFY(pins().isEmpty());
    // 中间又复制了别的内容，固定的仍然是截图，剪贴板不变。
    QGuiApplication::clipboard()->setText("别的内容");
    QVERIFY(pinCopiedImage());
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    QVERIFY(pin->isVisible());
    QCOMPARE(pin->geometry(), kSelection);
    QCOMPARE(difference(shownPin(pin), expected), "");
    QCOMPARE(QGuiApplication::clipboard()->text(), "别的内容");

    // 已经固定着时，再按一次不会在同一个位置多叠一张。
    QVERIFY(pinCopiedImage());
    QCOMPARE(pins(), QList{pin});
    // 关掉以后可以再固定。
    doubleClick(pin, {200, 100});
    QVERIFY(QTest::qWaitFor([&] { return pins().isEmpty(); }));
    QVERIFY(pinCopiedImage());
    QCOMPARE(pins().size(), 1);
    pin = pins().first();
    QCOMPARE(pin->geometry(), kSelection);

    // 又复制了一张，之后固定的是新的，原来那张还在。
    const QRect selection(20, 30, 100, 60);
    open({plainFrame()});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QVERIFY(pinCopiedImage());
    QCOMPARE(pins().size(), 2);
    QVERIFY(std::ranges::any_of(pins(), [&](const PinnedImage *other) { return other->geometry() == selection; }));
    QCOMPARE(pin->geometry(), kSelection);
}

void PinTest::copiedPinCanBePinnedAgain()
{
    PinnedImage *pin = pinSelection(gradientFrame(), QRect(300, 200, 200, 100));
    // 有一部分移到屏幕外面。
    dragPin(pin, {100, 50}, {-360, -20});
    QCOMPARE(pin->pos(), QPoint(-60, 180));
    const QImage image = copiedPin(pin);
    // 它自己还在屏幕上，不用再固定一张。
    QVERIFY(pinCopiedImage());
    QCOMPARE(pins(), QList{pin});
    doubleClick(pin, {100, 50});
    QVERIFY(QTest::qWaitFor([&] { return pins().isEmpty(); }));
    QVERIFY(pinCopiedImage());
    QCOMPARE(pins().size(), 1);
    // 整张都在屏幕里。
    QCOMPARE(pins().first()->geometry(), QRect(0, 180, 200, 100));
    QCOMPARE(copiedPin(pins().first()), image);
}

void PinTest::copiedScreenshotOutlivesItsScreen()
{
    // 复制以后，截图所在的显示器断开了。
    open({plainFrame({5000, 0})});
    drag(m_overlay, {100, 100}, {300, 200});
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QVERIFY(pinCopiedImage());
    QCOMPARE(pins().size(), 1);
    QCOMPARE(pins().first()->size(), QSize(200, 100));
    QVERIFY(QGuiApplication::primaryScreen()->geometry().contains(pins().first()->geometry()));
}

static const bool registered = registerTest<PinTest>();

#include "PinTest.moc"
