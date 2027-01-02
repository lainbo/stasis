#include "support/SizeFixture.h"

#include <QSignalSpy>

namespace {

// 几块屏幕按桌面上的位置拼起来，按最大的缩放比例 scale 放大，坐标从桌面的原点算起。
QImage desktopOf(const QList<platform::ScreenFrame> &frames, const QSize &size, qreal scale)
{
    QImage image((QSizeF(size) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter painter(&image);
    for (const platform::ScreenFrame &frame : frames) {
        QImage picture = frame.image;
        picture.setDevicePixelRatio(1);
        const QRect place = frame.geometry;
        painter.drawImage(QRect((QPointF(place.topLeft()) * scale).toPoint(), (QSizeF(place.size()) * scale).toSize()),
                          picture);
    }
    return image;
}

} // namespace

// 输入了奇数个像素，选区的边在一个逻辑像素的中间时，用到选区的功能都和截出来的一致。
class ExactSelectionTest : public SizeFixture {
    Q_OBJECT

private slots:
    void annotationsStayInPlace();
    void longCaptureHasTypedWidth_data();
    void longCaptureHasTypedWidth();
    void recordingKeepsTypedSize();
    void pinShowsEveryPixel();
    void codesAreFoundInTypedSize();
    void earlierCapturesKeepTheirSize();
    void lastSelectionIsRestoredExactly();
    void delayedCaptureHasTypedSize();
    void sizeAcrossScreensIsExact();
    void sizeStaysExactWhenSelectionLeavesSharpScreen();
    void sizeStaysExactWhenSelectionReachesSharpScreen();
    void sizeIsShownOnFirstScreen();
    void selectionAtScreenEdgeStaysOnOneScreen();
};

void ExactSelectionTest::annotationsStayInPlace()
{
    const auto annotate = [this](const QRect &selection, const QSize &size) {
        openAt(gradientFrame(), selection);
        typeSize(size);
        openShape(Tool::Rectangle, kFilled);
        drag(m_overlay, {600, 450}, {700, 520});
        openShape(Tool::Ellipse, kOutlined);
        drag(m_overlay, {520, 470}, {641, 561});
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        variantButtons()[kBarcode]->click();
        drag(m_overlay, {480, 400}, {560, 440});
        closeTool();
    };
    annotate({0, 0, 800, 600}, {1600, 1200});
    const QImage whole = exported();
    annotate({450, 380, 200, 150}, {801, 501});
    const QImage part = exported();
    QCOMPARE(part.size(), QSize(801, 501));
    // 条形码的条纹是随机的，它的位置和大小一样就行。
    const QImage expected = whole.copy(799, 699, 801, 501);
    for (const QPoint &pixel : changedPixels(expected, part))
        QVERIFY(QRect(960 - 799, 800 - 699, 160, 80).contains(pixel));
    // 屏幕上看到的也一样。
    const QImage screen = shownAt(kScale).copy(799, 699, 801, 501);
    for (const QPoint &pixel : changedPixels(part, screen))
        QVERIFY(!part.rect().adjusted(20, 20, -20, -20).contains(pixel));
}

void ExactSelectionTest::longCaptureHasTypedWidth_data()
{
    QTest::addColumn<QRect>("selection");
    QTest::addColumn<bool>("isVertical");
    QTest::newRow("上下滚动") << QRect(100, 80, 300, 200) << true;
    // 左上角也在半个逻辑像素上。
    QTest::newRow("上下滚动，靠着右下角") << QRect(700, 500, 100, 100) << true;
    QTest::newRow("左右滚动") << QRect(100, 80, 300, 200) << false;
}

void ExactSelectionTest::longCaptureHasTypedWidth()
{
    QFETCH(QRect, selection);
    QFETCH(bool, isVertical);
    const QSize size(601, 401);
    ScrollingPage page(isVertical ? QSize(1360, 6000) : QSize(6000, 1080));
    openAt({QRect({}, kScreenSize), page.screen()}, selection);
    typeSize(size);
    // 选区占的像素。
    const QRect pixels((m_overlay->exactSelection().topLeft() * kScale).toPoint(), size);
    const QImage shot = exported();
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    if (!isVertical)
        clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    const QPoint distance = isVertical ? QPoint(0, 700) : QPoint(700, 0);
    page.scrollTo(distance);
    const QImage image = stoppedLongCapture();
    const QSize whole = size + QSize(distance.x(), distance.y());
    QCOMPARE(image.size(), whole);
    // 开头是没有滚动时就看得到的。靠着右下角时，最下面有一部分在网页外面。
    const int rows =
        std::min(size.height(), (ScrollingPage::kArea.y() + ScrollingPage::kArea.height()) * 2 - pixels.y());
    QCOMPARE(difference(image.copy(0, 0, size.width(), rows), shot.copy(0, 0, size.width(), rows)), "");
    // 翻到最后，选区里显示的是长图的末尾。
    const QImage screen = shown().copy(pixels.adjusted(20, 20, -20, -20));
    const QImage last = image.copy(QRect(QPoint(distance.x(), distance.y()), size)).copy(20, 20, 561, 361);
    QCOMPARE(difference(screen, last), "");
}

void ExactSelectionTest::recordingKeepsTypedSize()
{
    openAt(gradientFrame(), kSelection);
    chooseRatio("4:3");
    type(widthField(), "801");
    QCOMPARE(shownSize(), text({801, 601}));
    const QImage before = exported();
    clickButton(toolbar(), "录屏");
    QVERIFY(recordingBar());
    // 边框在选区外面，里面一个像素也不盖住。
    QImage frame(kScreenSize * kScale, QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::transparent);
    frame.setDevicePixelRatio(kScale);
    recordingFrame()->render(&frame, {}, {}, QWidget::DrawChildren);
    QCOMPARE(frame.pixelColor(200 + 800, 160 + 100).alpha(), 0);
    QCOMPARE(frame.pixelColor(200 + 801, 160 + 100).alpha(), 255);
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current);
    QCOMPARE(FakeRecording::current->options.size, QSize(800, 600));
    QCOMPARE(FakeRecording::current->options.area, QRectF(100, 80, 400, 300));

    openAt(gradientFrame(), kSelection);
    chooseRatio("4:3");
    type(widthField(), "801");
    clickButton(toolbar(), "录屏");
    clickButton(recordingBar(), "录屏");
    QVERIFY(m_overlay->isVisible());
    QCOMPARE(difference(exported(), before), "");
    // 在录屏的界面里拖动边框，也保持比例。
    clickButton(toolbar(), "录屏");
    QWidget *edge = recordingEdge({500, 200});
    QVERIFY(edge);
    QTest::mousePress(edge, Qt::LeftButton, {}, edge->mapFromGlobal(QPoint(500, 200)));
    QTest::mouseMove(edge, edge->mapFromGlobal(QPoint(550, 200)));
    QTest::mouseRelease(edge, Qt::LeftButton, {}, edge->mapFromGlobal(QPoint(550, 200)));
    clickButton(recordingBar(), "录屏");
    QCOMPARE(shownSize(), text({901, 676}));
}

void ExactSelectionTest::pinShowsEveryPixel()
{
    const QSize size(801, 501);
    openAt(gradientFrame(), kSelection);
    typeSize(size);
    const QImage image = exported();
    clickButton(toolbar(), "贴到屏幕上");
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    // 窗口的大小是整数个逻辑像素，比图片多出来的地方是透明的，图片没有拉伸。
    QCOMPARE(pin->size() * kScale, QSize(802, 502));
    QImage screen(pin->size() * kScale, QImage::Format_ARGB32_Premultiplied);
    screen.fill(Qt::transparent);
    screen.setDevicePixelRatio(kScale);
    pin->render(&screen, {}, {}, QWidget::DrawChildren);
    QCOMPARE(difference(screen.copy({QPoint(), size}), image), "");
    QCOMPARE(screen.pixelColor(801, 100).alpha(), 0);
    QCOMPARE(screen.pixelColor(100, 501).alpha(), 0);
    QCOMPARE(difference(copiedPin(pin), image), "");
}

void ExactSelectionTest::codesAreFoundInTypedSize()
{
    openAt(qrFrame({{{300, 200}, "Stasis"}}), kSelection);
    typeSize({801, 501});
    QVERIFY(openQrCard({300, 200}));
}

void ExactSelectionTest::earlierCapturesKeepTheirSize()
{
    openAt(gradientFrame(), {500, 350, 200, 150});
    chooseRatio("16:9");
    type(widthField(), "901");
    QCOMPARE(shownSize(), text({901, 507}));
    const QImage before = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openAt(plainFrame(), kSelection);
    typeSize({701, 501});
    showEarlier();
    QCOMPARE(shownSize(), text({901, 507}));
    QCOMPARE(ratioButton()->text(), "16:9");
    QCOMPARE(difference(exported(), before), "");
    // 右下角往里拖一个逻辑像素，高仍然按比例算。
    drag(m_overlay, m_overlay->exactSelection().bottomRight().toPoint(), {799, 599});
    QCOMPARE(shownSize(), text({899, 506}));
    showLater();
    QCOMPARE(shownSize(), text({701, 501}));
    QCOMPARE(ratioButton()->text(), "自由");
    drag(m_overlay, {100, 150}, {110, 150});
    QCOMPARE(shownSize(), text({681, 501}));
}

void ExactSelectionTest::lastSelectionIsRestoredExactly()
{
    openAt(gradientFrame(), {500, 350, 200, 150});
    typeSize({801, 501});
    const QImage before = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({gradientFrame()});
    QTest::keyClick(m_overlay, Qt::Key_Space);
    QCOMPARE(shownSize(), text({801, 501}));
    QCOMPARE(difference(exported(), before), "");
    // 恢复的位置和大小与上次完全相同，不按现在的比例调整，比例变回自由。
    openAt(gradientFrame(), kSelection);
    chooseRatio("1:1");
    QTest::keyClick(m_overlay, Qt::Key_Space);
    QCOMPARE(difference(exported(), before), "");
    QCOMPARE(ratioButton()->text(), "自由");
}

void ExactSelectionTest::delayedCaptureHasTypedSize()
{
    const platform::ScreenFrame frame = gradientFrame();
    openAt(frame, {500, 350, 200, 150});
    typeSize({801, 501});
    const QImage before = exported();
    QSignalSpy ended(m_session.get(), &CaptureSession::delayEnded);
    QTest::keyClick(m_overlay, Qt::Key_T);
    auto *menu = m_overlay->findChild<CaptureToolbar *>("delayMenu");
    QVERIFY(menu->isVisible());
    clickButton(menu, "3 秒");
    clickButton(menu, "开始");
    // 边框正好围着要截的内容。
    QImage border(kScreenSize * kScale, QImage::Format_ARGB32_Premultiplied);
    border.fill(Qt::transparent);
    border.setDevicePixelRatio(kScale);
    scrollWindow("countdownFrame")->render(&border, {}, {}, QWidget::DrawChildren);
    QCOMPARE(border.pixelColor(798, 900).alpha(), 255);
    QCOMPARE(border.pixelColor(799, 900).alpha(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(ended.count(), 1, 6000);
    const QRect screen = ended.first()[0].toRect();
    const QRectF selection = ended.first()[1].toRectF();
    open({frame}, {}, [&](CaptureSession *session) { session->startWith(screen, selection); });
    QCOMPARE(shownSize(), text({801, 501}));
    QCOMPARE(difference(exported(), before), "");
}

void ExactSelectionTest::sizeAcrossScreensIsExact()
{
    const QRect second(800, 100, 700, 600);
    for (const auto &[left, right] : {std::pair(2.0, 2.0), {1.5, 1.5}, {2.0, 1.0}, {1.0, 2.0}, {1.0, 1.0}}) {
        const qreal scale = std::max(left, right);
        const QList<platform::ScreenFrame> frames{frameAt(left), frameAt(right, second)};
        const QImage desktop = desktopOf(frames, {1500, 700}, scale);
        open(frames);
        drag(m_overlay, {600, 200}, {1100, 400});
        QVERIFY(QTest::qWaitForWindowActive(secondOverlay()));
        QCOMPARE(shownSize(), text((QSizeF(500, 200) * scale).toSize()));
        const QSize size(int(400 * scale) + 1, int(250 * scale) + 1);
        typeSize(size);
        const QImage image = exportedAnywhere();
        QCOMPARE(difference(image, desktop.copy(QRect((QPointF(600, 200) * scale).toPoint(), size))), "");
        // 右边放不下，往回挪。
        const int wide = int(1000 * scale) + 1;
        type(widthField(), QString::number(wide));
        const QRect moved(desktop.width() - wide, qRound(200 * scale), wide, size.height());
        QCOMPARE(difference(exportedAnywhere(), desktop.copy(moved)), "");
        // 最多和两块屏幕合起来一样大。
        type(widthField(), QString::number(desktop.width() + 1));
        QCOMPARE(hint(), QString("可以填 1 到 %1").arg(desktop.width()));
        QTest::keyClick(widthField(), Qt::Key_Escape);
        // 比例也按拼起来的像素算。
        chooseRatio("16:9");
        QCOMPARE(exportedAnywhere().size(), QSize(wide, qRound(wide * 9 / 16.0)));
        QCOMPARE(shownSize(), text(exportedAnywhere().size()));
    }
}

void ExactSelectionTest::sizeStaysExactWhenSelectionLeavesSharpScreen()
{
    const QList<platform::ScreenFrame> frames{frameAt(1), frameAt(2, {800, 0, 800, 600})};
    const auto select = [&](const QPoint &from, const QPoint &to) {
        open(frames);
        drag(m_overlay, from, to);
        QVERIFY(QTest::qWaitForWindowActive(secondOverlay()));
    };
    select({100, 100}, {1100, 400});
    QCOMPARE(shownSize(), text({2000, 600}));
    type(widthField(), "201");
    QCOMPARE(shownSize(), text({201, 600}));
    // 左边是 1 倍，600 像素高正好是整块屏幕。
    QCOMPARE(difference(exportedAnywhere(), frames[0].image.copy(100, 0, 201, 600)), "");

    // 左边放不下 1001 像素，挪到仍然铺着右边那块。
    select({100, 100}, {1100, 400});
    type(widthField(), "1001");
    QCOMPARE(shownSize(), text({1001, 600}));
    const QImage desktop = desktopOf(frames, {1600, 600}, 2);
    QCOMPARE(difference(exportedAnywhere(), desktop.copy(2200 - 1001, 200, 1001, 600)), "");

    // 左上角在没有屏幕的地方。缩到两块屏幕都铺不到时，挪到仍然铺着原来那块的地方。
    const QList<platform::ScreenFrame> stairs{frameAt(2, {0, 300, 800, 600}), frameAt(2, {800, 0, 800, 600})};
    open(stairs);
    drag(m_overlay, {700, 100}, {900, -200});
    QVERIFY(QTest::qWaitForWindowActive(secondOverlay()));
    QCOMPARE(shownSize(), text({400, 600}));
    type(heightField(), "101");
    QCOMPARE(exportedAnywhere().size(), QSize(400, 101));
    auto *width = secondOverlay()->findChild<QLineEdit *>("selectionWidth");
    QVERIFY(width->isVisible());
    type(width, "51");
    QCOMPARE(difference(exportedAnywhere(), stairs[1].image.copy(0, 200, 51, 101)), "");
}

void ExactSelectionTest::sizeStaysExactWhenSelectionReachesSharpScreen()
{
    // 中间的屏幕低一截，缩放是 2 倍。选区从它上面跨过去，变高以后才铺到它。
    open({frameAt(1), frameAt(2, {800, 400, 600, 600}), frameAt(1, {1400, 0, 800, 600})});
    drag(m_overlay, {100, 100}, {2100, 300});
    QCOMPARE(exportedAnywhere().size(), QSize(2000, 200));
    hover(m_overlay, {400, 200});
    type(heightField(), "501");
    QCOMPARE(exportedAnywhere().size(), QSize(2000, 501));
}

void ExactSelectionTest::sizeIsShownOnFirstScreen()
{
    open({gradientFrame(), plainFrame({800, 0})});
    drag(m_overlay, {600, 200}, {1100, 400});
    CaptureOverlay *right = secondOverlay();
    QVERIFY(right->hasSelection() && sizeBar());
    QVERIFY(!right->findChild<QWidget *>("selectionSize")->isVisible());
    // 输入时鼠标经过另一块屏幕，不会打断。
    startTyping(widthField(), "90");
    hover(right, {100, 300});
    QVERIFY(widthField()->hasFocus());
    typeKeys("1");
    // 在另一块屏幕上点一下，生效。
    QTest::mouseClick(right, Qt::LeftButton, {}, {100, 300});
    QCOMPARE(shownSize(), text({901, 400}));
    QCOMPARE(exportedAnywhere().size(), QSize(901, 400));
    // 选区缩到只在左边以后，仍然能在左边接着输入。
    type(widthField(), "301");
    QCOMPARE(exportedAnywhere().size(), QSize(301, 400));
    chooseRatio("1:1");
    QCOMPARE(shownSize(), text({301, 301}));
    // 右边单独的选区也用这个比例。
    drag(right, {300, 300}, {500, 330});
    QVERIFY(right->findChild<QWidget *>("selectionSize")->isVisible());
    QCOMPARE(right->selection(), QRect(300, 300, 200, 200));
}

void ExactSelectionTest::selectionAtScreenEdgeStaysOnOneScreen()
{
    // 选区在右边那块屏幕里，右边放不下，往回挪到贴着屏幕边缘。
    const QList<platform::ScreenFrame> frames{frameAt(1.5), frameAt(1.5, {800, 0, 800, 600})};
    open(frames);
    drag(secondOverlay(), {520, 100}, {525, 300});
    // QTest 按下鼠标时不会像系统那样激活窗口。
    secondOverlay()->activateWindow();
    type(secondOverlay()->findChild<QLineEdit *>("selectionWidth"), "421");
    QCOMPARE(difference(exportedAnywhere(), frames[1].image.copy(1200 - 421, 150, 421, 300)), "");
    // 没有跨屏，仍然可以截长图和录屏。
    QVERIFY(isButtonEnabled("长截图") && isButtonEnabled("录屏"));
}

static const bool registered = registerTest<ExactSelectionTest>();
#include "ExactSelectionTest.moc"
