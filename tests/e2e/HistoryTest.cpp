#include "support/Fixture.h"

#include <QClipboard>
#include <QCursor>
#include <QSpinBox>

#include <numeric>

// 回到以前的截图，恢复上次的选区。
class HistoryTest : public Fixture {
    Q_OBJECT

private slots:
    void earlierCapturesCanBeShown();
    void earlierAnnotationsCanBeEdited_data() { everyVariant_data(); }
    void earlierAnnotationsCanBeEdited();
    void currentCaptureIsKeptWhileBrowsing();
    void onlyFinishedCapturesAreKept();
    void earlierCaptureCanBeReselected();
    void earlierLongCaptureCanBeShown();
    void longCaptureContinuesAfterBrowsing();
    void earlierCapturesFollowScreens();
    void numbersAndMaskFollowShownCapture();
    void browsingDiscardsSmartMosaic();
    void oldestCapturesAreForgotten();
    void historyLimitCanBeChanged();
    void lastSelectionCanBeRestored();
    void canceledSelectionIsNotRestored();
    void restoreKeyHasNoOtherUse();
    void restoredSelectionFollowsScreens();
    void browsingKeepsLastSelection();
    void restoredSelectionStartsBlank();
    void longCaptureSelectionCanBeRestored();

private:
    // 按 < 键，回到上一次截图。
    void showEarlier() const { QTest::keyClick(m_overlay, Qt::Key_Comma); }
    // 截几次图，选区的宽度依次是 first 到 last。
    void takeCaptures(int first, int last);
    // 重新开始截图，一直往回翻，返回每次的选区宽度，从新到旧。
    QList<int> rememberedCaptures();
    // 按 > 键，换成下一次截图，最后是现在的画面。
    void showLater() const { QTest::keyClick(m_overlay, Qt::Key_Period); }
    // 按空格键，恢复上次的选区。
    void restoreSelection() const { QTest::keyClick(m_overlay, Qt::Key_Space); }
    // shown()，长截图按钮涂白。看以前的截图时它不能用，颜色变浅。
    QImage shownBesidesLongCapture() const;
};

QImage HistoryTest::shownBesidesLongCapture() const
{
    QImage image = shown();
    for (const QToolButton *button : toolbar()->findChildren<QToolButton *>()) {
        if (button->isVisible() && button->defaultAction()->text() == "长截图")
            QPainter(&image).fillRect(QRect(button->mapTo(m_view, QPoint()), button->size()), Qt::white);
    }
    return image;
}

// 截图界面整个换成那次截图完成时的样子，最后回到现在的画面。
void HistoryTest::earlierCapturesCanBeShown()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 200}, {420, 260});
    closeTool();
    const QImage first = shownBesidesLongCapture();
    const QImage firstImage = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    const QRect selection(300, 340, 200, 120);
    open({grayFrame()});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    const QImage second = shownBesidesLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_F);
    QCOMPARE(pins().size(), 1);

    // 还没有选区时就可以用。
    open({plainFrame()});
    const QImage current = shownBesidesLongCapture();
    QVERIFY(repaintsEverythingChangedBy([this] { showEarlier(); }));
    QCOMPARE(difference(shownBesidesLongCapture(), second), "");
    QCOMPARE(m_overlay->selection(), selection);
    QVERIFY(repaintsEverythingChangedBy([this] { showEarlier(); }));
    QCOMPARE(difference(shownBesidesLongCapture(), first), "");
    QCOMPARE(m_overlay->selection(), kSelection);
    // 没有更早的了。
    showEarlier();
    QCOMPARE(difference(shownBesidesLongCapture(), first), "");
    showLater();
    QCOMPARE(difference(shownBesidesLongCapture(), second), "");
    showLater();
    QCOMPARE(difference(shownBesidesLongCapture(), current), "");
    QVERIFY(!m_overlay->hasSelection());
    showLater();
    QCOMPARE(difference(shownBesidesLongCapture(), current), "");

    // 按住 Shift 也一样。
    for (const Qt::Key key : {Qt::Key_Comma, Qt::Key_Comma, Qt::Key_Period, Qt::Key_Comma})
        QTest::keyClick(m_overlay, key, Qt::ShiftModifier);
    QCOMPARE(difference(exported(), firstImage), "");
    // 当时没有截进去的也还在，可以把选区拖大。
    drag(m_overlay, kSelection.topLeft(), {10, 10});
    QCOMPARE(m_overlay->selection(), QRect(10, 10, 590, 370));
    const QImage larger = exported();
    QCOMPARE(larger.copy(0, 0, 180, 140), gradientFrame().image.copy(20, 20, 180, 140));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(QGuiApplication::clipboard()->image(), larger);

    // 刚复制的成了最近的一次，原来那次没有变。
    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), larger), "");
    showEarlier();
    showEarlier();
    QCOMPARE(difference(exported(), firstImage), "");
}

// 每种标注都能接着改，改过以后，原来那次截图不变。
void HistoryTest::earlierAnnotationsCanBeEdited()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    openWithSelection(gradientFrame());
    const QImage blank = exported();
    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    draw(spec, {200, 200}, {420, 210});
    const QImage drawn = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection();
    showEarlier();
    QCOMPARE(openedTool(), "");
    QCOMPARE(difference(exported(), drawn), "");
    const QPoint middle(310, 205);
    const auto toMiddle = [&](const QPoint &pixel) {
        return (kSelection.topLeft() + pixel / kScale - middle).manhattanLength();
    };
    const QList<QPoint> pixels = changedPixels(blank, drawn);
    const QPoint grab = kSelection.topLeft() + *std::ranges::min_element(pixels, {}, toMiddle) / kScale;
    drag(m_overlay, grab, grab + QPoint(24, 16));
    QCOMPARE(m_overlay->selection(), kSelection);
    const QImage moved = exported();
    QVERIFY(moved != drawn);
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), moved), "");
    showEarlier();
    QCOMPARE(difference(exported(), drawn), "");
    // 当时画的也可以撤销。
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), blank), "");
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), drawn), "");
}

void HistoryTest::currentCaptureIsKeptWhileBrowsing()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection(grayFrame());
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    // 写文字时，按键属于输入框。
    clickAndType({350, 200}, "文字");
    typeKeys(",.");
    QCOMPARE(textEditor()->toPlainText(), "文字,.");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage drawn = exported();
    showEarlier();
    QCOMPARE(openedTool(), "");
    QVERIFY(!canUndo());
    // 在以前的截图上画的，来回切换时也留着。
    QVERIFY(openTool(toolSpec(Tool::Ellipse)));
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage earlier = exported();
    showLater();
    QCOMPARE(openedTool(), "");
    QCOMPARE(difference(exported(), drawn), "");
    showEarlier();
    QCOMPARE(difference(exported(), earlier), "");
    showLater();
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), blank), "");

    // 正在拖动时不切换。
    pressMouse(m_overlay, {300, 200});
    tapKey(m_overlay, Qt::Key_Comma);
    releaseMouse(m_overlay);
    QCOMPARE(difference(exported(), blank), "");

    // 没有复制，以前的截图不变。
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    showEarlier();
    QVERIFY(m_overlay->hasSelection());
    QVERIFY(!canUndo());
}

// 复制、保存和固定才算截图成功。
void HistoryTest::onlyFinishedCapturesAreKept()
{
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    openWithSelection();
    saveWith([](QFileDialog *dialog) { dialog->reject(); });
    openWithSelection(textFrame({{{120, 120}, "OCR 提取文字"}}));
    QCOMPARE(recognizedText(), "OCR 提取文字");
    open({plainFrame()});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());

    openWithSelection(gradientFrame());
    const QImage image = exported();
    const QTemporaryDir directory;
    saveWith([&](QFileDialog *dialog) {
        dialog->selectFile(directory.filePath("截图.png"));
        QMetaObject::invokeMethod(dialog, "accept");
    });
    open({plainFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), image), "");
}

// 放弃以前的选区以后，可以在当时的画面上重新框选。
void HistoryTest::earlierCaptureCanBeReselected()
{
    open({plainFrame()}, kWindows);
    drag(m_overlay, {20, 20}, {60, 60});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({grayFrame()});
    hover(m_overlay, {400, 300});
    const QString gray = magnifierText("color");
    showEarlier();
    QVERIFY(!magnifier(m_overlay));
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {400, 300});
    QVERIFY(!m_overlay->hasSelection());
    // 放大镜和识别的窗口都是当时的。窗口现在可能已经移走，不再查找里面的元素。
    QCOMPARE(magnifierText("color"), "#ffffff");
    QCOMPARE(brightArea(), kFrontWindow);
    hover(m_overlay, kInPost);
    QCOMPARE(brightArea(), kVisibleBackWindow);
    QCOMPARE(FakeFinder::current->count, 0);

    showLater();
    QCOMPARE(magnifierText("color"), gray);
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(m_overlay->selection(), kFrontWindow);
    const QRect pixels(kFrontWindow.topLeft() * kScale, kFrontWindow.size() * kScale);
    QCOMPARE(difference(exported(), plainFrame().image.copy(pixels)), "");
}

void HistoryTest::earlierLongCaptureCanBeShown()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 900});
    stoppedLongCapture();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    closeTool();
    const QImage image = exported();
    const QImage view = shownBesidesLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection();
    showEarlier();
    QCOMPARE(difference(exported(), image), "");
    QCOMPARE(difference(shownBesidesLongCapture(), view), "");
    // 现在的页面和当时的长图接不上，不能接着滚动。
    QVERIFY(!isButtonEnabled("长截图"));
    QTest::keyClick(m_overlay, Qt::Key_L);
    QVERIFY(!scrollToolbar());
    showLater();
    QVERIFY(!m_overlay->findChild<QWidget *>("scrollPreview")->isVisible());
    QCOMPARE(exported().size(), kSelection.size() * kScale);
    QVERIFY(isButtonEnabled("长截图"));

    // 没有滚动过的长图可以放弃，露出当时整块屏幕的画面。
    page.scroll = {};
    startLongCapture(page);
    const QImage frozen = stoppedLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_Return);
    for (int i = 0; i < 2; ++i) {
        open({plainFrame()});
        showEarlier();
        QCOMPARE(difference(exported(), frozen), "");
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        variantButtons()[0]->click();
        QVERIFY(drawnOnce({200, 200, 100, 60}) != frozen);
        closeTool();
        QTest::mouseClick(m_overlay, Qt::RightButton, {}, kSelection.center());
        QVERIFY(!m_overlay->hasSelection());
        drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
        QCOMPARE(difference(exported(), frozen), "");
    }
}

// 长截图停下来以后去看以前的截图，回来还能接着滚动。
void HistoryTest::longCaptureContinuesAfterBrowsing()
{
    const QPoint origin(kScreenSize.width(), 0);
    open({plainFrame(), plainFrame(origin)});
    drag(secondOverlay(), {100, 80}, {400, 300});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    ScrollingPage page;
    open({{QRect({}, kScreenSize), page.screen()}, plainFrame(origin)});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    page.scrollTo({0, 450});
    const QImage image = stoppedLongCapture();
    // 长截图时收起了其他屏幕的窗口。
    QVERIFY(!secondOverlay()->isVisible());
    showEarlier();
    QVERIFY(secondOverlay()->isVisible());
    QVERIFY(secondOverlay()->hasSelection());
    // 放弃的是以前的选区，不是正在做的长截图。
    QTest::mouseClick(secondOverlay(), Qt::RightButton, {}, {200, 200});
    QVERIFY(!secondOverlay()->hasSelection());
    showLater();
    QCOMPARE(difference(exported(), image), "");

    clickButton(toolbar(), "长截图");
    QVERIFY(!secondOverlay()->isVisible());
    page.sendFrame();
    page.scrollTo({0, 900});
    const QImage continued = stoppedLongCapture();
    QCOMPARE(difference(continued, page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 900))), "");
}

void HistoryTest::earlierCapturesFollowScreens()
{
    const QPoint origin(kScreenSize.width(), 0);
    const auto grayScreen = makeFrame(origin, [](int, int) { return qRgb(128, 128, 128); });
    open({gradientFrame(), grayScreen});
    drag(secondOverlay(), {100, 80}, {400, 300});
    const QImage image = secondOverlay()->selectedImage();
    const QImage first = m_overlay->grab().toImage();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 两块屏幕都换成当时的画面，按键交给有选区的那块。
    open({plainFrame(), plainFrame(origin)});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(secondOverlay()->selection(), QRect(100, 80, 300, 220));
    QCOMPARE(difference(secondOverlay()->selectedImage(), image), "");
    QCOMPARE(difference(m_overlay->grab().toImage(), first), "");
    QTRY_VERIFY(secondOverlay()->isActiveWindow());

    // 那块屏幕断开以后不能回到这次截图，接回来又可以。
    open({plainFrame()});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, {100, 80}, {400, 300});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 后来才接上的屏幕一直显示现在的画面，上面没有选区。
    open({plainFrame(), grayScreen});
    const QImage second = secondOverlay()->grab().toImage();
    drag(secondOverlay(), {200, 200}, {300, 260});
    showEarlier();
    QVERIFY(m_overlay->hasSelection());
    QVERIFY(!secondOverlay()->hasSelection());
    QCOMPARE(difference(secondOverlay()->grab().toImage(), second), "");
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(difference(secondOverlay()->selectedImage(), image), "");
    showLater();
    showLater();
    QCOMPARE(secondOverlay()->selection(), QRect(200, 200, 100, 60));
}

void HistoryTest::numbersAndMaskFollowShownCapture()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({140, 200});
    clickView({220, 200});
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    dimmingSlider()->setValue(70);
    drag(m_overlay, {300, 150}, {400, 250});
    const QImage drawn = exported();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    dimmingSlider()->setValue(20);
    showEarlier();
    QCOMPARE(difference(exported(), drawn), "");
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    QCOMPARE(dimmingSlider()->value(), 70);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "3");
    showLater();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    QCOMPARE(dimmingSlider()->value(), 20);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");

    // 回到现在的画面以后才框选，也从头开始。
    open({plainFrame()});
    showEarlier();
    showLater();
    drag(m_overlay, {100, 80}, {400, 300});
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");
}

// 识别时换了截图，识别出的位置不能用在另一张上。
void HistoryTest::browsingDiscardsSmartMosaic()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection(textFrame({{{150, 150}, "13812345678"}}));
    const QImage current = exported();
    startSmartMosaic();
    const auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    showEarlier();
    const QImage earlier = exported();
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QCOMPARE(difference(exported(), earlier), "");
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(smartMosaicStatus(), "");
    showLater();
    QCOMPARE(difference(exported(), current), "");
}

// 占用的内存有上限，放不下时先忘掉最早的。
void HistoryTest::takeCaptures(int first, int last)
{
    for (int width = first; width <= last; ++width) {
        open({plainFrame()});
        drag(m_overlay, {100, 100}, {100 + width, 140});
        QTest::keyClick(m_overlay, Qt::Key_Return);
    }
}

QList<int> HistoryTest::rememberedCaptures()
{
    open({plainFrame()});
    QList<int> widths;
    for (showEarlier(); m_overlay->hasSelection() && !widths.endsWith(m_overlay->selection().width()); showEarlier())
        widths.append(m_overlay->selection().width());
    return widths;
}

void HistoryTest::oldestCapturesAreForgotten()
{
    takeCaptures(21, 26);
    QCOMPARE(rememberedCaptures(), (QList{26, 25, 24}));
}

void HistoryTest::historyLimitCanBeChanged()
{
    const auto openPage = [this] {
        openSettingsPage("截图");
        return m_settings->findChild<QSpinBox *>();
    };
    const auto type = [](QSpinBox *field, const QString &text) {
        QTest::mouseClick(field, Qt::LeftButton, {}, QPoint(10, field->height() / 2));
        QTest::keySequence(field, QKeySequence::SelectAll);
        QTest::keyClick(field, Qt::Key_Backspace);
        QTest::keyClicks(field, text);
    };
    const auto enter = [&](QSpinBox *field, const QString &text) {
        type(field, text);
        QTest::keyClick(field, Qt::Key_Return);
        return field->text();
    };

    takeCaptures(21, 25);
    QSpinBox *field = openPage();
    QCOMPARE(field->text(), "3 张");
    // 说明再长也不会把它挤出窗口。
    QCOMPARE(field->visibleRegion(), QRegion(field->rect()));
    // 输入 15 时，不会因为先输入的 1 丢掉以前的。
    QCOMPARE(enter(field, "15"), "15 张");
    QCOMPARE(rememberedCaptures(), (QList{25, 24, 23}));
    // 改小后马上丢掉早的，再改大也回不来。
    field = openPage();
    QCOMPARE(enter(field, "2"), "2 张");
    QCOMPARE(enter(field, "20"), "20 张");
    QCOMPARE(rememberedCaptures(), (QList{25, 24}));
    takeCaptures(31, 51);
    QList<int> recent(20);
    std::iota(recent.rbegin(), recent.rend(), 32);
    QCOMPARE(rememberedCaptures(), recent);

    // 只能是 1 到 20。
    field = openPage();
    QCOMPARE(field->text(), "20 张");
    QTest::keyClick(field, Qt::Key_Up);
    QCOMPARE(field->text(), "20 张");
    QCOMPARE(enter(field, "9999999"), "9 张");
    QCOMPARE(enter(field, "0"), "9 张");
    QCOMPARE(enter(field, {}), "9 张");
    // 没有按回车，直接关掉窗口也算。
    type(field, "3");
    m_settings->close();
    QCOMPARE(rememberedCaptures(), (QList{51, 50, 49}));
    QCOMPARE(openPage()->text(), "3 张");
}

// 恢复以后和重新框选同一个地方完全一样，画面是现在的，没有上次的标注。
void HistoryTest::lastSelectionCanBeRestored()
{
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    openWithSelection(gradientFrame());
    const QImage selected = shown();
    const QImage image = exported();
    QTest::keyClick(m_overlay, Qt::Key_Escape);

    QCursor::setPos(kSelection.center());
    open({gradientFrame()}, kWindows);
    QVERIFY(magnifier(m_overlay));
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    QVERIFY(repaintsEverythingChangedBy([this] { restoreSelection(); }));
    QCOMPARE(m_overlay->selection(), kSelection);
    QCOMPARE(difference(shown(), selected), "");
    QCOMPARE(difference(exported(), image), "");
    QVERIFY(!magnifier(m_overlay));
    QVERIFY(!canUndo());
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);

    // 可以接着调整，下次恢复的是调整以后的。
    drag(m_overlay, kSelection.center(), kSelection.center() + QPoint(30, 20));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    for (int i = 0; i < 2; ++i) {
        open({plainFrame()});
        restoreSelection();
        QCOMPARE(m_overlay->selection(), kSelection.translated(30, 20));
        QTest::keyClick(m_overlay, Qt::Key_Return);
    }
}

void HistoryTest::canceledSelectionIsNotRestored()
{
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    restoreSelection();
    QVERIFY(!m_overlay->hasSelection());

    drag(m_overlay, {200, 200}, {300, 260});
    QTest::keyClick(m_overlay, Qt::Key_Return);
    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    open({plainFrame()});
    restoreSelection();
    QCOMPARE(m_overlay->selection(), QRect(200, 200, 100, 60));
}

// 手快连按几下，或者一直按着，都不会接着触发别的功能。
void HistoryTest::restoreKeyHasNoOtherUse()
{
    const QPoint origin(kScreenSize.width(), 0);
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 正在框选时不恢复。
    open({plainFrame()});
    pressMouse(m_overlay, {20, 20});
    tapKey(m_overlay, Qt::Key_Space);
    QVERIFY(!m_overlay->hasSelection());
    tapKey(m_overlay, Qt::Key_D, 40);
    tapKey(m_overlay, Qt::Key_S, 30);
    tapKey(m_overlay, Qt::Key_Space);
    releaseMouse(m_overlay);
    QCOMPARE(m_overlay->selection(), QRect(20, 20, 40, 30));
    QTest::keyClick(m_overlay, Qt::Key_Escape);

    // 选区在鼠标所在的屏幕上，或者在另一块屏幕上。
    QCursor::setPos(400, 300);
    for (const bool onOther : {false, true}) {
        open({plainFrame(), plainFrame(origin)});
        CaptureOverlay *overlay = onOther ? secondOverlay() : m_overlay;
        drag(overlay, {100, 80}, {400, 300});
        QTest::keyClick(m_overlay, Qt::Key_Return);

        open({plainFrame(), plainFrame(origin)});
        m_view = overlay = onOther ? secondOverlay() : m_overlay;
        QTRY_VERIFY(m_overlay->isActiveWindow());
        tapKey(m_overlay, Qt::Key_Space);
        QTRY_VERIFY(overlay->isActiveWindow());
        const QImage restored = overlay->grab().toImage();
        tapKey(overlay, Qt::Key_Space, 3);
        for (int i = 0; i < 3; ++i)
            QTest::simulateEvent(overlay, true, Qt::Key_Space, Qt::NoModifier, " ", true);
        QCOMPARE(overlay->selection(), QRect(100, 80, 300, 220));
        QCOMPARE(openedTool(), "");
        QCOMPARE(difference(overlay->grab().toImage(), restored), "");
        QTest::keyClick(overlay, Qt::Key_Escape);
    }
}

void HistoryTest::restoredSelectionFollowsScreens()
{
    const QPoint origin(kScreenSize.width(), 0);
    QTest::keyClick(m_overlay, Qt::Key_Return);
    open({plainFrame(), plainFrame(origin)});
    const QRect selection(100, 80, 300, 220);
    drag(secondOverlay(), {100, 80}, {400, 300});
    QTest::keyClick(m_overlay, Qt::Key_Return);

    // 鼠标在另一块屏幕上也可以，之后的按键交给有选区的那块。
    QCursor::setPos(400, 300);
    open({plainFrame(), plainFrame(origin)});
    QTRY_VERIFY(m_overlay->isActiveWindow());
    restoreSelection();
    QVERIFY(!m_overlay->hasSelection());
    QCOMPARE(secondOverlay()->selection(), selection);
    QTRY_VERIFY(secondOverlay()->isActiveWindow());
    QTest::keyClick(m_overlay, Qt::Key_Escape);

    // 那块屏幕断开或者换了位置，改用更早的一次。
    for (const QList<platform::ScreenFrame> &frames :
         {QList{plainFrame()}, QList{plainFrame(), plainFrame({0, kScreenSize.height()})}}) {
        open(frames);
        restoreSelection();
        QCOMPARE(m_overlay->selection(), kSelection);
        QTest::keyClick(m_overlay, Qt::Key_Escape);
    }

    // 接回来又可以用。
    open({plainFrame(), plainFrame(origin)});
    restoreSelection();
    QCOMPARE(secondOverlay()->selection(), selection);
}

// 翻看以前的截图时改了选区，没有复制，恢复的仍然是上次截的。
void HistoryTest::browsingKeepsLastSelection()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame()});
    showEarlier();
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {300, 200});
    drag(m_overlay, {20, 20}, {60, 50});
    showLater();
    restoreSelection();
    QCOMPARE(m_overlay->selection(), kSelection);
}

// 选区在另一块屏幕上时画出的标注看不见，不能带进恢复的选区。
void HistoryTest::restoredSelectionStartsBlank()
{
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(secondOverlay(), {100, 80}, {400, 300});
    QTest::keyClick(secondOverlay(), Qt::Key_3);
    drag(m_overlay, {200, 150}, {300, 250});
    QTest::mouseClick(secondOverlay(), Qt::RightButton, {}, {200, 200});
    QVERIFY(!secondOverlay()->hasSelection());
    restoreSelection();
    QCOMPARE(m_overlay->selection(), kSelection);
    const QRect pixels(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    QCOMPARE(difference(exported(), plainFrame().image.copy(pixels)), "");
    QVERIFY(!canUndo());
}

// 恢复的是屏幕上的范围，不是整张长图。
void HistoryTest::longCaptureSelectionCanBeRestored()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 900});
    stoppedLongCapture();
    QTest::keyClick(m_overlay, Qt::Key_Return);

    open({plainFrame()});
    restoreSelection();
    QCOMPARE(m_overlay->selection(), kSelection);
    QCOMPARE(exported().size(), kSelection.size() * kScale);
}

static const bool registered = registerTest<HistoryTest>();

#include "HistoryTest.moc"
