#include "support/Fixture.h"

#include <QClipboard>

#include <algorithm>

// 在截图里截图里带上鼠标指针。
class PointerTest : public Fixture {
    Q_OBJECT

private slots:
    void pointerCanBeShown_data();
    void pointerCanBeShown();
    void pointerCanBeShownBeforeSelecting();
    void pointerIsPartOfPicture();
    void mosaicFollowsPointer();
    void barcodeDoesNotDependOnContent();
    void pointerStaysOnItsScreen();
    void magnifierShowsPointer();
    void earlierCapturesKeepPointer();
    void longCaptureHasNoPointer();
    void pointerIsNotAnUndoStep();
    void pointerKeyCanBeChanged();

private:
    // 按 ` 键，显示或去掉截图那一刻的鼠标指针。
    void togglePointer() const { QTest::keyClick(m_overlay, Qt::Key_QuoteLeft); }
};

// 截图里假的鼠标指针有多大，单位是物理像素。红色的方块，四周是半透明的黑边。
constexpr QSize kPointerSize(40, 60);
constexpr int kPointerEdge = 6;

// 有鼠标指针的截图，指针的左上角在 position，单位是物理像素。和系统给的一样，多截了指针周围的一圈。
platform::ScreenFrame withPointer(platform::ScreenFrame frame, const QPoint &position)
{
    const QRect pointer(position, kPointerSize);
    const QRect area = pointer.adjusted(-90, -90, 90, 90) & frame.image.rect();
    QImage patch = frame.image.copy(area);
    patch.setDevicePixelRatio(1);
    QPainter painter(&patch);
    painter.translate(-area.topLeft());
    painter.fillRect(pointer, QColor(0, 0, 0, 100));
    painter.fillRect(pointer.adjusted(kPointerEdge, kPointerEdge, -kPointerEdge, -kPointerEdge), Qt::red);
    painter.end();
    frame.pointer = {patch, area.topLeft()};
    return frame;
}

// 一开始就截到了指针的画面。
platform::ScreenFrame drawnPointer(platform::ScreenFrame frame)
{
    frame.image.setDevicePixelRatio(1);
    QPainter(&frame.image).drawImage(frame.pointer.position, frame.pointer.image);
    frame.image.setDevicePixelRatio(kScale);
    frame.pointer = {};
    return frame;
}

void PointerTest::pointerCanBeShown_data()
{
    QTest::addColumn<QPoint>("position");
    const QPoint middle(kPointerSize.width() / 2, kPointerSize.height() / 2);
    QTest::newRow("选区里面") << kSelection.center() * kScale + QPoint(1, 1);
    QTest::newRow("选区的边上") << kSelection.topLeft() * kScale - middle;
    QTest::newRow("选区外面") << QPoint(1400, 1000);
    QTest::newRow("屏幕的角上") << QPoint(kScreenSize.width(), kScreenSize.height()) * kScale - middle;
}

void PointerTest::pointerCanBeShown()
{
    QFETCH(QPoint, position);
    const platform::ScreenFrame frame = withPointer(gradientFrame(), position);
    // 从选区里和屏幕上看到的，都要和一开始就截到指针时一样。
    openWithSelection(drawnPointer(frame));
    const QImage expected = exported();
    const QImage expectedScreen = shown();
    openWithSelection(gradientFrame());
    const QImage plain = exported();
    const QImage plainScreen = shown();

    openWithSelection(frame);
    QCOMPARE(difference(exported(), plain), "");
    QCOMPARE(difference(shown(), plainScreen), "");
    QVERIFY(repaintsEverythingChangedBy([this] { togglePointer(); }));
    QCOMPARE(difference(exported(), expected), "");
    QCOMPARE(difference(shown(), expectedScreen), "");
    togglePointer();
    QCOMPARE(difference(exported(), plain), "");
    QCOMPARE(difference(shown(), plainScreen), "");
    togglePointer();
    // 选区变了，指针留在原来的位置。
    drag(m_overlay, kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()), {800, 600});
    const QRect larger(kSelection.topLeft() * kScale, QSize(700, 520) * kScale);
    QCOMPARE(difference(exported(), drawnPointer(frame).image.copy(larger)), "");
    const QImage image = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);

    // 下次截图又从不显示开始。
    openWithSelection(frame);
    QCOMPARE(difference(shown(), plainScreen), "");
}

// 还没有框选时也能显示和去掉，压暗的地方、预览框和放大镜里都马上跟着变。
void PointerTest::pointerCanBeShownBeforeSelecting()
{
    // 指针的左上角在 position，鼠标还停在上面，它有一部分在窗口外面。
    const QPoint position(300, 200);
    const QPoint mouse = position + QPoint(5, 5);
    const platform::ScreenFrame frame = withPointer(gradientFrame(), position * kScale);
    const auto openAt = [&](const platform::ScreenFrame &screen) {
        open({screen}, {{.geometry = {100, 100, 210, 120}}});
        hover(m_overlay, mouse);
        skipMotion();
    };
    openAt(drawnPointer(frame));
    const QImage expected = shown();
    const QString expectedColor = magnifierText("color");
    openAt(frame);
    const QImage plain = shown();
    const QString plainColor = magnifierText("color");
    QVERIFY(plainColor != expectedColor);

    QVERIFY(repaintsEverythingChangedBy([this] { togglePointer(); }));
    QCOMPARE(difference(shown(), expected), "");
    QCOMPARE(magnifierText("color"), expectedColor);
    togglePointer();
    QCOMPARE(difference(shown(), plain), "");
    QCOMPARE(magnifierText("color"), plainColor);

    // 框选以后指针还在，仍然可以去掉。
    togglePointer();
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QRect area(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    QCOMPARE(difference(exported(), drawnPointer(frame).image.copy(area)), "");
    togglePointer();
    QCOMPARE(difference(exported(), frame.image.copy(area)), "");

    // 放弃选区以后也一样。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, mouse);
    QVERIFY(!m_overlay->hasSelection());
    togglePointer();
    hover(m_overlay, mouse);
    skipMotion();
    QCOMPARE(difference(shown(), expected), "");
}

// 指针和画面里的其他内容一样：标注画在它上面，固定、识别文字时也有它。
void PointerTest::pointerIsPartOfPicture()
{
    const platform::ScreenFrame frame = withPointer(gradientFrame(), kSelection.center() * kScale);
    const auto drawOver = [this] {
        QVERIFY(openTool(toolSpec(Tool::Arrow)));
        drag(m_overlay, kSelection.center() - QPoint(60, 40), kSelection.center() + QPoint(60, 40));
        closeTool();
    };
    openWithSelection(drawnPointer(frame));
    drawOver();
    const QImage expected = exported();
    // 先画标注还是先显示指针都一样。
    openWithSelection(frame);
    drawOver();
    togglePointer();
    QCOMPARE(difference(exported(), expected), "");
    openWithSelection(frame);
    togglePointer();
    drawOver();
    QCOMPARE(difference(exported(), expected), "");
    QTest::keyClick(m_overlay, Qt::Key_F);
    QCOMPARE(difference(copiedPin(pins().first()), expected), "");

    // 指针挡住的文字认不出来。
    platform::ScreenFrame text = textFrame({{{120, 120}, "OCR 提取文字"}, {{120, 200}, "第二行"}});
    text.pointer = {text.image.copy(QRect(QPoint(200, 160), QSize(400, 100))), {200, 160}};
    text.pointer.image.fill(Qt::white);
    openWithSelection(text);
    togglePointer();
    QCOMPARE(recognizedText(), "第二行");

    // 屏幕上没有指针时什么也不变。
    openWithSelection(gradientFrame());
    const QImage before = shown();
    togglePointer();
    QCOMPARE(difference(shown(), before), "");
}

// 马赛克盖住指针，颜色跟着指针变，离得远的地方不变。
void PointerTest::mosaicFollowsPointer()
{
    const QPoint position(420, 400);
    const QPoint inSelection = position - kSelection.topLeft() * kScale;
    const QPoint middle = inSelection + QPoint(kPointerSize.width(), kPointerSize.height()) / 2;
    const auto onlyNearPointer = [&](const QList<QPoint> &pixels) {
        const QRect nearby = QRect(inSelection, kPointerSize).adjusted(-200, -200, 200, 200);
        return std::ranges::all_of(pixels, [&](const QPoint &pixel) { return nearby.contains(pixel); });
    };
    // 渐变的画面上，重新取色就会变。
    const platform::ScreenFrame frame = withPointer(gradientFrame(), position);
    openWithSelection(frame);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    drag(m_overlay, {90, 70}, {650, 450});
    closeTool();
    const QImage covered = exported();
    togglePointer();
    const QImage tinted = exported();
    QVERIFY(tinted.pixel(middle) != covered.pixel(middle));
    QVERIFY(onlyNearPointer(changedPixels(covered, tinted)));
    togglePointer();
    QVERIFY(onlyNearPointer(changedPixels(covered, exported())));
    // 把选区拖大，原来在外面的地方也盖着。
    drag(m_overlay, {600, 380}, {650, 450});
    const QImage larger = exported();
    const QImage original = frame.image.copy(QRect(kSelection.topLeft() * kScale, larger.size()));
    QVERIFY(changedPixels(original, larger).size() > larger.width() * larger.height() * 9 / 10);

    // 先显示指针再打码也一样。指针去掉以后，矩形和笔迹里都不留痕迹。
    for (const bool brush : {false, true}) {
        openWithSelection(withPointer(plainFrame(), position));
        const QImage white = exported();
        togglePointer();
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        if (brush)
            QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
        const QPoint center = kSelection.topLeft() + middle / kScale;
        drag(m_overlay, center - QPoint(40, brush ? 0 : 40), center + QPoint(40, brush ? 0 : 40));
        closeTool();
        // 盖住指针的几格混进了它的颜色，看不到原来的红色。
        const QImage mixed = exported();
        QVERIFY(mixed != white);
        QVERIFY(mixed.pixelColor(middle).green() > 0);
        togglePointer();
        QCOMPARE(difference(exported(), white), "");
    }
}

// 条形码下面多了或少了指针，画出来的一模一样，所以看不出盖住的是什么。旁边的指针也不影响它。
void PointerTest::barcodeDoesNotDependOnContent()
{
    const QPoint position(420, 400);
    openWithSelection(withPointer(gradientFrame(), position));
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[kBarcode]->click();
    const QRect pointer(position / kScale, kPointerSize / kScale);
    drag(m_overlay, pointer.topLeft() - QPoint(30, 4), pointer.bottomRight() + QPoint(30, 5));
    closeTool();
    const QImage covered = exported();
    togglePointer();
    QCOMPARE(difference(exported(), covered), "");
    togglePointer();
    QCOMPARE(difference(exported(), covered), "");
}

void PointerTest::pointerStaysOnItsScreen()
{
    const QPoint origin(kScreenSize.width(), 0);
    const platform::ScreenFrame pointed = withPointer(plainFrame(origin), {300, 200});
    open({plainFrame(), drawnPointer(pointed)});
    const QImage expected = secondOverlay()->grab().toImage();

    open({plainFrame(), pointed});
    const QImage plain = secondOverlay()->grab().toImage();
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage first = shown();
    togglePointer();
    QCOMPARE(difference(shown(), first), "");
    QCOMPARE(difference(secondOverlay()->grab().toImage(), expected), "");
    togglePointer();
    QCOMPARE(difference(secondOverlay()->grab().toImage(), plain), "");
    // 改到那块屏幕上框选，指针也截得进去。
    togglePointer();
    drag(secondOverlay(), {100, 80}, {300, 200});
    const QRect area(QPoint(100, 80) * kScale, QSize(200, 120) * kScale);
    QCOMPARE(difference(secondOverlay()->selectedImage(), drawnPointer(pointed).image.copy(area)), "");
}

// 拖动选区的边时，放大镜里的像素和看到的一样。
void PointerTest::magnifierShowsPointer()
{
    openWithSelection(withPointer(plainFrame(), QPoint(400, 300) * kScale));
    const auto colorAtPointer = [this] {
        pressMouse(m_overlay, m_overlay->selection().topLeft());
        QTest::mouseMove(m_overlay, {410, 315});
        const QString color = magnifierText("color");
        QTest::mouseMove(m_overlay, kSelection.topLeft());
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, kSelection.topLeft());
        return color;
    };
    QCOMPARE(colorAtPointer(), "#ffffff");
    togglePointer();
    const auto toSRgb = QColorSpace(QColorSpace::DisplayP3).transformationToColorSpace(QColorSpace::SRgb);
    QCOMPARE(colorAtPointer(), toSRgb.map(QColor(Qt::red)).name());
    togglePointer();
    QCOMPARE(colorAtPointer(), "#ffffff");
}

// 以前的截图各自记着有没有显示指针，互不影响。
void PointerTest::earlierCapturesKeepPointer()
{
    const QPoint position(420, 400);
    const auto addMosaic = [this] {
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        drag(m_overlay, {180, 170}, {300, 280});
        closeTool();
    };
    const platform::ScreenFrame first = withPointer(plainFrame(), position);
    openWithSelection(first);
    addMosaic();
    const QImage plain = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    const platform::ScreenFrame second = withPointer(gradientFrame(), position + QPoint(300, 0));
    openWithSelection(second);
    const QImage current = exported();
    showEarlier();
    QCOMPARE(difference(exported(), plain), "");
    togglePointer();
    const QImage pointed = exported();
    QVERIFY(pointed != plain);
    showLater();
    QCOMPARE(difference(exported(), current), "");
    togglePointer();
    const QRect area(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    QCOMPARE(difference(exported(), drawnPointer(second).image.copy(area)), "");
    showEarlier();
    QCOMPARE(difference(exported(), pointed), "");
    togglePointer();
    QCOMPARE(difference(exported(), plain), "");
    togglePointer();

    // 没有复制，原来那次不变。
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), plain), "");
    // 显示指针以后复制成新的一次，原来那次仍然没有指针，马赛克里也没有。
    togglePointer();
    QTest::keyClick(m_overlay, Qt::Key_Return);
    open({plainFrame()});
    for (int i = 0; i < 2; ++i) {
        showEarlier();
        const QImage image = exported();
        QVERIFY(changedPixels(plain, image).size() > 1000);
        showEarlier();
        QCOMPARE(difference(exported(), plain), "");
        showLater();
        QVERIFY(changedPixels(plain, exported()).size() > 1000);
        showLater();
    }
}

// 长图是滚动时拼出来的，没有截图那一刻的指针。
void PointerTest::longCaptureHasNoPointer()
{
    const ScrollingPage page;
    const platform::ScreenFrame frame =
        withPointer({QRect({}, kScreenSize), page.screen()}, kSelection.center() * kScale);
    const QRect area(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    const QImage plain = frame.image.copy(area);
    const QImage pointed = drawnPointer(frame).image.copy(area);
    openWithSelection(frame);
    togglePointer();
    QCOMPARE(difference(exported(), pointed), "");
    clickButton(toolbar(), "长截图");
    QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
    page.sendFrame();
    QTest::keyClick(scrollToolbar(), Qt::Key_QuoteLeft);
    QCOMPARE(difference(stoppedLongCapture(), plain), "");
    const QImage view = shown();
    togglePointer();
    QCOMPARE(difference(exported(), plain), "");
    QCOMPARE(difference(shown(), view), "");

    // 放弃长图，回到原来定格的画面，指针还在，可以去掉。
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 200});
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QCOMPARE(difference(exported(), pointed), "");
    togglePointer();
    QCOMPARE(difference(exported(), plain), "");
}

void PointerTest::pointerIsNotAnUndoStep()
{
    openWithSelection(withPointer(plainFrame(), QPoint(450, 300) * kScale));
    const QImage plain = exported();
    togglePointer();
    QVERIFY(!canUndo());
    const QImage pointed = exported();
    QVERIFY(pointed != plain);
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {150, 120}, {250, 200});
    togglePointer();
    const QImage drawn = exported();
    togglePointer();
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QVERIFY(!canUndo());
    QCOMPARE(difference(exported(), pointed), "");
    togglePointer();
    QVERIFY(canRedo());
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), drawn), "");

    // 写文字时按键属于输入框。
    clickAndType({300, 200}, "字");
    typeKeys("`");
    QCOMPARE(textEditor()->toPlainText(), "字`");
    QCOMPARE(exported().pixelColor(QPoint(460, 315) * kScale - kSelection.topLeft() * kScale), QColor(Qt::white));
}

void PointerTest::pointerKeyCanBeChanged()
{
    const platform::ScreenFrame frame = withPointer(plainFrame(), QPoint(450, 300) * kScale);
    openShortcuts();
    QCOMPARE(shownShortcut("截图里带上鼠标指针"), "`");
    changeShortcut("箭头", Qt::Key_QuoteLeft);
    QCOMPARE(shortcutProblem("箭头"), "“`”已用于“截图里带上鼠标指针”，请换一个");
    // 框选前就有用处的键，只有选好区域以后才用的功能可以用。
    changeShortcut("箭头", Qt::Key_C);
    QCOMPARE(shownShortcut("箭头"), "C");
    changeShortcut("箭头", Qt::Key_1);
    changeShortcut("截图里带上鼠标指针", Qt::Key_K);
    QCOMPARE(shownShortcut("截图里带上鼠标指针"), "K");
    openWithSelection(frame);
    // 只有快捷键，工具栏上没有按钮。
    QVERIFY(!buttonIn(toolbar(), "截图里带上鼠标指针"));
    const QImage plain = exported();
    togglePointer();
    QCOMPARE(difference(exported(), plain), "");
    QTest::keyClick(m_overlay, Qt::Key_K);
    QVERIFY(exported() != plain);
}

static const bool registered = registerTest<PointerTest>();

#include "PointerTest.moc"
