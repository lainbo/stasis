#include "support/Fixture.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QSignalSpy>
#include <QWheelEvent>

// 长截图。
class LongCaptureTest : public Fixture {
    Q_OBJECT

private slots:
    void longCaptureJoinsPage_data();
    void longCaptureJoinsPage();
    void longCaptureSkipsFixedParts();
    void longCaptureSurvivesFastScrolling();
    void longCaptureIgnoresAnimations();
    void longCapturePicksUpLateImages();
    void longCaptureEdgesCanBeDragged_data();
    void longCaptureEdgesCanBeDragged();
    void longCaptureEdgesStayInRange();
    void longCaptureEdgesFollowMouseOffScreen();
    void longCaptureCanSwitchDirection();
    void longCapturePanelsHaveBackground();
    void longCapturePreviewKeepsClear_data();
    void longCapturePreviewKeepsClear();
    void longCapturePreviewFollowsPage();
    void longCaptureCanBeAnnotated_data() { everyVariant_data(); }
    void longCaptureCanBeAnnotated();
    void longCaptureCanBePanned_data();
    void longCaptureCanBePanned();
    void longCaptureKeepsSelectionFixed();
    void longCaptureContinuesAfterAnnotating();
    void longCaptureKeepsEarlierAnnotations();
    void veryLongCaptureCanBeAnnotated();
    void longCaptureCanBeCopiedOrCanceled();
    void longCaptureReportsErrors();
    void longCaptureFreesOtherScreens();

private:
    // 按住选区一端的把手拖动 offset。把手跟着鼠标移动。
    void dragHandle(QWidget *handle, const QPoint &offset) const;
};

void LongCaptureTest::dragHandle(QWidget *handle, const QPoint &offset) const
{
    const QPoint grab = handle->mapToGlobal(handle->rect().center());
    QTest::mousePress(handle, Qt::LeftButton);
    for (const QPoint &pos : {grab + offset / 2, grab + offset})
        QTest::mouseMove(handle, handle->mapFromGlobal(pos));
    QTest::mouseRelease(handle, Qt::LeftButton);
}

void LongCaptureTest::longCaptureJoinsPage_data()
{
    QTest::addColumn<QPoint>("start");
    QTest::addColumn<QList<QPoint>>("stops");
    QTest::addColumn<int>("step");
    const QPoint down(0, 2222);
    const QPoint right(3001, 0);
    QTest::newRow("向下") << QPoint() << QList{down} << 90;
    QTest::newRow("一次一个像素") << QPoint() << QList{QPoint(0, 40)} << 1;
    QTest::newRow("每次滚大半屏") << QPoint() << QList{down} << 431;
    QTest::newRow("从底部向上") << down << QList{QPoint()} << 90;
    QTest::newRow("先向下再往回滚") << QPoint(0, 1000) << QList{QPoint(0, 1500), QPoint(0, 1300)} << 90;
    QTest::newRow("往回滚过起点") << QPoint(0, 1000) << QList{QPoint(0, 1500), QPoint(0, 300)} << 90;
    QTest::newRow("向右") << QPoint() << QList{right} << 90;
    QTest::newRow("从右边向左") << right << QList{QPoint(), QPoint(500, 0)} << 90;
}

void LongCaptureTest::longCaptureJoinsPage()
{
    QFETCH(QPoint, start);
    QFETCH(QList<QPoint>, stops);
    QFETCH(int, step);
    ScrollingPage page({5000, 5000});
    page.scroll = start;
    startLongCapture(page);
    if (start.x() != stops.first().x())
        clickButton(scrollToolbar(), "横向");
    page.sendFrame();

    auto *size = scrollWindow("scrollPreview")->findChild<QLabel *>("size");
    QRect expected = page.visible(kSelection, start);
    QCOMPARE(size->text(), "1000 × 600");
    for (const QPoint &stop : stops) {
        page.scrollTo(stop, step);
        expected |= page.visible(kSelection, stop);
        // 尺寸在滚动时一直更新。
        QCOMPARE(size->text(), QString("%1 × %2").arg(expected.width()).arg(expected.height()));
    }
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), expected.size());
    QCOMPARE(difference(page.page.copy(expected), image), "");
    QCOMPARE(image.devicePixelRatio(), kScale);
    QCOMPARE(image.colorSpace(), QColorSpace(QColorSpace::DisplayP3));
    QCOMPARE(qRound(image.dotsPerMeterY() * 0.0254), kImageDpi);
}

// 网页上固定的导航栏、底栏和悬浮按钮只留一份，中间的内容不被它们盖住。
void LongCaptureTest::longCaptureSkipsFixedParts()
{
    ScrollingPage page;
    const QRect selection(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    const QRect header(selection.topLeft(), QSize(selection.width(), 80));
    const QRect footer(selection.x(), selection.bottom() + 1 - 60, selection.width(), 60);
    const QRect button(selection.right() - 90, selection.bottom() - 200, 60, 60);
    const QRect sidebar(selection.x(), selection.y(), 150, selection.height());
    page.paintFixed = [&](QPainter &painter) {
        painter.fillRect(footer, Qt::blue);
        painter.fillRect(button, Qt::red);
        painter.fillRect(sidebar, Qt::white);
        for (int y = sidebar.top(); y < sidebar.bottom(); y += 40)
            painter.drawText(sidebar.x() + 10, y + 30, QString::number(y * 7919));
        // 半透明的导航栏，下面的内容滚动时它的颜色也在变。
        painter.fillRect(header, QColor(0, 160, 0, 200));
    };
    startLongCapture(page);
    page.scrollTo({0, 1500});
    const QImage down = stoppedLongCapture();
    QCOMPARE(down.size(), QSize(1000, 600 + 1500));
    const QImage expected = page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1500));
    const QRect middle(sidebar.width(), header.height(), 1000 - sidebar.width(), 2100 - 210 - header.height());
    QCOMPARE(difference(expected.copy(middle), down.copy(middle)), "");
    // 底栏只在最下面出现一次。
    QCOMPARE(down.pixelColor(500, 2090), QColor(Qt::blue));

    // 从下往上滚时，导航栏只在最上面。
    page.scroll = {0, 1500};
    startLongCapture(page);
    page.scrollTo({});
    const QImage up = stoppedLongCapture();
    QCOMPARE(up.size(), down.size());
    QCOMPARE(difference(expected.copy(middle), up.copy(middle)), "");
}

void LongCaptureTest::longCaptureSurvivesFastScrolling()
{
    ScrollingPage page;
    startLongCapture(page);
    const auto *message = scrollWindow("scrollPreview")->findChild<QLabel *>("message");
    page.scrollTo({0, 400});
    QVERIFY(!message->isVisible());
    // 一下滚过了整个选区，中间有一段没见过，接不上，要提示用户。
    page.scroll = {0, 1500};
    page.sendFrame();
    QVERIFY(message->isVisible());
    QVERIFY(message->text().contains("往回滚"));
    // 滚回来接上以后继续。
    page.scroll = {0, 600};
    page.sendFrame();
    QVERIFY(!message->isVisible());
    page.scrollTo({0, 1600});
    const QImage expected = page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1600));
    QCOMPARE(difference(stoppedLongCapture(), expected), "");
}

// 页面没有滚动，只是有东西在动，长图的长度不变。
void LongCaptureTest::longCaptureIgnoresAnimations()
{
    ScrollingPage page;
    int frame = 0;
    page.paintFixed = [&](QPainter &painter) {
        const QPoint corner = kSelection.topLeft() * kScale + QPoint(300, 100);
        // 一个向下移动的光标，和一个每帧都变的画面。
        painter.fillRect(QRect(corner + QPoint(0, frame * 40), QSize(4, 36)), Qt::black);
        painter.drawText(corner + QPoint(200, 100), QString::number(frame * 7919));
    };
    startLongCapture(page);
    for (frame = 1; frame < 6; ++frame)
        page.sendFrame();
    const auto *preview = scrollWindow("scrollPreview");
    QCOMPARE(preview->findChild<QLabel *>("size")->text(), "1000 × 600");
    QVERIFY(!preview->findChild<QLabel *>("message")->isVisible());
}

// 滚到以后才加载出来的图片，替换掉先截到的空白。
void LongCaptureTest::longCapturePicksUpLateImages()
{
    ScrollingPage page;
    const QImage loaded = page.page;

    const QRect placeholder(200, 1300, 700, 260);
    QPainter(&page.page).fillRect(placeholder, Qt::white);
    startLongCapture(page);
    page.scrollTo({0, 900});
    page.page = loaded;
    page.sendFrame();
    page.scrollTo({0, 1500});
    QCOMPARE(difference(stoppedLongCapture(), page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 1500))), "");
}

void LongCaptureTest::longCaptureEdgesCanBeDragged_data()
{
    QTest::addColumn<bool>("horizontal");
    // 拖动的是不是起点那一边，以及沿滚动方向拖多远，单位是逻辑像素。
    QTest::addColumn<bool>("start");
    QTest::addColumn<int>("offset");
    for (const bool horizontal : {false, true}) {
        const char *name = horizontal ? "横向" : "纵向";
        QTest::addRow("%s-起点往外", name) << horizontal << true << -23;
        QTest::addRow("%s-起点往里", name) << horizontal << true << 37;
        QTest::addRow("%s-终点往外", name) << horizontal << false << 41;
        QTest::addRow("%s-终点往里", name) << horizontal << false << -19;
    }
}

// 滚轮一次滚好几行，差的一点用鼠标拖动两端补上或者去掉，一个像素一个像素地调。
void LongCaptureTest::longCaptureEdgesCanBeDragged()
{
    QFETCH(bool, horizontal);
    QFETCH(bool, start);
    QFETCH(int, offset);
    const auto along = [&](int distance) { return horizontal ? QPoint(distance, 0) : QPoint(0, distance); };
    const auto adjusted = [&](QRect rect, int distance) {
        if (start)
            rect.setTopLeft(rect.topLeft() + along(distance));
        else
            rect.setBottomRight(rect.bottomRight() + along(distance));
        return rect;
    };
    ScrollingPage page({5000, 5000});
    // 拖起点时是从后往前滚的。
    const QPoint from = start ? along(700) : QPoint();
    const QPoint to = start ? QPoint() : along(700);
    page.scroll = from;
    if (start)
        page.scroll += along(200);
    const QPoint origin = start ? along(200) : QPoint();
    startLongCapture(page);
    if (horizontal)
        clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo(to + origin);

    QRect expected = page.visible(kSelection, from + origin) | page.visible(kSelection, to + origin);
    expected = adjusted(expected, offset * kScale);
    QWidget *handle = scrollWindow(start ? "scrollStart" : "scrollEnd");
    QCOMPARE(handle->cursor().shape(), horizontal ? Qt::SizeHorCursor : Qt::SizeVerCursor);
    const QPoint before = handle->pos();
    dragHandle(handle, along(offset));
    QCOMPARE(handle->pos(), before + along(offset));
    QCOMPARE(scrollWindow("scrollPreview")->findChild<QLabel *>("size")->text(),
             QString("%1 × %2").arg(expected.width()).arg(expected.height()));

    // 之后还可以接着滚。
    page.scrollTo(to + origin + along(start ? -100 : 100));
    expected = adjusted(expected, start ? -100 : 100);
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), expected.size());
    QCOMPARE(difference(page.page.copy(expected), image), "");
}

// 两块屏幕的缩放不同时，鼠标拖到旁边的屏幕上，把手仍然和它一样高。
void LongCaptureTest::longCaptureEdgesFollowMouseOffScreen()
{
    ScrollingPage page;
    startLongCapture(page);
    const SecondScreen second;
    QWidget *handle = scrollWindow("scrollEnd");
    const QPoint before = handle->pos();
    const QPoint grab = SecondScreen::place(handle).center();
    SecondScreen::moveMouse(handle, grab, QEvent::MouseButtonPress);
    SecondScreen::moveMouse(handle, {SecondScreen::kLeft + 50, grab.y() + 60});
    SecondScreen::moveMouse(handle, {SecondScreen::kLeft + 50, grab.y() + 60}, QEvent::MouseButtonRelease);
    QCOMPARE(handle->pos(), before + QPoint(0, 60));
}

void LongCaptureTest::longCaptureEdgesStayInRange()
{
    ScrollingPage page;
    startLongCapture(page);
    const auto *size = scrollWindow("scrollPreview")->findChild<QLabel *>("size");
    // 最多拖到屏幕边缘，往里拖时留下一小段，不会消失。
    dragHandle(scrollWindow("scrollEnd"), {0, 2000});
    QCOMPARE(size->text(), "1000 × 1040");
    dragHandle(scrollWindow("scrollStart"), {0, -2000});
    QCOMPARE(size->text(), "1000 × 1200");
    for (const char *name : {"scrollStart", "scrollEnd"})
        QVERIFY(QRect({}, kScreenSize).contains(scrollWindow(name)->geometry()));
    dragHandle(scrollWindow("scrollStart"), {0, 2000});
    QCOMPARE(size->text(), "1000 × 80");
    dragHandle(scrollWindow("scrollEnd"), {0, -2000});
    QCOMPARE(size->text(), "1000 × 80");

    // 换成横向后把手跟着转过来。第一帧还没到时也可以拖。
    const QImage vertical = scrollWindow("scrollEnd")->grab().toImage();
    clickButton(scrollToolbar(), "横向");
    const QImage horizontal = scrollWindow("scrollEnd")->grab().toImage();
    QVERIFY(looksSame(horizontal.transformed(QTransform().rotate(90)), vertical));
    dragHandle(scrollWindow("scrollEnd"), {50, 0});
    dragHandle(scrollWindow("scrollStart"), {-10, 0});
    page.sendFrame();
    QCOMPARE(size->text(), "1120 × 80");
    // 右键没有作用。
    QTest::mousePress(scrollWindow("scrollEnd"), Qt::RightButton);
    QTest::mouseMove(scrollWindow("scrollEnd"), {60, 5});
    QTest::mouseRelease(scrollWindow("scrollEnd"), Qt::RightButton);
    QCOMPARE(size->text(), "1120 × 80");
}

void LongCaptureTest::longCaptureCanSwitchDirection()
{
    ScrollingPage page({5000, 5000});
    startLongCapture(page);
    page.scrollTo({0, 500});
    // 换方向后从现在的画面重新开始。
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    const auto *size = scrollWindow("scrollPreview")->findChild<QLabel *>("size");
    QCOMPARE(size->text(), "1000 × 600");
    page.scrollTo({700, 500});
    QCOMPARE(size->text(), "1700 × 600");
    clickButton(scrollToolbar(), "纵向");
    page.sendFrame();
    QCOMPARE(size->text(), "1000 × 600");
    page.scrollTo({700, 900});
    QCOMPARE(size->text(), "1000 × 1000");
    const QRect expected = page.visible(kSelection, {700, 500}).adjusted(0, 0, 0, 400);
    QCOMPARE(difference(stoppedLongCapture(), page.content(expected)), "");
}

// 滚动时工具栏和缩略图是独立的窗口，底色和普通截图的工具栏一样，圆角外面是透明的。
void LongCaptureTest::longCapturePanelsHaveBackground()
{
    const auto background = [](QWidget *panel) { return panel->grab().toImage().pixelColor(panel->width() / 2, 3); };
    const QColor expected = background(toolbar());
    startLongCapture(ScrollingPage());
    for (const char *name : {"scrollToolbar", "scrollPreview"}) {
        QWidget *window = scrollWindow(name);
        QCOMPARE(background(window), expected);
        QCOMPARE(window->grab().toImage().pixelColor(0, 0).alpha(), 0);
    }
}

void LongCaptureTest::longCapturePreviewKeepsClear_data()
{
    QTest::addColumn<QRect>("selection");
    QTest::addColumn<QString>("direction");
    QTest::addColumn<bool>("inside");
    for (const char *direction : {"纵向", "横向"}) {
        QTest::addRow("%s-右边放得下", direction) << QRect(100, 200, 400, 200) << direction << false;
        QTest::addRow("%s-只有左边放得下", direction) << QRect(250, 0, 550, 600) << direction << false;
        QTest::addRow("%s-只有上面放得下", direction) << QRect(1, 200, 799, 400) << direction << false;
        QTest::addRow("%s-占满屏幕", direction) << QRect(1, 0, 799, 600) << direction << true;
    }
}

// 缩略图放在选区外面，没有地方时放进选区里，都不和工具栏重叠。
void LongCaptureTest::longCapturePreviewKeepsClear()
{
    QFETCH(QRect, selection);
    QFETCH(QString, direction);
    QFETCH(bool, inside);
    ScrollingPage page({5000, 5000});
    startLongCapture(page, selection);
    clickButton(scrollToolbar(), direction);
    page.sendFrame();
    const auto check = [&](const QRect &preview, const QRect &panels) {
        QVERIFY(QRect({}, kScreenSize).contains(preview));
        QCOMPARE(preview.intersects(selection), inside);
        QVERIFY(!preview.intersects(panels));
    };
    const QWidget *preview = scrollWindow("scrollPreview");
    check(preview->geometry(), scrollWindow("scrollToolbar")->geometry());
    page.scrollTo(direction == "纵向" ? QPoint(0, 3000) : QPoint(3000, 0), 200);
    check(preview->geometry(), scrollWindow("scrollToolbar")->geometry());
    // 缩略图不挡鼠标，放在选区里面时也能滚动它下面的网页。
    QVERIFY(preview->windowFlags().testFlag(Qt::WindowTransparentForInput));

    // 停下来画标注时也一样。
    clickButton(scrollToolbar(), "箭头");
    check(m_overlay->findChild<QWidget *>("scrollPreview")->geometry(),
          toolbar()->geometry() | propertyBar()->geometry());
}

void LongCaptureTest::longCapturePreviewFollowsPage()
{
    // 从上到下一段红一段绿，看颜色就知道缩略图显示的是哪里。
    ScrollingPage page;
    const auto paintBlock = [&](int y, const QColor &color) { QPainter(&page.page).fillRect(80, y, 1000, 500, color); };
    paintBlock(0, Qt::red);
    paintBlock(8000, Qt::green);
    startLongCapture(page);
    QWidget *preview = scrollWindow("scrollPreview");
    const auto count = [&](const QColor &color) {
        const QImage image = preview->grab().toImage();
        int pixels = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                pixels += sameColor(image.pixelColor(x, y), color);
        }
        return pixels;
    };
    const int height = preview->height();
    QVERIFY(count(Qt::red) > 1000);
    page.scrollTo({0, 900});
    QVERIFY(preview->height() > height);
    QVERIFY(count(Qt::red) > 1000);
    QCOMPARE(count(Qt::green), 0);
    // 长图太长时不缩成一条细线，只显示现在滚到的附近。
    page.scrollTo({0, 7900}, 200);
    QVERIFY(preview->height() < kScreenSize.height());
    QCOMPARE(count(Qt::red), 0);
    QVERIFY(count(Qt::green) > 1000);
    page.scrollTo({}, 200);
    QVERIFY(count(Qt::red) > 1000);
    QCOMPARE(count(Qt::green), 0);
}

// 长图上可以用全部标注工具，画在看到的位置上，和普通截图一样。
void LongCaptureTest::longCaptureCanBeAnnotated()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 1700});
    const QImage blank = stoppedLongCapture();
    // 停下来时画面不动，看到的就是刚才滚到的地方。
    const QRect inner = kSelection.adjusted(10, 10, -10, -10);
    const QRect innerPixels(inner.topLeft() * kScale, inner.size() * kScale);
    const QList<QPoint> moved =
        changedPixels(page.screen().copy(innerPixels), shown().copy(innerPixels).convertToFormat(QImage::Format_RGB32));
    QVERIFY(moved.isEmpty());

    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    QVERIFY2(repaintsEverythingChangedBy([&] { draw(spec, {200, 200}, {420, 260}); }), "有残影");
    const QImage drawn = exported();
    QCOMPARE(drawn.size(), blank.size());
    const QList<QPoint> pixels = changedPixels(blank, drawn);
    QVERIFY(!pixels.isEmpty());
    // 聚光灯压暗其余的地方，别的标注只改变画的地方。
    if (spec.tool != Tool::Spotlight) {
        const QRect area = QRect(QPoint(100, 120) * kScale + QPoint(0, 1700), QSize(220, 60) * kScale);
        for (const QPoint &pixel : pixels)
            QVERIFY(area.adjusted(-60, -60, 60, 60).contains(pixel));
    }
    // 画完的标注是选中的，可以移动和删除。
    closeTool();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    if (spec.tool == Tool::Mosaic || spec.tool == Tool::Spotlight || spec.tool == Tool::Text)
        return;
    QCOMPARE(exported(), drawn);
}

void LongCaptureTest::longCaptureCanBePanned_data()
{
    QTest::addColumn<bool>("horizontal");
    QTest::newRow("纵向") << false;
    QTest::newRow("横向") << true;
}

// 停下来以后，滚轮和缩略图都能翻看长图的其他部分。
void LongCaptureTest::longCaptureCanBePanned()
{
    QFETCH(bool, horizontal);
    const auto along = [&](int distance) { return horizontal ? QPoint(distance, 0) : QPoint(0, distance); };
    ScrollingPage page({5000, 5000});
    startLongCapture(page);
    if (horizontal)
        clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo(along(2000));
    const QImage image = stoppedLongCapture();

    const auto shownPart = [&] {
        const QRect inner = QRect(kSelection.topLeft() * kScale, kSelection.size() * kScale).adjusted(20, 20, -20, -20);
        return shown().copy(inner).convertToFormat(QImage::Format_RGB32);
    };
    const auto partAt = [&](int start) {
        return image.copy(QRect(along(start), kSelection.size() * kScale).adjusted(20, 20, -20, -20));
    };
    const auto wheel = [&](const QPoint &pixels, const QPoint &angle) {
        const QPointF pos = kSelection.center();
        QWheelEvent event(pos, m_overlay->mapToGlobal(pos), pixels, angle, Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
        QApplication::sendEvent(m_overlay, &event);
    };
    QCOMPARE(difference(partAt(2000), shownPart()), "");
    // 触摸板按像素滚动，横向的长图用左右滑动。
    wheel(along(300), along(300));
    QCOMPARE(difference(partAt(1400), shownPart()), "");
    // 鼠标滚轮只有上下，横向的长图也能用它翻看。
    wheel({}, {0, 120});
    QVERIFY(difference(partAt(1400), shownPart()) != "");
    // 到头就停下，再滚也不动。
    wheel(along(5000), along(5000));
    wheel(along(5000), along(5000));
    QCOMPARE(difference(partAt(0), shownPart()), "");
    // 打开工具后滚轮仍然是翻看，不改粗细。
    QVERIFY(openTool(toolSpecs().first()));
    const int width = propertyBar()->findChild<QSlider *>()->value();
    wheel(along(-200), along(-200));
    QCOMPARE(difference(partAt(400), shownPart()), "");
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), width);

    // 缩略图上点哪里就看哪里，按住可以拖。
    auto *thumbnail = m_overlay->findChild<QWidget *>("thumbnail");
    const QPoint last(thumbnail->width() - 1, thumbnail->height() - 1);
    QTest::mouseClick(thumbnail, Qt::RightButton, {}, last);
    QCOMPARE(difference(partAt(400), shownPart()), "");
    QTest::mousePress(thumbnail, Qt::LeftButton, {}, last);
    QCOMPARE(difference(partAt(2000), shownPart()), "");
    QTest::mouseMove(thumbnail, {1, 1});
    QTest::mouseRelease(thumbnail, Qt::LeftButton, {}, {1, 1});
    QCOMPARE(difference(partAt(0), shownPart()), "");
}

// 停下来以后范围是固定的：拖动空白处不会移动选区或重新框选。双击仍然是复制。
void LongCaptureTest::longCaptureKeepsSelectionFixed()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 500});
    const QImage image = stoppedLongCapture();
    for (const QPoint &from : {kSelection.center(), kSelection.topLeft(), QPoint(30, 30)}) {
        hover(m_overlay, from);
        QCOMPARE(m_overlay->cursor().shape(), Qt::ArrowCursor);
        drag(m_overlay, from, from + QPoint(50, 40));
        QCOMPARE(exported(), image);
        QVERIFY(toolbar()->isVisible());
    }
    // 没有拼出更长的图时没有可以翻看的，缩略图点了也不动。
    startLongCapture(page);
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 600));
    QTest::mouseClick(m_overlay->findChild<QWidget *>("thumbnail"), Qt::LeftButton, {}, {3, 3});
    QCOMPARE(exported().size(), QSize(1000, 600));

    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const QImage copied = exported();
    doubleClick(m_overlay, kSelection.center());
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), copied);
}

// 画过标注以后还可以接着滚动，标注留在原来的内容上，不管长图往哪边变长。
void LongCaptureTest::longCaptureContinuesAfterAnnotating()
{
    ScrollingPage page;
    page.scroll = {0, 1000};
    startLongCapture(page);
    clickButton(scrollToolbar(), "矩形");
    QVERIFY(QTest::qWaitForWindowActive(m_overlay));
    QVERIFY(!FakeStream::current);
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    variantButtons()[1]->click();
    drag(m_overlay, {350, 200}, {450, 200});
    // 写了一半的文字也保留。
    clickAndType({150, 300}, "文字");
    const QImage annotated = exported();

    clickButton(toolbar(), "长截图");
    QVERIFY(!m_overlay->isVisible());
    page.sendFrame();
    page.scrollTo({0, 400});
    page.scrollTo({0, 1300});
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), QSize(1000, 600 + 900));
    const QImage continued = image.copy(0, 600, 1000, 600);
    // 噪点的花纹从长图的左上角铺起，长图往上变长后花纹会变，遮住的范围不变。
    const QRect stroke(QPoint(236, 106) * kScale, QSize(128, 28) * kScale);
    const auto withoutStroke = [&](QImage picture) {
        QPainter(&picture).fillRect(QRect(stroke.topLeft() / kScale, stroke.size() / kScale), Qt::white);
        return picture;
    };
    QCOMPARE(difference(withoutStroke(continued), withoutStroke(annotated)), "");
    const QImage original = page.content(page.visible(kSelection, {0, 1000})).copy(stroke);
    QCOMPARE(changedPixels(original, continued.copy(stroke)), changedPixels(original, annotated.copy(stroke)));
}

// 进入长截图之前画的标注，留在原来的内容上。
void LongCaptureTest::longCaptureKeepsEarlierAnnotations()
{
    ScrollingPage page({5000, 5000});
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage annotated = exported();
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    page.scrollTo({0, 300});
    QCOMPARE(difference(stoppedLongCapture().copy(0, 0, 1000, 600), annotated), "");
    // 换成横向后，滚过去的部分不在长图里，剩下的仍然对得上。
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    page.scrollTo({0, 200});
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo({300, 200});
    const QImage image = stoppedLongCapture();
    QCOMPARE(image.size(), QSize(1300, 600));
    QCOMPARE(image.copy(0, 0, 1000, 400), annotated.copy(0, 200, 1000, 400));
}

// 绘图引擎一次最多画 32767 像素，超过的部分也要能标注。
void LongCaptureTest::veryLongCaptureCanBeAnnotated()
{
    ScrollingPage page({1360, 36000});
    startLongCapture(page);
    page.scrollTo({0, 34000}, 400);
    const QImage blank = stoppedLongCapture();
    QCOMPARE(blank.size(), QSize(1000, 34600));
    QCOMPARE(difference(page.page.copy(80, 80, 1000, 34600), blank), "");
    for (const Tool tool : {Tool::Rectangle, Tool::Mosaic}) {
        QVERIFY(openTool(toolSpec(tool)));
        variantButtons()[kFilled]->click();
        drag(m_overlay, {200, 200}, {300, 260});
        const QImage drawn = exported();
        const QRect area(200, 34240, 200, 120);
        QCOMPARE(changedPixels(blank.copy(area), drawn.copy(area)).size(), area.width() * area.height());
        const QImage window = shown();
        const QRect onScreen(QPoint(200, 200) * kScale, area.size());
        // 骨架和手柄只在边缘。
        const QRect inner(50, 50, 100, 20);
        QCOMPARE(difference(drawn.copy(area).copy(inner), window.copy(onScreen).copy(inner)), "");
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void LongCaptureTest::longCaptureCanBeCopiedOrCanceled()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 500});
    QSignalSpy copied(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(scrollToolbar(), Qt::Key_Return);
    QCOMPARE(copied.count(), 1);
    QCOMPARE(difference(QGuiApplication::clipboard()->image(),
                        page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 500))),
             "");
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeStream::current);

    startLongCapture(page);
    QSignalSpy canceled(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(scrollToolbar(), Qt::Key_Escape);
    QCOMPARE(canceled.count(), 1);
    QVERIFY(!scrollToolbar());
    QVERIFY(previousAppRestored);

    startLongCapture(page);
    page.scrollTo({0, 100});
    QTemporaryDir directory;
    saveWith([&](QFileDialog *dialog) {
        // 保存对话框不能被滚动截取的窗口挡住。
        QVERIFY(!scrollToolbar());
        dialog->selectFile(directory.filePath("长图.png"));
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(QImage(directory.filePath("长图.png")).size(), QSize(1000, 1000));

    // 第一帧还没到就复制，得到的是普通截图。
    page.scroll = {};
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    QTest::keyClick(scrollToolbar(), Qt::Key_Return);
    QCOMPARE(difference(QGuiApplication::clipboard()->image(), page.content(page.visible(kSelection, {}))), "");
}

void LongCaptureTest::longCaptureReportsErrors()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 300});
    FakeStream::current->onError("屏幕录制被停止");
    const auto *message = scrollWindow("scrollPreview")->findChild<QLabel *>("message");
    QVERIFY(message->isVisible());
    QCOMPARE(message->text(), "屏幕录制被停止");
    // 已经拼好的部分还在。
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 900));
}

// 长截图时其他屏幕恢复正常使用。
void LongCaptureTest::longCaptureFreesOtherScreens()
{
    ScrollingPage page;
    open({{QRect({}, kScreenSize), page.screen()}, plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, {100, 80}, {400, 300});
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    const auto visibleOverlays = [] {
        return std::ranges::count_if(QApplication::topLevelWidgets(), [](const QWidget *window) {
            return qobject_cast<const CaptureOverlay *>(window) && window->isVisible();
        });
    };
    QCOMPARE(visibleOverlays(), 0);
    clickButton(scrollToolbar(), "长截图");
    QCOMPARE(visibleOverlays(), 1);
}

static const bool registered = registerTest<LongCaptureTest>();

#include "LongCaptureTest.moc"
