#include "support/Fixture.h"

#include "annotation/Style.h"
#include "ui/Colors.h"

#include <QColorTransform>
#include <QWheelEvent>

#include <array>

// 所有标注工具共同的行为：画、选中、移动、删除、撤销和锁定方向。
class AnnotationTest : public Fixture {
    Q_OBJECT

private slots:
    void everyVariantCanBeDrawnAndEdited_data() { everyVariant_data(); }
    void everyVariantCanBeDrawnAndEdited();
    void everyVariantCanBeUndone_data() { everyVariant_data(); }
    void everyVariantCanBeUndone();
    void draggingKeepsOthersIntact_data() { everyVariant_data(); }
    void draggingKeepsOthersIntact();
    void undoFollowsUserSteps();
    void newStepDiscardsRedo();
    void brushStrokesAreUndoneOneByOne();
    void maskDepthCanBeUndone();
    void typingCanBeUndone();
    void editedTextCanBeUndone();
    void undoIsClearedWithSelection();
    void longCaptureCanBeUndone();
    void pinAnnotationsCanBeUndone();
    void selectedAnnotationCanBeChanged_data() { draggedVariants_data(); }
    void selectedAnnotationCanBeChanged();
    void annotationOutsideSelectionCanBeMoved();
    void endpointsCanMeet();
    void highlighterKeepsTextReadable();
    void shiftLocksDirection_data();
    void shiftLocksDirection();
    void shiftCanChangeWhileDragging_data() { draggedVariants_data(); }
    void shiftCanChangeWhileDragging();
    void clickDrawsNothing();

private:
    // 拖动画出来、之后可以拖端点或对角的工具的每种样式。
    void draggedVariants_data();
    // 两张图片画的标注一样。条形码每次画的条纹都不同，只比较画出来的范围。
    static bool isSameDrawing(const ToolSpec &spec, int variant, const QImage &blank, const QImage &a, const QImage &b)
    {
        if (spec.tool == Tool::Mosaic && variant == kBarcode)
            return changedArea(blank, a) == changedArea(blank, b);
        return a == b;
    }
    // 停一会儿，之后再调样式算新的一步。
    void pauseAdjusting() const { QTest::qWait(600); }
};

void AnnotationTest::draggedVariants_data()
{
    QTest::addColumn<int>("tool");
    QTest::addColumn<int>("variant");
    for (int tool = 0; tool < toolSpecs().size(); ++tool) {
        if (isPlacedByClick(toolSpecs()[tool].tool) || toolSpecs()[tool].tool == Tool::Pen)
            continue;
        for (int variant = 0; variant < toolSpecs()[tool].variants.size(); ++variant)
            QTest::addRow("%s-%d", qPrintable(toolSpecs()[tool].settingsKey), variant) << tool << variant;
    }
}

// 每种工具的每种样式都要满足的要求。新工具加进 toolSpecs() 后自动检查。
void AnnotationTest::everyVariantCanBeDrawnAndEdited()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    // 条形码的条纹跟着矩形移动，和别的工具一样检查。
    const bool hasFixedTexture = spec.tool == Tool::Mosaic && variant != kBarcode;
    if (hasFixedTexture)
        openWithSelection(gradientFrame());
    const QImage blank = exported();
    QVERIFY2(openTool(spec), "工具栏里打不开这个工具");
    QCOMPARE(variantButtons().size(), spec.variants.size());
    // 只有一种样式时没有可选的，不显示按钮。
    QCOMPARE(variantButtons()[variant]->isVisible(), spec.variants.size() > 1);
    variantButtons()[variant]->click();
    propertyBar()->findChild<QSlider *>()->setValue(annotation::kMaxWidth);

    // 用最粗的线条，接近水平，漏算粗细或起伏时超出得最明显。
    QVERIFY2(repaintsEverythingChangedBy([&] { draw(spec, {200, 200}, {420, 210}); }),
             "bounds() 没有包住画出来的全部内容");

    // 颜色换算到显示器的色彩空间后，看起来和设定值一样。
    const QImage drawn = exported();
    const QList<QPoint> pixels = changedPixels(blank, drawn);
    QVERIFY(!pixels.isEmpty());
    if (spec.hasColor || (spec.tool == Tool::Mosaic && variant == 1)) {
        QColor color = mainColor(drawn, pixels);
        // 噪点每一格的明暗不同，合起来才是设定的颜色。
        if (spec.tool == Tool::Mosaic) {
            qint64 red = 0;
            qint64 green = 0;
            qint64 blue = 0;
            for (const QPoint &pixel : pixels) {
                const QColor shade = drawn.pixelColor(pixel);
                red += shade.red();
                green += shade.green();
                blue += shade.blue();
            }
            const qint64 count = pixels.size();
            const QColor average(int(red / count), int(green / count), int(blue / count));
            color = drawn.colorSpace().transformationToColorSpace(QColorSpace::SRgb).map(average);
        }
        QVERIFY2(sameColor(color, spec.defaultStyle.color), qPrintable("导出的颜色是 " + color.name()));
    }

    // 换成别的工具会取消选中，导出的图片不变：选中时显示的骨架不会被导出。
    const ToolSpec &other = toolSpecs()[tool == 0 ? 1 : 0];
    QVERIFY(openTool(other));
    QCOMPARE(exported(), drawn);

    // 点画出来的地方能选中，工具和样式换成它的。
    const QPoint middle = QPoint(310, 205);
    const auto toMiddle = [&](const QPoint &pixel) {
        return (kSelection.topLeft() + pixel / kScale - middle).manhattanLength();
    };
    const QPoint grab = kSelection.topLeft() + *std::ranges::min_element(pixels, {}, toMiddle) / kScale;
    const QPoint offset(24, 16);
    drag(m_overlay, grab, grab + offset);
    QVERIFY(openTool(spec));
    QVERIFY(variantButtons()[variant]->isChecked());
    if (spec.variants[variant].hasWidth)
        QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), annotation::kMaxWidth);

    // 马赛克的纹理固定在画布上，平移区域后应该和直接在新位置绘制一样。
    if (hasFixedTexture) {
        const QImage moved = exported();
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
        QCOMPARE(exported(), blank);
        QCOMPARE(moved, drawnOnce(QRect(200, 200, 220, 10).translated(offset)));
        return;
    }
    // 拖动后整体平移，形状不变。
    const QRect visible(QPoint(), drawn.size() - QSize(offset.x(), offset.y()) * kScale);
    QCOMPARE(exported().copy(visible.translated(offset * kScale)), drawn.copy(visible));

    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
}

// 每种工具的画、移动、改样式和删除都能逐步撤销，再逐步重做。新工具加进 toolSpecs() 后自动检查。
void AnnotationTest::everyVariantCanBeUndone()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    if (spec.tool == Tool::Mosaic)
        openWithSelection(gradientFrame());
    // 默认的描边是白色，在白色画面上看不出来。
    if (spec.tool == Tool::Text)
        openWithSelection(grayFrame());
    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    QVERIFY(!canUndo());
    QVERIFY(!canRedo());

    QList<QImage> steps{exported()};
    const auto finishStep = [&] {
        steps.append(exported());
        QVERIFY(steps.last() != steps[steps.size() - 2]);
    };
    draw(spec, {200, 200}, {420, 260});
    finishStep();
    // 图形拖右下角的手柄，线条拖终点。文字的框会随内容变高，拖右上角。画笔没有手柄，收起工具后拖动整笔。
    if (spec.tool == Tool::Pen)
        closeTool();
    const QPoint corner(420, spec.tool == Tool::Text ? 200 : 260);
    drag(m_overlay, corner, corner - QPoint(120, 0));
    finishStep();
    if (spec.variants.size() > 1) {
        variantButtons()[(variant + 1) % spec.variants.size()]->click();
        finishStep();
    }
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    finishStep();
    QCOMPARE(difference(steps.last(), steps.first()), "");

    // 一半用按钮，一半用快捷键。
    for (qsizetype i = steps.size() - 2; i >= 0; --i) {
        QVERIFY(canUndo());
        QVERIFY(repaintsEverythingChangedBy([&] {
            if (i % 2)
                clickButton(toolbar(), "撤销");
            else
                QTest::keySequence(m_overlay, QKeySequence::Undo);
        }));
        QCOMPARE(difference(exported(), steps[i]), "");
    }
    QVERIFY(!canUndo());
    for (qsizetype i = 1; i < steps.size(); ++i) {
        QVERIFY(canRedo());
        QVERIFY(repaintsEverythingChangedBy([&] {
            if (i % 2)
                clickButton(toolbar(), "重做");
            else
                QTest::keySequence(m_overlay, QKeySequence::Redo);
        }));
        QCOMPARE(difference(exported(), steps[i]), "");
    }
    QVERIFY(!canRedo());

    // 撤销回来的标注仍然可以选中和修改，不影响更早的步骤。
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QVERIFY(m_overlay->hasWork());
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    const QImage restored = exported();
    const QPoint middle(300, 230);
    const QList<QPoint> pixels = changedPixels(steps.first(), restored);
    const auto toMiddle = [&](const QPoint &pixel) {
        return (kSelection.topLeft() + pixel / kScale - middle).manhattanLength();
    };
    // 聚光灯四周都变暗了，它的上边在 y = 200。
    const QPoint grab = spec.tool == Tool::Spotlight
        ? QPoint(250, 200)
        : kSelection.topLeft() + *std::ranges::min_element(pixels, {}, toMiddle) / kScale;
    drag(m_overlay, grab, grab + QPoint(20, 30));
    QVERIFY(exported() != restored);
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), restored), "");
}

// 拖着一个标注经过另一个时，每次只重绘一小块，屏幕上看到的要和整个窗口重新画一遍一样。
void AnnotationTest::draggingKeepsOthersIntact()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    const auto drawVariant = [&] {
        QVERIFY(openTool(spec));
        variantButtons()[variant]->click();
        draw(spec, {200, 180}, {420, 260});
    };
    // 在 from 新画一个小矩形，按住它的左边拖到 to，避开边上的手柄。
    const auto dragAcross = [&](const QPoint &from, const QPoint &to) {
        openShape(Tool::Rectangle, kOutlined);
        draw(toolSpec(Tool::Rectangle), from, from + QPoint(60, 60));
        finishFades();
        const QPoint start = m_view->mapFromGlobal(from + QPoint(0, 18));
        QTest::mousePress(m_view, Qt::LeftButton, {}, start);
        constexpr int kSteps = 12;
        for (int i = 1; i <= kSteps; ++i) {
            QTest::mouseMove(m_view, start + (to - from) * i / kSteps);
            QCoreApplication::processEvents();
            const QImage partly = onDisplay(m_view);
            m_view->repaint();
            QCOMPARE(difference(partly, onDisplay(m_view)), "");
        }
        QTest::mouseRelease(m_view, Qt::LeftButton, {}, start + to - from);
    };

    openWithSelection(gradientFrame());
    drawVariant();
    dragAcross({130, 130}, {450, 290});

    // 贴图转过以后，标注保存的坐标和屏幕上的位置不同。
    PinnedImage *pin = pinSelection(gradientFrame());
    annotatePin(pin);
    drawVariant();
    closeTool();
    clickButton(toolbar(), "完成标注");
    choosePinMenu(pin, "向右旋转 90°");
    const QPoint corner = pin->pos();
    annotatePin(pin);
    dragAcross(corner + QPoint(80, 50), corner + QPoint(190, 340));
}

// 一次拖动、一次连续的调整算一步，没有改变标注的操作不算。
void AnnotationTest::undoFollowsUserSteps()
{
    const auto undo = [this] { QTest::keySequence(m_overlay, QKeySequence::Undo); };
    const QImage blank = exported();
    openShape(Tool::Rectangle, kOutlined);
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage drawn = exported();
    auto *slider = propertyBar()->findChild<QSlider *>();
    const int y = slider->height() / 2;

    // 拖滑杆时中途停下来想一想，松开之前都是一步。
    QTest::mousePress(slider, Qt::LeftButton, {}, {slider->width() / 4, y});
    for (const int x : {slider->width() / 3, slider->width() / 2, slider->width() * 3 / 4}) {
        QTest::mouseMove(slider, {x, y});
        pauseAdjusting();
    }
    QTest::mouseRelease(slider, Qt::LeftButton, {}, {slider->width() * 3 / 4, y});
    const QImage thick = exported();
    QVERIFY(thick != drawn);
    pauseAdjusting();
    // 连续滚动滚轮也是一步。
    for (int i = 0; i < 5; ++i)
        QTest::wheelEvent(m_overlay->windowHandle(), {150, 100}, {0, -QWheelEvent::DefaultDeltasPerStep});
    QVERIFY(exported() != thick);
    undo();
    QCOMPARE(difference(exported(), thick), "");
    undo();
    QCOMPARE(difference(exported(), drawn), "");
    undo();
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());

    // 点一下选中、点空白处取消选中、没有画出内容的点击，以及调了又调回去，都不算一步。
    drag(m_overlay, {200, 150}, {400, 250});
    const int width = slider->value();
    slider->setValue(width + 3);
    slider->setValue(width);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {450, 300});
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {450, 300});
    // 没有选中的标注时，改的只是之后画的样式。
    slider->setValue(width + 5);
    undo();
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());

    // 正在拖动时不撤销，松开以后才可以。
    slider->setValue(width);
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage before = exported();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::mouseMove(m_overlay, {320, 170});
    const QImage moving = exported();
    undo();
    QCOMPARE(difference(exported(), moving), "");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {320, 170});
    undo();
    QCOMPARE(difference(exported(), before), "");
    // 重做也一样。只是按住、没有拖动，不影响之后重做。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), before), "");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 150});
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), moving), "");
}

// 撤销以后又画了新的，撤销掉的就不能再重做。
void AnnotationTest::newStepDiscardsRedo()
{
    openShape(Tool::Rectangle, kFilled);
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {260, 200});
    const QImage first = exported();
    drag(m_overlay, {300, 150}, {360, 200});
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    // 撤销以后没有选中的标注，按 delete 不会误删。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(difference(exported(), first), "");
    QVERIFY(canRedo());
    drag(m_overlay, {400, 150}, {460, 200});
    const QImage other = exported();
    QVERIFY(!canRedo());
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), other), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
}

// 画笔从按下到松开是一步，撤销只去掉这一笔。
void AnnotationTest::brushStrokesAreUndoneOneByOne()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    const QImage blank = exported();
    drag(m_overlay, {180, 130}, {300, 260});
    const QImage rectangle = exported();
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    QCOMPARE(difference(exported(), rectangle), "");
    drag(m_overlay, {200, 200}, {440, 200});
    const QImage first = exported();
    variantButtons()[0]->click();
    drag(m_overlay, {350, 120}, {350, 300});
    const QImage both = exported();
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), rectangle), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    for (int i = 0; i < 3; ++i)
        clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), both), "");
}

void AnnotationTest::maskDepthCanBeUndone()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    drag(m_overlay, {200, 150}, {400, 250});
    const int depth = dimmingSlider()->value();
    const QImage lit = exported();
    for (const int value : {60, 70, 80})
        dimmingSlider()->setValue(value);
    const QImage dark = exported();
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), lit), "");
    QCOMPARE(dimmingSlider()->value(), depth);
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), dark), "");
    QCOMPARE(dimmingSlider()->value(), 80);
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    // 没有聚光灯时，深浅只是之后画的设置，调它不算一步。
    dimmingSlider()->setValue(50);
    QVERIFY(!canUndo());
    QVERIFY(canRedo());
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), lit), "");
}

// 正在输入时先撤销输入的内容，都撤销完了再撤销更早的步骤。
void AnnotationTest::typingCanBeUndone()
{
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {400, 150}, {460, 200});
    const QImage rectangle = exported();

    clickAndType({200, 200}, "文字");
    const QImage typed = exported();
    clickButton(toolbar(), "撤销");
    QVERIFY(textEditor());
    QCOMPARE(textEditor()->toPlainText(), "");
    clickButton(toolbar(), "重做");
    QCOMPARE(textEditor()->toPlainText(), "文字");
    QCOMPARE(difference(exported(), typed), "");
    // 按键和按钮一样。空的框撤销后只是收起来，之前画的还在。
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QCOMPARE(textEditor()->toPlainText(), "");
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QVERIFY(!textEditor());
    QCOMPARE(difference(exported(), rectangle), "");
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(changedPixels(exported(), rectangle).size(), 60 * 50 * kScale * kScale);
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), rectangle), "");

    // 输入到一半改了颜色，按做的先后撤销：先是颜色，再是文字。
    clickAndType({200, 200}, "文字");
    QTest::mouseClick(colorButtons()[3], Qt::LeftButton);
    const QImage blue = exported();
    QVERIFY(blue != typed);
    typeText("更多");
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QCOMPARE(textEditor()->toPlainText(), "文字");
    QCOMPARE(difference(exported(), blue), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), typed), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), rectangle), "");
    clickButton(toolbar(), "重做");
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), blue), "");
}

// 重新编辑一段文字，从进入编辑到结束是一步。编辑时拖动框单独算一步。
void AnnotationTest::editedTextCanBeUndone()
{
    const QImage blank = exported();
    clickAndType({200, 200}, "第一次");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage first = exported();
    const auto edit = [this] {
        clickView({215, 200});
        if (!textEditor())
            clickView({215, 200});
        QVERIFY(textEditor());
    };
    edit();
    QCOMPARE(textEditor()->toPlainText(), "第一次");
    typeText("第二次");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage second = exported();
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported(), second), "");

    // 再次进入编辑，还没有输入时撤销的是上一步。上次输入的内容不会一个个退回来。
    edit();
    QTest::keySequence(textEditor(), QKeySequence::Undo);
    QVERIFY(!textEditor());
    QCOMPARE(difference(exported(), first), "");
    edit();
    QTest::keySequence(textEditor(), QKeySequence::Redo);
    QVERIFY(!textEditor());
    QCOMPARE(difference(exported(), second), "");
    clickButton(toolbar(), "撤销");

    // 输入以后按住框的边拖动，先撤销移动，再撤销输入。
    edit();
    typeText("移动");
    const QImage typed = exported();
    const QPoint edge = textEditor()->geometry().topLeft() + QPoint(20, -6);
    drag(m_overlay, edge, edge + QPoint(60, 50));
    QVERIFY(textEditor());
    QVERIFY(exported() != typed);
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), typed), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");

    // 删光内容就是删掉这段文字，也能撤销。
    edit();
    QTest::keySequence(textEditor(), QKeySequence::SelectAll);
    QTest::keyClick(textEditor(), Qt::Key_Backspace);
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QCOMPARE(difference(exported(), blank), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), first), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), blank), "");
    QVERIFY(!canUndo());
}

// 放弃选区以后重新框选，之前的步骤不会带过来。
void AnnotationTest::undoIsClearedWithSelection()
{
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {200, 150}, {300, 250});
    clickButton(toolbar(), "撤销");
    QVERIFY(canRedo());
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {250, 200});
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, kSelection.topLeft(), kSelection.bottomRight());
    QVERIFY(toolbar()->isVisible());
    QVERIFY(!canUndo());
    QVERIFY(!canRedo());
    const QImage blank = exported();
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QCOMPARE(difference(exported(), blank), "");
}

// 长截图换了画面的起点，之前每一步的标注都留在原来的内容上。
void AnnotationTest::longCaptureCanBeUndone()
{
    ScrollingPage page({1360, 5000});
    page.scroll = {0, 400};
    open({{QRect({}, kScreenSize), page.screen()}});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    drag(m_overlay, {250, 150}, {290, 170});
    const QImage moved = exported();
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    // 向上滚动，长图的起点跟着变。
    page.scrollTo({0, 100});
    const QRect original(0, 300, 1000, 600);
    QCOMPARE(difference(stoppedLongCapture().copy(original), moved), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported().copy(original), drawn), "");
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported().copy(original), blank), "");
    clickButton(toolbar(), "重做");
    clickButton(toolbar(), "重做");
    QCOMPARE(difference(exported().copy(original), moved), "");
}

// 翻转、旋转整张贴图不算标注的步骤，之前每一步的标注都跟着变。
void AnnotationTest::pinAnnotationsCanBeUndone()
{
    PinnedImage *pin = pinSelection(plainFrame());
    annotatePin(pin);
    QVERIFY(!canUndo());
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), {200, 150}, {300, 250});
    const QImage drawn = copiedPin(pin);
    drag(m_view, m_view->mapFromGlobal(QPoint(250, 200)), m_view->mapFromGlobal(QPoint(350, 220)));
    const QImage moved = copiedPin(pin);
    clickButton(toolbar(), "完成标注");
    choosePinMenu(pin, "水平翻转");
    choosePinMenu(pin, "向右旋转 90°");
    const auto turned = [](const QImage &image) {
        return image.flipped(Qt::Horizontal).transformed(QTransform().rotate(90));
    };
    annotatePin(pin);
    QVERIFY(looksSame(copiedPin(pin), turned(moved)));
    QTest::keySequence(m_view, QKeySequence::Undo);
    QVERIFY(looksSame(copiedPin(pin), turned(drawn)));
    QTest::keySequence(m_view, QKeySequence::Redo);
    QVERIFY(looksSame(copiedPin(pin), turned(moved)));
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(mainColor(copiedPin(pin), {QPoint(300, 300)}), QColor(Qt::white));
    QVERIFY(!canUndo());
}

void AnnotationTest::selectedAnnotationCanBeChanged()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    if (toolSpecs()[tool].tool == Tool::Mosaic)
        openWithSelection(gradientFrame());
    const ToolSpec &spec = toolSpecs()[tool];
    const QImage blank = exported();
    QVERIFY(openTool(spec));
    auto *slider = propertyBar()->findChild<QSlider *>();
    variantButtons()[variant]->click();
    slider->setValue(9);
    drag(m_overlay, {200, 150}, {420, 260});
    const QImage expected = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 先画成别的样子，再改成 expected：拖两个端点或对角，改粗细和样式。
    variantButtons()[(variant + 1) % spec.variants.size()]->click();
    slider->setValue(3);
    drag(m_overlay, {150, 180}, {300, 200});
    QVERIFY(exported() != expected);
    QTest::mouseMove(m_overlay, {300, 200});
    QCOMPARE(m_overlay->cursor().shape(), isShape(spec.tool) ? Qt::SizeFDiagCursor : Qt::PointingHandCursor);
    drag(m_overlay, {300, 200}, {420, 260});
    drag(m_overlay, {150, 180}, {200, 150});
    variantButtons()[variant]->click();
    slider->setValue(9);
    QVERIFY(isSameDrawing(spec, variant, blank, exported(), expected));
}

void AnnotationTest::annotationOutsideSelectionCanBeMoved()
{
    QVERIFY(openTool(toolSpecs().first()));
    const QImage blank = exported();
    // 从选区里画到选区外。选区外只显示骨架，拖骨架也能移动整个标注。
    const QPoint outside(kSelection.x() + kSelection.width() + 60, 200);
    drag(m_overlay, {300, 200}, outside + QPoint(60, 0));
    QVERIFY(exported() != blank);
    drag(m_overlay, outside, outside + QPoint(0, 300));
    QCOMPARE(exported(), blank);
}

void AnnotationTest::endpointsCanMeet()
{
    QVERIFY(openTool(toolSpecs().first()));
    const QImage blank = exported();
    drag(m_overlay, {200, 200}, {400, 200});
    drag(m_overlay, {400, 200}, {200, 200});
    // 两个端点重合后仍然是选中的标注，可以再拉开。
    drag(m_overlay, {200, 200}, {300, 250});
    QVERIFY(exported() != blank);
}

void AnnotationTest::highlighterKeepsTextReadable()
{
    // 黑、灰、白三种竖条轮流出现，黑色和灰色相当于文字。
    const auto frame = makeFrame({}, [](int x, int) {
        const int gray = std::array{0, 128, 255}[x / 20 % 3];
        return qRgb(gray, gray, gray);
    });
    open({frame});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage blank = exported();
    const ToolSpec &spec = toolSpec(Tool::Highlighter);
    QVERIFY(openTool(spec));
    // 浏览器页内搜索标出结果用的黄色。
    QCOMPARE(spec.defaultStyle.color, QColor(255, 255, 0));
    const int width = propertyBar()->findChild<QSlider *>()->value();

    // 截图里每个像素的颜色和荧光笔的颜色相乘：黑色不变，白色变成荧光笔的颜色。
    const QColor color = ui::fromSRgb(QColorSpace::DisplayP3).map(spec.defaultStyle.color);
    const auto wrongPixel = [&](const QImage &before, const QImage &after, const QRect &area) -> QString {
        for (int y = area.top() * kScale; y < (area.bottom() + 1) * kScale; ++y) {
            for (int x = area.left() * kScale; x < (area.right() + 1) * kScale; ++x) {
                const int gray = before.pixelColor(x, y).red();
                const QColor expected(color.red() * gray / 255, color.green() * gray / 255, color.blue() * gray / 255);
                const QColor actual = after.pixelColor(x, y);
                if (!sameColor(actual, expected))
                    return expected.name() + " 画成了 " + actual.name();
            }
        }
        return {};
    };

    // 还没画的时候，鼠标指针中间的圆点也透出下面的文字。系统移动指针比程序更新图片快，
    // 所以图片里不能有画面的内容，否则移动时圆点里显示的是旧位置的画面。
    QTest::mouseMove(m_overlay, {305, 150});
    const QImage cursorImage = m_overlay->cursor().pixmap().toImage();
    QTest::mouseMove(m_overlay, {310, 150});
    QCOMPARE(m_overlay->cursor().pixmap().toImage(), cursorImage);
    // 圆点的左半边盖在黑色竖条上，右半边盖在灰色竖条上。
    const QImage screen = shownWithCursor({310, 150});
    const QColor onBlack = screen.pixelColor(QPoint(306, 150) * kScale);
    const QColor onGray = screen.pixelColor(QPoint(314, 150) * kScale);
    QVERIFY2(onGray.red() - onBlack.red() > 40, qPrintable(onBlack.name() + onGray.name()));
    QVERIFY2(onGray.red() - onGray.blue() > 40, qPrintable(onGray.name()));

    drag(m_overlay, {200, 200}, {500, 200});
    const QImage drawn = exported();
    const QRect stroke(QPoint(200, 200 - width / 2) - kSelection.topLeft(), QSize(300, width));
    const QString wrongStroke = wrongPixel(blank, drawn, stroke);
    QVERIFY2(wrongStroke.isEmpty(), qPrintable(wrongStroke));

    // 在荧光笔上再画直线，直线仍然用设定的颜色盖住下面的内容。
    const ToolSpec &line = toolSpec(Tool::Line);
    QVERIFY(openTool(line));
    drag(m_overlay, {350, 120}, {350, 280});
    QVERIFY(sameColor(mainColor(exported(), changedPixels(drawn, exported())), line.defaultStyle.color));
}

void AnnotationTest::shiftLocksDirection_data()
{
    QTest::addColumn<int>("tool");
    QTest::addColumn<int>("variant");
    for (int tool = 0; tool < toolSpecs().size(); ++tool) {
        const Tool kind = toolSpecs()[tool].tool;
        // 画笔按住 Shift 画的直线没有方向限制。
        if (isShape(kind) || isPlacedByClick(kind) || kind == Tool::Pen)
            continue;
        for (int variant = 0; variant < toolSpecs()[tool].variants.size(); ++variant)
            QTest::addRow("%s-%d", qPrintable(toolSpecs()[tool].settingsKey), variant) << tool << variant;
    }
}

void AnnotationTest::shiftLocksDirection()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    QVERIFY(openTool(toolSpecs()[tool]));
    variantButtons()[variant]->click();

    struct Direction {
        const char *name;
        QPoint pos;
        QPoint expected;
    };
    // 都从 start 开始拖到 pos，终点是 pos 在最近的方向上的垂足。
    const QPoint start(350, 230);
    const QList<Direction> directions{
        {"向右", {450, 250}, {450, 230}}, {"向左", {250, 210}, {250, 230}}, {"向上", {370, 130}, {350, 130}},
        {"向下", {330, 330}, {350, 330}}, {"右下", {450, 290}, {430, 310}}, {"左下", {290, 330}, {270, 310}},
        {"左上", {250, 170}, {270, 150}}, {"右上", {410, 130}, {430, 150}},
    };
    for (const auto &[name, pos, expected] : directions) {
        drag(m_overlay, start, expected);
        const QImage straight = exported();
        QTest::keyClick(m_overlay, Qt::Key_Backspace);

        // 画的时候按住 Shift。
        drag(m_overlay, start, pos, Qt::ShiftModifier);
        QVERIFY2(exported() == straight, name);
        // 画完后按住 Shift 拖端点，方向以另一个端点为准。按在离端点中心 3 像素的地方也一样。
        drag(m_overlay, expected, start + QPoint(40, 60));
        QVERIFY2(exported() != straight, name);
        const QPoint grab(3, 0);
        drag(m_overlay, start + QPoint(40, 60) + grab, pos + grab, Qt::ShiftModifier);
        QVERIFY2(exported() == straight, name);
        // 拖起点时以终点为准。
        drag(m_overlay, start, start + QPoint(40, 60));
        drag(m_overlay, start + QPoint(40, 60), expected + start - pos, Qt::ShiftModifier);
        QVERIFY2(exported() == straight, name);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void AnnotationTest::shiftCanChangeWhileDragging()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    if (toolSpecs()[tool].tool == Tool::Mosaic)
        openWithSelection(gradientFrame());
    const QPoint start(200, 200);
    const QPoint pos(400, 230);
    const QImage blank = exported();
    const auto looksLike = [&](const QImage &expected) {
        return isSameDrawing(toolSpecs()[tool], variant, blank, exported(), expected);
    };
    QVERIFY(openTool(toolSpecs()[tool]));
    variantButtons()[variant]->click();
    drag(m_overlay, start, pos);
    const QImage free = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    // 一直按住 Shift 画出来的样子。
    drag(m_overlay, start, pos, Qt::ShiftModifier);
    const QImage constrained = exported();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QVERIFY(constrained != free);

    // 鼠标停着不动，按下和松开 Shift 立刻生效。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, start);
    QTest::mouseMove(m_overlay, pos);
    QTest::keyPress(m_overlay, Qt::Key_Shift);
    QVERIFY(looksLike(constrained));
    QTest::keyRelease(m_overlay, Qt::Key_Shift);
    QVERIFY(looksLike(free));
    QTest::keyPress(m_overlay, Qt::Key_Shift);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, Qt::ShiftModifier, pos);
    // 松开鼠标后画完了，再松开 Shift 不影响它。
    QTest::keyRelease(m_overlay, Qt::Key_Shift);
    QVERIFY(looksLike(constrained));
    QTest::keyClick(m_overlay, Qt::Key_Shift);
    QVERIFY(looksLike(constrained));
}

void AnnotationTest::clickDrawsNothing()
{
    const QImage blank = exported();
    for (const ToolSpec &spec : toolSpecs()) {
        if (spec.tool == Tool::Number)
            continue;
        QVERIFY(openTool(spec));
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, kSelection.center());
        m_overlay->grab();
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, kSelection.center());
        QCOMPARE(exported(), blank);
    }
}

static const bool registered = registerTest<AnnotationTest>();

#include "AnnotationTest.moc"
