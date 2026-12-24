#include "support/Fixture.h"

#include <QApplication>
#include <QCursor>

// 用方向键移动鼠标、调整选区和标注。
class ArrowKeysTest : public Fixture {
    Q_OBJECT

private slots:
    void keysMoveMouse_data();
    void keysMoveMouse();
    void heldKeysKeepMoving();
    void keysStopAtScreenEdges();
    void keysAdjustSelection();
    void keysAdjustAnnotations_data();
    void keysAdjustAnnotations();
    void keysMoveSelectedText();
    void keysLeaveInputsAlone();
    void keysAdjustPins();
    void keysAdjustLongCapture();
};

void ArrowKeysTest::keysMoveMouse_data()
{
    QTest::addColumn<Qt::Key>("key");
    QTest::addColumn<QPoint>("offset");
    QTest::newRow("W") << Qt::Key_W << QPoint(0, -1);
    QTest::newRow("A") << Qt::Key_A << QPoint(-1, 0);
    QTest::newRow("S") << Qt::Key_S << QPoint(0, 1);
    QTest::newRow("D") << Qt::Key_D << QPoint(1, 0);
    QTest::newRow("上") << Qt::Key_Up << QPoint(0, -1);
    QTest::newRow("左") << Qt::Key_Left << QPoint(-1, 0);
    QTest::newRow("下") << Qt::Key_Down << QPoint(0, 1);
    QTest::newRow("右") << Qt::Key_Right << QPoint(1, 0);
}

void ArrowKeysTest::keysMoveMouse()
{
    QFETCH(Qt::Key, key);
    QFETCH(QPoint, offset);
    constexpr QPoint start(400, 300);
    QCursor::setPos(start);
    open({plainFrame()});
    // 每按一下移动 1 像素，放大镜和预览马上跟上。
    for (int i = 1; i <= 3; ++i) {
        tapKey(m_overlay, key);
        const QPoint pos = start + offset * i;
        QCOMPARE(QCursor::pos(), pos);
        QCOMPARE(magnifierText("coordinates"), QString("(%1, %2)").arg(pos.x() * kScale).arg(pos.y() * kScale));
    }
    // 和 ⌘ 等修饰键一起按时是快捷键，不移动鼠标。
    tapKey(m_overlay, key, 1, Qt::ControlModifier);
    QCOMPARE(QCursor::pos(), start + offset * 3);
}

void ArrowKeysTest::heldKeysKeepMoving()
{
    constexpr QPoint start(100, 100);
    QCursor::setPos(start);
    open({plainFrame()});
    QWindow *window = m_overlay->windowHandle();
    const auto moved = [&] { return QCursor::pos() - start; };

    // 按住时先移动 1 像素，过一会再连续移动，每次 1 像素。系统自动重复的按键不算。
    QTest::keyPress(window, Qt::Key_D);
    QKeyEvent repeated(QEvent::KeyPress, Qt::Key_D, Qt::NoModifier, "d", true);
    QApplication::sendEvent(m_overlay, &repeated);
    QCOMPARE(moved(), QPoint(1, 0));
    QTRY_VERIFY(moved().x() > 20);
    QCOMPARE(moved().y(), 0);
    // 再按住一个方向键就斜着走，相反的两个键抵消。
    QTest::keyPress(window, Qt::Key_S);
    QTRY_VERIFY(moved().y() > 10);
    QTest::keyPress(window, Qt::Key_Left);
    const int x = moved().x();
    const int y = moved().y();
    QTRY_VERIFY(moved().y() > y + 10);
    QCOMPARE(moved().x(), x);
    // 松开后停下。
    for (const Qt::Key key : {Qt::Key_D, Qt::Key_S, Qt::Key_Left})
        QTest::keyRelease(window, key);
    const QPoint stopped = moved();
    QTest::qWait(350);
    QCOMPARE(moved(), stopped);

    // 按住时按下 ⌘，系统不再通知松开，这时也要停下。
    QTest::keyPress(window, Qt::Key_D);
    QTest::keyPress(window, Qt::Key_Control, Qt::ControlModifier);
    const QPoint interrupted = moved();
    QTest::qWait(350);
    QCOMPARE(moved(), interrupted);
    // 截图界面关闭以后也一样。
    QTest::keyPress(window, Qt::Key_D);
    QTest::keyClick(window, Qt::Key_Escape);
    const QPoint closed = moved();
    QTest::qWait(350);
    QCOMPARE(moved(), closed);
}

void ArrowKeysTest::keysStopAtScreenEdges()
{
    QCursor::setPos(kScreenSize.width() - 2, 1);
    open({plainFrame()});
    tapKey(m_overlay, Qt::Key_W, 3);
    QCOMPARE(QCursor::pos().y(), 0);
    // 按到底时能把屏幕的最后一列也框进去。
    pressMouse(m_overlay, {700, 500});
    tapKey(m_overlay, Qt::Key_D, 105);
    tapKey(m_overlay, Qt::Key_S, 105);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(700, 500, 100, 100));
}

void ArrowKeysTest::keysAdjustSelection()
{
    // 按住选区的角，用按键一个像素一个像素地调整，重绘的范围也要跟上。
    const QPoint corner = kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height());
    pressMouse(m_overlay, corner);
    QVERIFY(repaintsEverythingChangedBy([&] { tapKey(m_overlay, Qt::Key_D, 3); }));
    tapKey(m_overlay, Qt::Key_Up, 2);
    QCOMPARE(m_overlay->selection(), kSelection.adjusted(0, 0, 3, -2));
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), kSelection.adjusted(0, 0, 3, -2));

    // 识别出窗口时，用鼠标手抖几个像素不算拖动，用按键移动是有意的。
    open({plainFrame()}, {{QRect(300, 200, 300, 200), 0}});
    pressMouse(m_overlay, {400, 300});
    tapKey(m_overlay, Qt::Key_D, 4);
    tapKey(m_overlay, Qt::Key_S, 3);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(400, 300, 4, 3));
}

void ArrowKeysTest::keysAdjustAnnotations_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::newRow("箭头") << Tool::Arrow;
    QTest::newRow("矩形") << Tool::Rectangle;
    QTest::newRow("聚光灯") << Tool::Spotlight;
    QTest::newRow("马赛克") << Tool::Mosaic;
}

void ArrowKeysTest::keysAdjustAnnotations()
{
    QFETCH(Tool, tool);
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(tool)));
    const QImage expected = drawnOnce({200, 150, 105, 98});
    // 画的时候。
    pressMouse(m_overlay, {200, 150});
    QTest::mouseMove(m_overlay, {300, 250});
    QCursor::setPos(300, 250);
    tapKey(m_overlay, Qt::Key_D, 5);
    tapKey(m_overlay, Qt::Key_W, 2);
    releaseMouse(m_overlay);
    QCOMPARE(difference(exported(), expected), "");
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    // 画完以后按住角上或端点的手柄。
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(exported() != expected);
    pressMouse(m_overlay, {300, 250});
    tapKey(m_overlay, Qt::Key_Right, 5);
    tapKey(m_overlay, Qt::Key_Up, 2);
    releaseMouse(m_overlay);
    QCOMPARE(difference(exported(), expected), "");
    // 同时按住 Shift 仍然约束形状或方向。QTest 松开方向键时也会松开 Shift，所以在松开之前取图。
    pressMouse(m_overlay, {305, 248});
    QTest::keyPress(m_overlay->windowHandle(), Qt::Key_Right, Qt::ShiftModifier);
    const QImage constrained = exported();
    QTest::keyRelease(m_overlay->windowHandle(), Qt::Key_Right, Qt::ShiftModifier);
    releaseMouse(m_overlay);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    drag(m_overlay, {200, 150}, {306, 248}, Qt::ShiftModifier);
    QCOMPARE(difference(constrained, exported()), "");
}

void ArrowKeysTest::keysMoveSelectedText()
{
    clickAndType({200, 200}, "文字");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage before = exported();
    // 用鼠标点选中的文字是要编辑它，用按键移动是要移动它，1 个像素也算。
    pressMouse(m_overlay, {210, 212});
    tapKey(m_overlay, Qt::Key_D);
    releaseMouse(m_overlay);
    QVERIFY(!textEditor());
    const QRect inside(QPoint(), before.size() - QSize(kScale, 0));
    QCOMPARE(difference(exported().copy(inside.translated(kScale, 0)), before.copy(inside)), "");

    // 正在编辑时，按住框边上的手柄，按键改变的是框的宽度，不移动光标。
    QVERIFY(openTool(toolSpec(Tool::Text)));
    drag(m_overlay, {200, 300}, {400, 350});
    typeText("一二三");
    QTextEdit *editor = textEditor();
    const int width = editor->width();
    pressMouse(m_overlay, {400, 350});
    QVERIFY(textEditor());
    tapKey(m_overlay, Qt::Key_Left, 5);
    tapKey(m_overlay, Qt::Key_A, 3);
    releaseMouse(m_overlay);
    QCOMPARE(editor->width(), width - 8);
    QCOMPARE(editor->textCursor().position(), 3);
    QCOMPARE(editor->toPlainText(), "一二三");
}

void ArrowKeysTest::keysLeaveInputsAlone()
{
    // 没有按住鼠标时，写文字和输入数值的按键属于输入框，移到头以后也一样。
    clickAndType({200, 200}, "字");
    QCursor::setPos(400, 300);
    QCoreApplication::processEvents();
    for (const Qt::Key key : {Qt::Key_W, Qt::Key_A, Qt::Key_S, Qt::Key_D})
        QTest::keyClick(m_overlay->windowHandle(), key, Qt::NoModifier);
    QCOMPARE(textEditor()->toPlainText(), "字wasd");
    for (const Qt::Key key : {Qt::Key_Right, Qt::Key_Up, Qt::Key_Up, Qt::Key_Left, Qt::Key_Left, Qt::Key_Down})
        tapKey(m_overlay, key, 3);
    QCOMPARE(QCursor::pos(), QPoint(400, 300));

    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    for (const Qt::Key key : {Qt::Key_Up, Qt::Key_Down, Qt::Key_W})
        tapKey(m_overlay, key);
    QCOMPARE(QCursor::pos(), QPoint(400, 300));

    // 点过滑杆以后方向键调数值，W、A、S、D 仍然移动鼠标。
    auto *slider = propertyBar()->findChild<QSlider *>();
    drag(slider, {slider->width() / 4, slider->height() / 2}, {slider->width() / 2, slider->height() / 2});
    const int value = slider->value();
    const QPoint before = QCursor::pos();
    tapKey(m_overlay, Qt::Key_Right);
    QCOMPARE(slider->value(), value + 1);
    QCOMPARE(QCursor::pos(), before);
    tapKey(m_overlay, Qt::Key_D);
    QCOMPARE(slider->value(), value + 1);
    QCOMPARE(QCursor::pos(), before + QPoint(1, 0));
}

void ArrowKeysTest::keysAdjustPins()
{
    constexpr QRect place(300, 200, 200, 100);
    PinnedImage *pin = pinSelection(gradientFrame(), place);
    const auto takesKeys = [&] { return !pin->windowHandle()->flags().testFlag(Qt::WindowDoesNotAcceptFocus); };
    QVERIFY(!takesKeys());
    // 平时按键属于正在使用的程序，按住贴图时才由贴图接收，松开后还回去。
    keyboardReleased = false;
    pressMouse(pin, {100, 50});
    QVERIFY(takesKeys());
    QVERIFY(QTest::qWaitForWindowActive(pin));
    tapKey(pin, Qt::Key_D, 3);
    tapKey(pin, Qt::Key_W, 2);
    QCOMPARE(pin->geometry(), place.translated(3, -2));
    QVERIFY(!keyboardReleased);
    releaseMouse(pin);
    QVERIFY(!takesKeys());
    QVERIFY(keyboardReleased);

    // 拖右下角，长宽比不变。
    pressMouse(pin, {199, 99});
    QVERIFY(QTest::qWaitForWindowActive(pin));
    tapKey(pin, Qt::Key_D, 4);
    QCOMPARE(pin->size(), QSize(204, 102));
    releaseMouse(pin);

    // 标注时一直接收按键，移动图片以后也不还回去。
    annotatePin(pin);
    const QRect before = pin->geometry();
    pressMouse(pin, pin->mapFromGlobal(QPoint(400, 240)));
    tapKey(pin, Qt::Key_D, 3);
    releaseMouse(pin);
    QCOMPARE(pin->geometry().left(), before.left() + 3);
    QVERIFY(takesKeys());
    openShape(Tool::Rectangle, kFilled);
    const QImage blank = copiedPin(pin);
    pressMouse(pin, pin->mapFromGlobal(QPoint(350, 230)));
    tapKey(pin, Qt::Key_D, 10);
    tapKey(pin, Qt::Key_S, 10);
    releaseMouse(pin);
    QVERIFY(copiedPin(pin) != blank);
    // 鼠标在别的程序上面时也能移动。
    QCursor::setPos(10, 10);
    tapKey(pin, Qt::Key_D);
    QCOMPARE(QCursor::pos(), QPoint(11, 10));
}

void ArrowKeysTest::keysAdjustLongCapture()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 300});
    // 按键由工具栏的窗口接收，移动的是把手上的鼠标。
    QWidget *handle = scrollWindow("scrollEnd");
    const int top = handle->y();
    pressMouse(handle, handle->rect().center());
    tapKey(scrollToolbar(), Qt::Key_S, 7);
    tapKey(scrollToolbar(), Qt::Key_Up, 2);
    releaseMouse(handle);
    QCOMPARE(handle->y(), top + 5);
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 600 + 300 + 5 * kScale));
}

static const bool registered = registerTest<ArrowKeysTest>();

#include "ArrowKeysTest.moc"
