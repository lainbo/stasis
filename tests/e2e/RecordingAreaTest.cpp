#include "support/Fixture.h"

#include <QLabel>
#include <QLayout>
#include <QSignalSpy>

// 录屏的范围、边框和工具栏。
class RecordingAreaTest : public Fixture {
    Q_OBJECT

private slots:
    void recordingShowsLiveScreen();
    void recordingAreaCanBeAdjusted_data();
    void recordingAreaCanBeAdjusted();
    void recordingAreaStaysOnScreen();
    void recordingAreaFollowsMouseOffScreen();
    void keysAdjustRecordingArea();
    void recordingAreaIsFixedOnceStarted();
    void fullScreenRecordingIsNotAdjusted();
    void adjustedRecordingAreaIsKept();
    void recordingButtonsAreGrouped();
    void recordingButtonsAreAligned();
    void recordingCanBeLeft();
    void recordingCoversSelectionOrScreen_data();
    void recordingCoversSelectionOrScreen();
    void recordingSizeIsLimited_data();
    void recordingSizeIsLimited();
    void recordingBarCanBeMoved();
    void recordingBarFollowsMouseOffScreen();

private:
    // 录屏的边框应该正好围着 area，canAdjust 是上面有没有调整大小的方块。color 是边框的颜色。
    void checkRecordingFrame(const QRect &area, bool canAdjust, QColor *color = nullptr) const;
    // 从屏幕的 from 按住录屏范围的边，拖到 to。
    void dragRecordingEdge(const QPoint &from, const QPoint &to) const;
    // 按住录制时工具栏上的时间，拖动 offset。工具栏会跟着鼠标移动，所以按屏幕上的位置发送事件。
    void dragRecordingTime(const QPoint &offset, Qt::MouseButton button = Qt::LeftButton) const;
};

void RecordingAreaTest::checkRecordingFrame(const QRect &area, bool canAdjust, QColor *color) const
{
    const QImage image = recordingFrame()->grab().toImage().convertToFormat(QImage::Format_ARGB32);
    const qreal scale = image.devicePixelRatio();
    const QRect inside(area.topLeft() * scale, area.size() * scale);
    const QRect outside = inside.adjusted(-8, -8, 8, 8);
    // 四个角和四条边中间的方块。
    QRegion squares;
    const QPoint center(area.x() + area.width() / 2, area.y() + area.height() / 2);
    for (const int x : {area.x(), center.x(), area.x() + area.width()}) {
        for (const int y : {area.y(), center.y(), area.y() + area.height()}) {
            if (!canAdjust || QPoint(x, y) == center)
                continue;
            QCOMPARE(image.pixelColor(QPoint(x, y) * scale), QColor(Qt::white));
            squares += QRect(QPoint(x - 4, y - 4) * scale, QSize(9, 9) * scale);
        }
    }
    // 只有外面一圈边框和这些方块，里面和远处都是透明的。
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, y)) && (inside.contains(x, y) || !outside.contains(x, y)))
                QVERIFY2(squares.contains(QPoint(x, y)), qPrintable(QString("(%1, %2) 不透明").arg(x).arg(y)));
        }
    }
    const QPoint side = inside.topLeft() + QPoint(inside.width(), inside.height()) / 4;
    const QColor shown = image.pixelColor(side.x(), inside.top() - 2);
    QCOMPARE(shown.alpha(), 255);
    for (const QPoint &pos : {QPoint(inside.left() - 2, side.y()), QPoint(inside.right() + 2, side.y()),
                              QPoint(side.x(), inside.bottom() + 2)})
        QCOMPARE(image.pixelColor(pos), shown);
    if (color)
        *color = shown;
}

void RecordingAreaTest::dragRecordingEdge(const QPoint &from, const QPoint &to) const
{
    QWidget *edge = recordingEdge(from);
    QVERIFY(edge);
    QTest::mousePress(edge, Qt::LeftButton, {}, edge->mapFromGlobal(from));
    for (const QPoint &pos : {(from + to) / 2, to})
        QTest::mouseMove(edge, edge->mapFromGlobal(pos));
    QTest::mouseRelease(edge, Qt::LeftButton, {}, edge->mapFromGlobal(to));
}

void RecordingAreaTest::dragRecordingTime(const QPoint &offset, Qt::MouseButton button) const
{
    auto *time = recordingBar()->findChild<QLabel *>("status");
    const QPoint start = time->mapToGlobal(time->rect().center());
    QTest::mousePress(time, button, {}, time->mapFromGlobal(start));
    for (const QPoint &pos : {start + offset / 2, start + offset})
        QTest::mouseMove(time, time->mapFromGlobal(pos));
    QTest::mouseRelease(time, button, {}, time->mapFromGlobal(start + offset));
}

void RecordingAreaTest::recordingShowsLiveScreen()
{
    openRecorder();
    // 露出真实的画面，点击交给下面的程序，可以把别的窗口拖进来。
    QVERIFY(!m_overlay->isVisible());
    QVERIFY(!secondOverlay()->isVisible());
    QVERIFY(recordingFrame()->windowFlags().testFlag(Qt::WindowTransparentForInput));

    QCOMPARE(recordingFrame()->geometry(), QRect({}, kScreenSize));

    // 开始录制后边框的颜色变了，才知道正在录。
    QColor waiting;
    checkRecordingFrame(kSelection, true, &waiting);
    clickButton(recordingBar(), "开始录制");
    QColor recording;
    checkRecordingFrame(kSelection, false, &recording);
    QVERIFY(waiting != recording);
    // 录制时没有退回截图和改选项的按钮。
    for (const QToolButton *button : recordingBar()->findChildren<QToolButton *>())
        QVERIFY((QStringList{"暂停", "完成", "复制", "放弃"}).contains(button->text()));
}

void RecordingAreaTest::recordingAreaCanBeAdjusted_data()
{
    selectionEdges_data();
}

// 开始录制之前，可以像截图时一样拖动边和角。
void RecordingAreaTest::recordingAreaCanBeAdjusted()
{
    QFETCH(QPoint, from);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    // 选区在第二块屏幕上。
    const QPoint origin(kScreenSize.width(), 0);
    open({plainFrame(origin), plainFrame()});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "录屏");
    QWidget *edge = recordingEdge(origin + from);
    // 里面的点击交给下面的程序。
    QCOMPARE(edge == nullptr, cursor == Qt::SizeAllCursor);
    if (!edge)
        return;

    // Windows 上鼠标会穿过全透明的地方。
    QVERIFY(edge->grab().toImage().pixelColor(edge->rect().center()).alpha() > 0);
    hover(edge, edge->mapFromGlobal(origin + from));
    QCOMPARE(edge->cursor().shape(), cursor);
    const QWidget *bar = recordingBar()->window();
    const int gap = bar->y() - kSelection.bottom();
    dragRecordingEdge(origin + from, origin + from + QPoint(30, 20));
    checkRecordingFrame(expected, true);
    // 工具栏跟着移动，边可以在新的位置接着拖。松开以后移动鼠标不再改变范围。
    QCOMPARE(bar->y() - expected.bottom(), gap);
    edge = recordingEdge(origin + expected.topLeft());
    QVERIFY(edge);
    hover(edge, {0, 0});
    clickButton(recordingBar(), "开始录制");
    QCOMPARE(FakeRecording::current->options.area, QRectF(expected.translated(origin)));
    QCOMPARE(FakeRecording::current->options.size, expected.size() * kScale);
}

void RecordingAreaTest::recordingAreaStaysOnScreen()
{
    openRecorder();
    const int right = kSelection.x() + kSelection.width();
    const int bottom = kSelection.y() + kSelection.height();
    // 最多拖到屏幕边缘，之后还能拖回来。
    dragRecordingEdge({right, bottom}, {2000, 2000});
    const QImage frame = recordingFrame()->grab().toImage();
    QVERIFY(frame.pixelColor(frame.width() - 1, frame.height() / 2).alpha() > 0);
    QVERIFY(frame.pixelColor(frame.width() / 2, frame.height() - 1).alpha() > 0);
    dragRecordingEdge({kScreenSize.width() - 1, 200}, {right - 1, 200});
    dragRecordingEdge({200, kScreenSize.height() - 1}, {200, bottom - 1});
    checkRecordingFrame(kSelection, true);
    // 旁边的屏幕不受影响。
    dragRecordingEdge({right, 200}, {2000, 200});
    QVERIFY(!recordingEdge({kScreenSize.width(), 200}));
    dragRecordingEdge({kScreenSize.width() - 1, 200}, {right - 1, 200});
    // 拖到和对边重合时范围不消失。
    dragRecordingEdge({right, 200}, {kSelection.x(), 200});
    QVERIFY(recordingEdge({kSelection.x(), 200}));
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current->options.area.width() > 0);
    QCOMPARE(FakeRecording::current->options.area.height(), kSelection.height());
}

// 两块屏幕的缩放不同时，鼠标拖到旁边的屏幕上，边仍然和它一样高。
void RecordingAreaTest::recordingAreaFollowsMouseOffScreen()
{
    openRecorder();
    const SecondScreen second;
    const QPoint corner = kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height());
    QWidget *edge = recordingEdge(corner);
    SecondScreen::moveMouse(edge, corner, QEvent::MouseButtonPress);
    SecondScreen::moveMouse(edge, {SecondScreen::kLeft + 50, 500});
    SecondScreen::moveMouse(edge, {SecondScreen::kLeft + 50, 500}, QEvent::MouseButtonRelease);
    clickButton(recordingBar(), "开始录制");
    QCOMPARE(FakeRecording::current->options.area, QRectF(kSelection.topLeft(), QPointF(kScreenSize.width(), 500)));
}

void RecordingAreaTest::keysAdjustRecordingArea()
{
    openRecorder();
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    const QPoint grab(kSelection.x() + kSelection.width(), 200);
    // 右键没有作用。
    QWidget *edge = recordingEdge(grab);
    QTest::mousePress(edge, Qt::RightButton, {}, edge->mapFromGlobal(grab));
    QTest::mouseMove(edge, edge->mapFromGlobal(grab + QPoint(40, 0)));
    QTest::mouseRelease(edge, Qt::RightButton, {}, edge->mapFromGlobal(grab));
    checkRecordingFrame(kSelection, true);

    // 按键由工具栏的窗口接收，移动的是边上的鼠标。拖动途中字母键不触发快捷键。
    pressMouse(edge, edge->mapFromGlobal(grab));
    tapKey(recordingBar(), Qt::Key_D, 7);
    tapKey(recordingBar(), Qt::Key_Left, 2);
    tapKey(recordingBar(), Qt::Key_R);
    QVERIFY(recordingBar());
    releaseMouse(edge);
    checkRecordingFrame(kSelection.adjusted(0, 0, 5, 0), true);
}

void RecordingAreaTest::recordingAreaIsFixedOnceStarted()
{
    openRecorder();
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    // 还没有松开鼠标就按回车开始。
    const QPoint grab(kSelection.x() + kSelection.width(), 200);
    QWidget *edge = recordingEdge(grab);
    pressMouse(edge, edge->mapFromGlobal(grab));
    tapKey(recordingBar(), Qt::Key_D, 6);
    tapKey(recordingBar(), Qt::Key_Return);
    QVERIFY(FakeRecording::current);
    const QRect area = kSelection.adjusted(0, 0, 6, 0);
    tapKey(recordingBar(), Qt::Key_D, 6);
    QCOMPARE(FakeRecording::current->options.area, QRectF(area));
    checkRecordingFrame(area, false);
    // 边上的点击也交给下面的程序。
    for (const QPoint &pos : {area.topLeft(), area.topRight(), area.bottomLeft(), area.bottomRight()})
        QVERIFY(!recordingEdge(pos));
    QTest::mouseRelease(recordingBar()->window()->windowHandle(), Qt::LeftButton);
}

void RecordingAreaTest::fullScreenRecordingIsNotAdjusted()
{
    openRecorder();
    const QPoint corner = kSelection.topLeft();
    dragRecordingEdge(corner, corner + QPoint(30, 20));
    const QRect adjusted = kSelection.adjusted(30, 20, 0, 0);
    clickButton(recordingBar(), "全屏");
    for (const QPoint &pos : {QPoint(), QPoint(400, 0), adjusted.topLeft(), adjusted.bottomRight()})
        QVERIFY(!recordingEdge(pos));
    // 贴着屏幕边缘的边框画在里面，没有调整大小的方块。
    const QImage frame = recordingFrame()->grab().toImage();
    QCOMPARE(frame.pixelColor(0, 0), frame.pixelColor(frame.width() / 4, 0));
    // 换回选区，还是调整过的范围，可以接着调整。
    clickButton(recordingBar(), "选区");
    checkRecordingFrame(adjusted, true);
    dragRecordingEdge(adjusted.topLeft(), corner);
    checkRecordingFrame(kSelection, true);
}

void RecordingAreaTest::adjustedRecordingAreaIsKept()
{
    const auto frame = gradientFrame();
    openWithSelection(frame);
    const QPoint corner = kSelection.topLeft();
    const QRect adjusted = kSelection.adjusted(30, 20, 0, 0);
    // 回到截图时选区在屏幕上的位置不变。
    clickButton(toolbar(), "录屏");
    dragRecordingEdge(corner, adjusted.topLeft());
    clickButton(recordingBar(), "录屏");
    QVERIFY(!recordingEdge(adjusted.topLeft()));
    QCOMPARE(difference(exported(), frame.image.copy(QRect(adjusted.topLeft() * kScale, adjusted.size() * kScale))),
             "");
    clickButton(toolbar(), "录屏");
    checkRecordingFrame(adjusted, true);
    clickButton(recordingBar(), "录屏");

    // 长图的范围在滚动时已经定好，只调整录屏的范围。
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 200});
    const QImage longImage = stoppedLongCapture();
    clickButton(toolbar(), "录屏");
    dragRecordingEdge(corner, adjusted.topLeft());
    checkRecordingFrame(adjusted, true);
    clickButton(recordingBar(), "录屏");
    QCOMPARE(difference(exported(), longImage), "");
}

// 声音和画面效果是两类选项，中间有分隔线。
void RecordingAreaTest::recordingButtonsAreGrouped()
{
    openRecorder();
    QStringList names;
    const QLayout *layout = recordingBar()->layout();
    for (int i = 0; i < layout->count(); ++i) {
        const auto *button = qobject_cast<QToolButton *>(layout->itemAt(i)->widget());
        names.append(button ? button->text() : "|");
    }
    QCOMPARE(names.join(' '),
             "录屏 | 选区 全屏 | MP4 WebM GIF | 电脑声音 麦克风 | 水波纹 凹陷 按键 | 退出截图 开始录制");
}

// 文字按钮和图标按钮的底色一样高，上下对齐。
void RecordingAreaTest::recordingButtonsAreAligned()
{
    openRecorder();
    CaptureToolbar *bar = recordingBar();
    // 鼠标停在按钮上时，底色的上边和下边到工具栏顶部的距离，单位是像素。
    const auto highlight = [bar](const QToolButton *button) {
        // 离屏模式下边框的窗口盖着工具栏，所以直接发给工具栏的窗口。
        QTest::mouseMove(bar->window()->windowHandle(), button->mapTo(bar->window(), button->rect().center()));
        const QImage image = bar->grab().toImage();
        const qreal scale = image.devicePixelRatio();
        // 按钮左边的内边距里没有文字和图标，只有底色。
        const int x = qRound((button->x() + 3) * scale);
        const QRgb blank = image.pixel(qRound(2 * scale), image.height() / 2);
        int top = image.height() / 2;
        int bottom = top;
        while (top > 0 && image.pixel(x, top - 1) != blank)
            --top;
        while (bottom < image.height() - 1 && image.pixel(x, bottom + 1) != blank)
            ++bottom;
        return std::pair(top, bottom);
    };
    const auto expected = highlight(buttonIn(bar, "麦克风"));
    QVERIFY(expected.second - expected.first > bar->height() / 2);
    for (const QToolButton *button : bar->findChildren<QToolButton *>())
        QVERIFY2(highlight(button) == expected, qPrintable("没有对齐：" + button->text()));
}

void RecordingAreaTest::recordingCanBeLeft()
{
    openWithSelection();
    draw(toolSpec(Tool::Rectangle), {200, 150}, {300, 250});
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    draw(toolSpec(Tool::Rectangle), {200, 150}, {300, 250});
    const QImage annotated = exported();
    QTest::keyClick(m_overlay, Qt::Key_R);
    QVERIFY(recordingBar());
    QVERIFY(!propertyBar()->isVisible());
    // 误按时再按一次就回去，画好的标注还在。
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    QTest::keyClick(recordingBar(), Qt::Key_R);
    QVERIFY(!recordingBar());
    QVERIFY(!recordingFrame());
    QVERIFY(!recordingEdge(kSelection.topLeft()));
    QVERIFY(m_overlay->isVisible());
    QCOMPARE(difference(exported(), annotated), "");

    clickButton(toolbar(), "录屏");
    QVERIFY(QTest::qWaitForWindowActive(recordingBar()->window()));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(recordingBar(), Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

void RecordingAreaTest::recordingCoversSelectionOrScreen_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<bool>("fullScreen");
    QTest::addColumn<QRectF>("area");
    QTest::addColumn<QSize>("size");
    constexpr QRectF selection(110, 90, 301, 201);
    constexpr QRectF screen(QPointF(), kScreenSize);
    QTest::newRow("MP4 选区") << "MP4" << false << selection << QSize(602, 402);
    QTest::newRow("MP4 全屏") << "MP4" << true << screen << kScreenSize * kScale;
    QTest::newRow("WebM 选区") << "WebM" << false << selection << QSize(602, 402);
    QTest::newRow("WebM 全屏") << "WebM" << true << screen << kScreenSize * kScale;
    // GIF 按屏幕上看到的大小录。宽和高是单数时少录 1 像素，不缩放画面。
    QTest::newRow("GIF 选区") << "GIF" << false << QRectF(110, 90, 300, 200) << QSize(300, 200);
    QTest::newRow("GIF 全屏") << "GIF" << true << screen << kScreenSize;
}

void RecordingAreaTest::recordingCoversSelectionOrScreen()
{
    QFETCH(QString, format);
    QFETCH(bool, fullScreen);
    QFETCH(QRectF, area);
    QFETCH(QSize, size);
    // 选区在第二块屏幕上，只录那一块。
    const QPoint origin(kScreenSize.width(), 0);
    open({plainFrame(origin), plainFrame()});
    drag(m_overlay, {110, 90}, {411, 291});
    clickButton(toolbar(), "录屏");
    clickButton(recordingBar(), format);
    clickButton(recordingBar(), "全屏");
    if (!fullScreen)
        clickButton(recordingBar(), "选区");
    // 工具栏总是在屏幕里面。
    QVERIFY(QRect(origin, kScreenSize).contains(recordingBar()->window()->geometry()));
    QCOMPARE(recordingFrame()->geometry(), QRect(origin, kScreenSize));
    // 录整块屏幕时边框画在屏幕里面，也看得到。
    QCOMPARE(recordingFrame()->grab().toImage().pixelColor(1, 1).alpha() > 0, fullScreen);
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current);

    const platform::RecordingOptions &options = FakeRecording::current->options;
    QCOMPARE(options.area, area.translated(origin));
    QCOMPARE(options.size, size);
    QCOMPARE(options.framesPerSecond, format == "GIF" ? 12 : 30);
    QVERIFY(!options.systemAudio);
    QVERIFY(!options.microphone);
    QCOMPARE(options.mp4Path.isEmpty(), format != "MP4");
}

void RecordingAreaTest::recordingSizeIsLimited_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<QSize>("screen");
    QTest::addColumn<QSize>("size");
    QTest::newRow("MP4") << "MP4" << QSize(2560, 1440) << QSize(3840, 2160);
    QTest::newRow("MP4 很长") << "MP4" << QSize(3000, 200) << QSize(4096, 272);
    QTest::newRow("WebM") << "WebM" << QSize(2560, 1440) << QSize(2560, 1440);
    QTest::newRow("GIF") << "GIF" << QSize(2560, 1440) << QSize(1364, 768);
}

void RecordingAreaTest::recordingSizeIsLimited()
{
    QFETCH(QString, format);
    QFETCH(QSize, screen);
    QFETCH(QSize, size);
    QImage image(screen * kScale, QImage::Format_RGB32);
    image.fill(Qt::white);
    image.setDevicePixelRatio(kScale);
    open({{QRect({}, screen), image}});
    drag(m_overlay, {300, 50}, {600, 150});
    clickButton(toolbar(), "录屏");
    clickButton(recordingBar(), format);
    clickButton(recordingBar(), "全屏");
    clickButton(recordingBar(), "开始录制");
    const platform::RecordingOptions &options = FakeRecording::current->options;
    QCOMPARE(options.size, size);
    // 画面不变形，最多在边上少录一点。
    const qreal scale = qreal(size.width()) / options.area.width();
    QVERIFY(std::abs(options.area.height() * scale - size.height()) < 0.01);
    QVERIFY((screen.width() - options.area.width()) * scale < 2);
    QVERIFY((screen.height() - options.area.height()) * scale < 2);
}

// 录全屏时工具栏总会挡住一块地方，拖动时间把它移开。
void RecordingAreaTest::recordingBarCanBeMoved()
{
    // 选区在第二块屏幕上。
    const QPoint origin(kScreenSize.width(), 0);
    const QRect screen(origin, kScreenSize);
    open({plainFrame(origin), plainFrame()});
    drag(m_overlay, {110, 90}, {411, 291});
    clickButton(toolbar(), "录屏");
    clickButton(recordingBar(), "全屏");
    clickButton(recordingBar(), "开始录制");
    const QWidget *bar = recordingBar()->window();
    const QRect corner = bar->geometry();
    QVERIFY(corner.contains(screen.bottomRight() - QPoint(20, 20)));
    QCOMPARE(recordingBar()->findChild<QLabel *>("status")->cursor().shape(), Qt::SizeAllCursor);

    dragRecordingTime({-40, -30}, Qt::RightButton);
    QCOMPARE(bar->geometry(), corner);
    keyboardReleased = false;
    dragRecordingTime({-300, -200});
    const QRect moved = corner.translated(-300, -200);
    QCOMPARE(bar->geometry(), moved);
    // 接着打字的仍然是正在录的程序。
    QVERIFY(keyboardReleased);
    // 时间在走，暂停以后再继续，工具栏都留在原处。
    FakeRecording::send(FakeRecording::blank(), 0);
    FakeRecording::send(FakeRecording::blank(), 5'000);
    QCOMPARE(bar->geometry(), moved);
    clickButton(recordingBar(), "暂停");
    QCOMPARE(bar->geometry().topLeft(), moved.topLeft());
    clickButton(recordingBar(), "继续");
    QCOMPARE(bar->geometry(), moved);

    // 最多拖到屏幕边缘。时间变长以后，整个工具栏仍然在屏幕里。
    dragRecordingTime({-2000, -2000});
    QCOMPARE(bar->geometry().topLeft(), origin);
    dragRecordingTime({2000, 2000});
    QCOMPARE(bar->geometry().bottomRight(), screen.bottomRight());
    FakeRecording::send(FakeRecording::blank(), 3'725'000);
    QVERIFY(bar->width() > corner.width());
    QCOMPARE(bar->geometry().bottomRight(), screen.bottomRight());
}

// 两块屏幕的缩放不同时，鼠标拖到旁边的屏幕上，工具栏仍然和它一样高。
void RecordingAreaTest::recordingBarFollowsMouseOffScreen()
{
    openRecorder();
    const SecondScreen second;
    clickButton(recordingBar(), "开始录制");
    QWidget *bar = recordingBar()->window();
    const auto *time = recordingBar()->findChild<QLabel *>("status");
    const QPoint grab = time->mapTo(bar, time->rect().center());
    SecondScreen::moveMouse(bar, bar->pos() + grab, QEvent::MouseButtonPress);
    SecondScreen::moveMouse(bar, {SecondScreen::kLeft + 50, 300});
    SecondScreen::moveMouse(bar, {SecondScreen::kLeft + 50, 300}, QEvent::MouseButtonRelease);
    QCOMPARE(bar->geometry().right(), kScreenSize.width() - 1);
    QCOMPARE(bar->y() + grab.y(), 300);
}

static const bool registered = registerTest<RecordingAreaTest>();

#include "RecordingAreaTest.moc"
