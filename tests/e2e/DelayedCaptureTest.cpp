#include "support/Fixture.h"
#include "support/VoiceOver.h"

#include "capture/PanelLayout.h"
#include "ui/Motion.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QFontDatabase>
#include <QSignalSpy>

// 延时截图：选好区域，按快捷键后选等几秒，倒数以后再截那里的画面。
class DelayedCaptureTest : public Fixture {
    Q_OBJECT

private slots:
    void selectionIsCapturedAfterCountdown();
    void slowFramesDoNotDelayCapture();
    void secondsCanBeChosen();
    void voiceOverCanChooseSeconds();
    void menuTakesTurnsWithTools();
    void menuFollowsSelection();
    void earlierSelectionIsCapturedAgain();
    void countdownStaysOutOfTheWay();
    void numberComesBackAfterMouseLeaves();
    void numberIsInMiddleOfRing();
    void selectionAcrossScreensIsMarkedOnBoth();
    void countdownCanBeCanceled_data();
    void countdownCanBeCanceled();
    void selectionIsLostWithItsScreen();

private:
    // 工具栏下面选秒数的二级菜单，没有打开时为空。
    CaptureToolbar *delayMenu() const
    {
        auto *menu = m_view->findChild<CaptureToolbar *>("delayMenu");
        return menu->isVisible() ? menu : nullptr;
    }
    // 打开或收起选秒数的二级菜单。默认的工具栏里没有它的按钮。
    void toggleDelayMenu() const { QTest::keyClick(m_view, Qt::Key_T); }
    // 从选好区域的截图界面开始倒数。鼠标留在“开始”上，和用户点它时一样。
    void startCountdown(const QString &seconds = "5 秒") const
    {
        toggleDelayMenu();
        QVERIFY(delayMenu());
        clickButton(delayMenu(), seconds);
        pointAt(buttonIn(delayMenu(), "开始"));
        clickButton(delayMenu(), "开始");
    }
    // 倒数用的定时器。
    QTimer *countdownTimer() const { return m_session->findChild<QTimer *>("countdownTime"); }
    // 快进 time 毫秒，屏幕下次刷新时方块才会跟着变。
    void skipCountdown(int time) const
    {
        QVERIFY(countdownTimer()->isActive());
        countdownTimer()->start(std::max(countdownTimer()->remainingTime() - time, 0));
    }
    // 写着还剩几秒的方块，没有在倒数时为空。
    QAbstractButton *countdown() const { return qobject_cast<QAbstractButton *>(scrollWindow("countdown")); }
    // 要截的范围的边框，没有在倒数时为空。
    QWidget *frame() const { return scrollWindow("countdownFrame"); }
};

void DelayedCaptureTest::selectionIsCapturedAfterCountdown()
{
    QSignalSpy ended(m_session.get(), &CaptureSession::delayEnded);
    previousAppRestored = false;
    startCountdown();
    // 截图界面收起，回到用户正在使用的程序，那里的菜单才能打开。
    QVERIFY(previousAppRestored);
    QTRY_VERIFY(!m_overlay->isVisible());
    QVERIFY(countdown());
    QCOMPARE(countdown()->text(), "5");
    skipCountdown(1500);
    QTRY_COMPARE(countdown()->text(), "4");
    skipCountdown(3000);
    QTRY_COMPARE(countdown()->text(), "1");
    QCOMPARE(ended.count(), 0);
    // 马上要截屏，不能留在画面里，也不能把用户打开的菜单关掉。
    previousAppRestored = false;
    QTRY_COMPARE(ended.count(), 1);
    QVERIFY(!countdown());
    QVERIFY(!frame());
    QVERIFY(!previousAppRestored);
    QVERIFY(!registeredHotkeys.contains(Qt::Key_Escape));

    // 截的是现在的画面，还能接着标注。
    const QRect screen = ended[0][0].toRect();
    const QRect selection = ended[0][1].toRect();
    open({gradientFrame()}, {}, [&](CaptureSession *session) { session->startWith(screen, selection); });
    QCOMPARE(m_overlay->selection(), kSelection);
    QVERIFY(toolbar()->isVisible());
    QVERIFY(!delayMenu());
    const QRect pixels(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    QCOMPARE(difference(exported(), gradientFrame().image.copy(pixels)), "");
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(canUndo());
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QVERIFY(!QGuiApplication::clipboard()->image().isNull());
}

// 倒数时别的动画开始，那一帧又画得很慢，显示的秒数和截屏的时刻仍然准确。
void DelayedCaptureTest::slowFramesDoNotDelayCapture()
{
    QSignalSpy ended(m_session.get(), &CaptureSession::delayEnded);
    startCountdown("3 秒");
    QElapsedTimer time;
    time.start();
    ui::Motion other(m_session.get(), 0.0, [] { });
    for (int i = 0; i < 3; ++i) {
        other.play(1.0, 100, QEasingCurve::Linear);
        // 排在动画启动的后面，和画第一帧一样。
        QMetaObject::invokeMethod(this, [] { QThread::msleep(300); }, Qt::QueuedConnection);
        QTRY_COMPARE(other.state(), QAbstractAnimation::Stopped);
    }
    QTest::qWait(1500 - time.elapsed());
    QCOMPARE(countdown()->text(), "2");
    QVERIFY(ended.wait());
    QVERIFY2(std::abs(time.elapsed() - 3000) < 200, qPrintable(QString("%1 毫秒后才截屏").arg(time.elapsed())));
}

void DelayedCaptureTest::secondsCanBeChosen()
{
    const auto chosen = [this] {
        QStringList names;
        for (const QToolButton *button : delayMenu()->findChildren<QToolButton *>()) {
            if (button->isChecked())
                names.append(button->text());
        }
        return names.join(' ');
    };
    toggleDelayMenu();
    QVERIFY(delayMenu());
    QCOMPARE(chosen(), "5 秒");
    for (const int seconds : {3, 10, 30}) {
        const QString name = QString("%1 秒").arg(seconds);
        clickButton(delayMenu(), name);
        QCOMPARE(chosen(), name);
        clickButton(delayMenu(), "开始");
        QCOMPARE(countdown()->text(), QString::number(seconds));
        QSignalSpy ended(m_session.get(), &CaptureSession::delayEnded);
        skipCountdown(seconds * 1000 - 500);
        QTRY_COMPARE(countdown()->text(), "1");
        QCOMPARE(ended.count(), 0);
        QTRY_COMPARE(ended.count(), 1);
        // 下次还是这个时间。
        openWithSelection();
        toggleDelayMenu();
        QCOMPARE(chosen(), name);
    }
}

// 旁白切换按钮时不经过鼠标点击，也要生效。再按一次选中的，还是它。
void DelayedCaptureTest::voiceOverCanChooseSeconds()
{
    toggleDelayMenu();
    toggleByVoiceOver(delayMenu(), "10 秒");
    openWithSelection();
    toggleDelayMenu();
    QVERIFY(buttonIn(delayMenu(), "10 秒")->isChecked());
    toggleByVoiceOver(delayMenu(), "10 秒");
    QVERIFY(buttonIn(delayMenu(), "10 秒")->isChecked());
    clickButton(delayMenu(), "开始");
    QCOMPARE(countdown()->text(), "10");
}

void DelayedCaptureTest::menuTakesTurnsWithTools()
{
    QVERIFY(!delayMenu());
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    toggleDelayMenu();
    QVERIFY(delayMenu());
    QVERIFY(!propertyBar()->isVisible());
    QVERIFY(m_overlay->rect().contains(delayMenu()->geometry()));
    QVERIFY(!delayMenu()->geometry().intersects(toolbar()->geometry()));
    QCOMPARE(delayMenu()->geometry().right(), toolbar()->geometry().right());
    // 这时没有工具，拖动的是选区。
    drag(m_overlay, kSelection.center(), kSelection.center() + QPoint(20, 10));
    QCOMPARE(m_overlay->selection(), kSelection.translated(20, 10));
    QVERIFY(delayMenu());

    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    QVERIFY(!delayMenu());
    QVERIFY(propertyBar()->isVisible());
    // 再按一次收起来。
    toggleDelayMenu();
    QVERIFY(delayMenu());
    toggleDelayMenu();
    QVERIFY(!delayMenu());
    QVERIFY(!propertyBar()->isVisible());

    // 从长截图里也能打开。
    startLongCapture(ScrollingPage({5000, 5000}));
    QTest::keyClick(scrollToolbar(), Qt::Key_T);
    QVERIFY(!scrollToolbar());
    QVERIFY(delayMenu());
}

void DelayedCaptureTest::menuFollowsSelection()
{
    toggleDelayMenu();
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, kSelection.center());
    QVERIFY(!m_overlay->hasSelection());
    QVERIFY(!delayMenu());
    drag(m_overlay, {200, 100}, {500, 300});
    QVERIFY(toolbar()->isVisible());
    QVERIFY(!delayMenu());
}

// 看以前的截图时也能用，重新截下那时选的区域。
void DelayedCaptureTest::earlierSelectionIsCapturedAgain()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);
    open({plainFrame()});
    showEarlier();
    QCOMPARE(m_overlay->selection(), kSelection);
    QSignalSpy ended(m_session.get(), &CaptureSession::delayEnded);
    startCountdown("3 秒");
    skipCountdown(3000);
    QTRY_COMPARE(ended.count(), 1);
    QCOMPARE(ended[0][0].toRect(), QRect({}, kScreenSize));
    QCOMPARE(ended[0][1].toRect(), kSelection);
}

void DelayedCaptureTest::countdownStaysOutOfTheWay()
{
    // 选区比工具栏宽，“开始”在选区的右下角，倒数的方块也要放在那里。
    const QRect selection(60, 80, 700, 300);
    open({plainFrame()});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    finishFades(m_overlay);
    startCountdown();
    // 要截的范围用边框标出来，里面能操作下面的程序。
    QVERIFY(frame()->windowFlags().testFlag(Qt::WindowTransparentForInput));
    const QImage border = frame()->grab().toImage();
    const qreal scale = border.devicePixelRatio();
    QCOMPARE(border.pixelColor((selection.topLeft() + QPoint(-2, 50)) * scale), kAccent);
    QCOMPARE(border.pixelColor(selection.center() * scale).alpha(), 0);
    QVERIFY(!countdown()->geometry().intersects(selection));
    QVERIFY(QRect({}, kScreenSize).contains(countdown()->geometry()));
    // 刚点过“开始”的鼠标不能压在方块上，否则看不到数字，多点一下就取消了。
    QVERIFY(!countdown()->geometry().contains(QCursor::pos()));
    // 圆环跟着时间变短。
    const QImage early = countdown()->grab().toImage();
    QTRY_VERIFY(countdown()->grab().toImage() != early);
    QCOMPARE(countdown()->text(), "5");
}

void DelayedCaptureTest::numberComesBackAfterMouseLeaves()
{
    startCountdown();
    // 只看圆环里面，圆环一直在变短。
    const auto shown = [this] {
        QRect inside(0, 0, 40, 40);
        inside.moveCenter(countdown()->rect().center());
        return countdown()->grab(inside).toImage();
    };
    // 用户在用别的程序，收不到鼠标进入和离开的事件。
    const QImage number = shown();
    const QPoint outside = QCursor::pos();
    for (int i = 0; i < 2; ++i) {
        QCursor::setPos(countdown()->geometry().center());
        QVERIFY(shown() != number);
        QCursor::setPos(outside);
        QCOMPARE(difference(shown(), number), "");
    }
}

void DelayedCaptureTest::numberIsInMiddleOfRing()
{
    // 用户可能换了系统的界面字体，有的字体数字上面和下面留的空白不一样多。
    const auto restoreFont = qScopeGuard([font = QApplication::font()] { QApplication::setFont(font); });
#ifdef Q_OS_WIN
    QVERIFY(QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR") + "/Fonts/segoeui.ttf") >= 0);
    QApplication::setFont(QFont("Segoe UI"));
#else
    QApplication::setFont(QFont("DIN Condensed"));
#endif
    startCountdown();
    const QImage image = countdown()->grab().toImage();
    // 数字是黑色的，圆环和底色都比它亮。四个角是透明的。
    QRect number;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.alpha() == 255 && color.lightness() < 60)
                number |= QRect(x, y, 1, 1);
        }
    }
    QVERIFY(!number.isEmpty());
    const int above = number.y();
    const int below = image.height() - number.y() - number.height();
    QVERIFY2(std::abs(above - below) <= 2, qPrintable(QString("上面 %1，下面 %2").arg(above).arg(below)));
}

void DelayedCaptureTest::selectionAcrossScreensIsMarkedOnBoth()
{
    const QRect across(600, 100, 400, 300);
    open({plainFrame(), plainFrame({800, 0})});
    QSignalSpy ended(m_session.get(), &CaptureSession::delayEnded);
    drag(m_overlay, across.topLeft(), across.bottomRight() + QPoint(1, 1));
    m_view = m_overlay->hasSelection() ? m_overlay : secondOverlay();
    startCountdown();
    for (const QRect &screen : {QRect({}, kScreenSize), QRect({800, 0}, kScreenSize)}) {
        const auto windows = QApplication::topLevelWidgets();
        const auto border = std::ranges::find_if(windows, [&screen](const QWidget *window) {
            return window->isVisible() && window->objectName() == "countdownFrame" && window->geometry() == screen;
        });
        QVERIFY(border != windows.end());
        const QImage image = (*border)->grab().toImage();
        const QPoint above((across & screen).center().x(), across.y() - 2);
        const qreal scale = image.devicePixelRatio();
        QCOMPARE(image.pixelColor((above - screen.topLeft()) * scale), kAccent);
        // 两块屏幕相接的地方在范围中间，没有边框。
        for (const int x : {0, kScreenSize.width() - 1})
            QCOMPARE(image.pixelColor(QPoint(x, across.center().y()) * scale).alpha(), 0);
    }
    skipCountdown(5000);
    QTRY_COMPARE(ended.count(), 1);
    const QRect screen = ended[0][0].toRect();
    const QRect selection = ended[0][1].toRect();
    QCOMPARE(selection.translated(screen.topLeft()), across);

    open({gradientFrame(), plainFrame({800, 0})}, {},
         [&](CaptureSession *session) { session->startWith(screen, selection); });
    const CaptureOverlay *selected = m_overlay->hasSelection() ? m_overlay : secondOverlay();
    QCOMPARE(selected->selection().translated(selected->geometry().topLeft()), across);
    QCOMPARE(selected->selectedImage().size(), across.size() * kScale);
}

void DelayedCaptureTest::countdownCanBeCanceled_data()
{
    QTest::addColumn<bool>("byKey");
    QTest::newRow("点一下") << false;
    QTest::newRow("Esc") << true;
}

void DelayedCaptureTest::countdownCanBeCanceled()
{
    QFETCH(bool, byKey);
    // 倒数时用户在别的程序里，要在任何程序里都能按。平时不能占用它。
    QVERIFY(!registeredHotkeys.contains(Qt::Key_Escape));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QSignalSpy ended(m_session.get(), &CaptureSession::delayEnded);
    startCountdown();
    skipCountdown(2000);
    if (byKey) {
        QVERIFY(registeredHotkeys.contains(Qt::Key_Escape));
        emit registeredHotkeys[Qt::Key_Escape]->activated();
    } else {
        QTest::mouseClick(countdown(), Qt::LeftButton);
    }
    QCOMPARE(finished.count(), 1);
    QVERIFY(!countdown());
    QVERIFY(!frame());
    QVERIFY(!registeredHotkeys.contains(Qt::Key_Escape));
    QVERIFY(!countdownTimer()->isActive());
    QCOMPARE(ended.count(), 0);
}

void DelayedCaptureTest::selectionIsLostWithItsScreen()
{
    // 倒数时拔掉了那块屏幕，换成普通的截图。
    open({plainFrame()}, {}, [](CaptureSession *session) { session->startWith({800, 0, 800, 600}, kSelection); });
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, kSelection.topLeft(), kSelection.bottomRight() + QPoint(1, 1));
    QCOMPARE(m_overlay->selection(), kSelection);
}

static const bool registered = registerTest<DelayedCaptureTest>();

#include "DelayedCaptureTest.moc"
