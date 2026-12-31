#include "support/Fixture.h"

#include <QApplication>
#include <QCursor>
#include <QInputMethod>
#include <QInputMethodEvent>
#include <QWheelEvent>

namespace {

// 缩小以后比较，只看内容的位置、方向和颜色。画面缩放过，按新的大小重画的标注边缘更清晰。
bool looksAlike(const QImage &a, const QImage &b)
{
    const auto small = [](const QImage &image) {
        return image.scaled(image.size() / 8, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    return a.size() == b.size() && looksSame(small(a), small(b), 48);
}

} // namespace

// 在贴图上画标注。
class PinAnnotationTest : public Fixture {
    Q_OBJECT

private slots:
    void pinCanBeAnnotated_data() { everyVariant_data(); }
    void pinCanBeAnnotated();
    void pinAnnotationsCanBeEditedAgain();
    void finishingClosesTool_data();
    void finishingClosesTool();
    void resizedPinCanBeAnnotated();
    void pinCanBeStretched();
    void pinAnnotationsFollowTransforms_data() { everyVariant_data(); }
    void pinAnnotationsFollowTransforms();
    void brushedMosaicFollowsTransforms();
    void turnedTextCanBeEdited();
    void pinLeavesDesktopUsableWhileAnnotating();
    void pinCanBeAdjustedWhileAnnotating();
    void handlesOutsidePinStayReachable();
};

// 贴图和截图用同一套标注工具，在同样的地方画出来的结果一样。
void PinAnnotationTest::pinCanBeAnnotated()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    const auto open = [&] {
        QVERIFY2(openTool(spec), "工具栏里打不开这个工具");
        variantButtons()[variant]->click();
    };
    const auto annotate = [&] { draw(spec, {200, 200}, {420, 260}); };
    openWithSelection(gradientFrame());
    const QImage blank = exported();
    open();
    annotate();
    const QImage expected = exported();

    PinnedImage *pin = pinSelection(gradientFrame());
    pin->setWindowOpacity(0.3);
    annotatePin(pin);
    // 标注时贴图留在原处，完全不透明，工具栏在它下方。
    const QRect pixels(kSelection.topLeft() * kScale, kSelection.size() * kScale);
    QCOMPARE(difference(shown().copy(pixels), gradientFrame().image.copy(pixels)), "");
    QCOMPARE(qRound(pin->windowOpacity() * 100), 100);
    QVERIFY(onScreen(toolbar()).top() > kSelection.bottom());
    QVERIFY(pin->rect().contains(toolbar()->geometry()));
    open();
    QVERIFY(pin->rect().contains(propertyBar()->geometry()));
    QVERIFY2(repaintsEverythingChangedBy(annotate), "有残影");

    keyboardReleased = false;
    clickButton(toolbar(), "完成标注");
    QVERIFY(!toolbar()->isVisible());
    QVERIFY(keyboardReleased);
    QCOMPARE(pin->geometry(), kSelection);
    QVERIFY(pin->mask().isEmpty());
    QCOMPARE(qRound(pin->windowOpacity() * 100), 30);
    const QImage annotated = copiedPin(pin);
    QVERIFY(looksSame(shownPin(pin), annotated));
    QCOMPARE(annotated.dotsPerMeterX(), blank.dotsPerMeterX());
    // 马赛克的方格从各自的左上角铺起，颜色也是随机取的，只比较遮住的范围。
    if (spec.tool == Tool::Mosaic) {
        const QRect covered(QPoint(100, 120) * kScale, QSize(220, 60) * kScale);
        for (const QPoint &pixel : changedPixels(blank, annotated))
            QVERIFY(covered.contains(pixel));
        // 条形码的条纹之间接上了背景，和原来几乎一样，只数条纹。
        const int least = variant == kBarcode ? 4 : 9;
        QVERIFY(changedPixels(blank, annotated).size() > covered.width() * covered.height() * least / 10);
    } else {
        QVERIFY(looksSame(annotated, expected));
    }
}

// 再次打开标注时，之前画的还能选中、修改和删除。
void PinAnnotationTest::pinAnnotationsCanBeEditedAgain()
{
    PinnedImage *pin = pinSelection(plainFrame());
    const QImage blank = copiedPin(pin);
    annotatePin(pin);
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), {200, 200}, {300, 260});
    QTest::keyClick(m_view, Qt::Key_Escape);
    QVERIFY(copiedPin(pin) != blank);

    // 不在标注时，画好的标注是图片的一部分，按住它拖动的是整张贴图。标注留在原来的内容上。
    hover(pin, {150, 150});
    QCOMPARE(pin->cursor().shape(), Qt::ArrowCursor);
    const QImage drawn = copiedPin(pin);
    dragPin(pin, {150, 150}, {40, 30});
    QCOMPARE(pin->geometry(), kSelection.translated(40, 30));
    QCOMPARE(copiedPin(pin), drawn);
    annotatePin(pin);
    clickView({290, 260});
    QTest::keyClick(m_view, Qt::Key_Backspace);
    QTest::keyClick(m_view, Qt::Key_Return);
    QCOMPARE(difference(copiedPin(pin), blank), "");

    // 写了一半的文字，完成时保留下来。
    annotatePin(pin);
    clickAndType({250, 200}, "文字");
    clickButton(toolbar(), "完成标注");
    QVERIFY(copiedPin(pin) != blank);
}

void PinAnnotationTest::finishingClosesTool_data()
{
    QTest::addColumn<int>("tool");
    for (int tool = 0; tool < toolSpecs().size(); ++tool)
        QTest::newRow(qPrintable(toolSpecs()[tool].settingsKey)) << tool;
}

// 开着工具完成标注，再次标注时没有选中的工具，点一下按钮就能打开它接着画。
void PinAnnotationTest::finishingClosesTool()
{
    QFETCH(int, tool);
    const ToolSpec &spec = toolSpecs()[tool];
    PinnedImage *pin = pinSelection(gradientFrame());
    const QImage blank = copiedPin(pin);
    annotatePin(pin);
    QVERIFY(openTool(spec));
    clickButton(toolbar(), "完成标注");

    annotatePin(pin);
    for (const QToolButton *button : toolbar()->findChildren<QToolButton *>())
        QVERIFY2(!button->isChecked(), qPrintable("还显示为选中：" + button->defaultAction()->text()));
    QVERIFY(!propertyBar()->isVisible());
    QVERIFY(openTool(spec));
    QCOMPARE(openedTool(), spec.name());
    draw(spec, {200, 200}, {420, 260});
    clickButton(toolbar(), "完成标注");
    QVERIFY(copiedPin(pin) != blank);
}

// 缩放过的贴图，标注画在鼠标的位置，粗细和屏幕上看到的一样，图片保持原来的像素。
void PinAnnotationTest::resizedPinCanBeAnnotated()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(100, 100, 400, 201));
    dragPin(pin, {399, 100}, {-200, 0});
    QCOMPARE(pin->size(), QSize(200, 101));
    const QRect place = pin->geometry();
    const QImage before = copiedPin(pin);

    annotatePin(pin);
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), place.topLeft() + QPoint(100, 40), place.topLeft() + QPoint(150, 80));
    QTest::keyClick(m_view, Qt::Key_Escape);
    const QImage after = copiedPin(pin);
    QCOMPARE(after.size(), QSize(800, 402));
    QCOMPARE(after.devicePixelRatio(), kScale);
    QCOMPARE(pin->geometry(), place);
    QRect changed;
    for (const QPoint &pixel : changedPixels(before, after))
        changed |= QRect(pixel, QSize(1, 1));
    // 显示的 1 个逻辑像素对应图片的 4 个像素。
    const QRect expected(400, 160, 200, 160);
    QVERIFY(expected.adjusted(-4, -4, 4, 4).contains(changed));
    QVERIFY(changed.contains(expected.adjusted(4, 4, -4, -4)));

    // 缩得很小时，噪点色块仍然能完整遮住内容。选了工具后，从图片的边上也能开始画。
    dragPin(pin, {199, 100}, {-1000, -1000});
    const QRect smallest = pin->geometry();
    const QImage uncovered = copiedPin(pin);
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    draw(toolSpec(Tool::Mosaic), smallest.topLeft(), smallest.bottomRight() + QPoint(5, 5));
    QTest::keyClick(m_view, Qt::Key_Escape);
    QCOMPARE(pin->geometry(), smallest);
    const QImage covered = copiedPin(pin);
    QCOMPARE(changedPixels(uncovered, covered).size(), covered.width() * covered.height());
}

// 按住 Shift 拖动边或角时，宽和高可以分开改变。
void PinAnnotationTest::pinCanBeStretched()
{
    const QRect original(300, 200, 200, 100);
    PinnedImage *pin = pinSelection(gradientFrame(), original);
    const QImage image = copiedPin(pin);
    dragPin(pin, {199, 50}, {100, 40}, Qt::ShiftModifier);
    QCOMPARE(pin->geometry(), QRect(300, 200, 300, 100));
    dragPin(pin, {1, 1}, {-20, -60}, Qt::ShiftModifier);
    QCOMPARE(pin->geometry(), QRect(280, 140, 320, 160));
    // 复制的图片和看到的形状一样。宽和高放大的倍数相同，所以还是原来的像素。
    const QImage stretched = copiedPin(pin);
    QCOMPARE(stretched.size(), QSize(400, 200));
    dragPin(pin, {160, 159}, {0, -80}, Qt::ShiftModifier);
    QCOMPARE(pin->geometry(), QRect(280, 140, 320, 80));
    const QImage flat = copiedPin(pin);
    QCOMPARE(flat.size(), QSize(640, 160));
    QCOMPARE(flat.devicePixelRatio(), kScale);
    QCOMPARE(flat.dotsPerMeterX(), image.dotsPerMeterX());
    QCOMPARE(flat.colorSpace(), image.colorSpace());

    // 不按 Shift 时保持现在的长宽比。
    dragPin(pin, {319, 79}, {-160, -40});
    QCOMPARE(pin->geometry(), QRect(280, 140, 160, 40));
    QCOMPARE(copiedPin(pin), flat);
    // 拖动途中松开 Shift，从按下时的形状按比例变化。
    const QPoint corner = pin->mapToGlobal(QPoint(159, 39));
    const auto moveTo = [&](const QPoint &offset, Qt::KeyboardModifiers modifiers) {
        QTest::mouseEvent(QTest::MouseMove, pin, Qt::LeftButton, modifiers, pin->mapFromGlobal(corner + offset));
    };
    QTest::mousePress(pin, Qt::LeftButton, Qt::ShiftModifier, {159, 39});
    moveTo({10, 60}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), QSize(170, 100));
    moveTo({160, 0}, {});
    QCOMPARE(pin->size(), QSize(320, 80));
    QTest::mouseRelease(pin, Qt::LeftButton, {}, pin->mapFromGlobal(corner + QPoint(160, 0)));
    QCOMPARE(copiedPin(pin), flat);

    // 拉回原来的形状，像素也和原来一样。
    dragPin(pin, {319, 79}, {-120, 20}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), original.size());
    QCOMPARE(difference(copiedPin(pin), image), "");
    // 和按比例缩放时一样，不会小到找不到。
    dragPin(pin, {199, 50}, {-1000, 0}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), QSize(24, 100));
    dragPin(pin, {12, 99}, {0, 100000}, Qt::ShiftModifier);
    QCOMPARE(pin->size(), QSize(24, 8192));
}

// 翻转、旋转和改变大小时，标注跟着图片变，之后仍然可以选中、移动和删除。
void PinAnnotationTest::pinAnnotationsFollowTransforms()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    const QPoint from(200, 200);
    const QPoint to(420, 260);
    // 一定在标注上、又不在手柄上的一点：图形的边缘，线条的中点，第一个字，序号的正中。
    const bool ellipse = spec.tool == Tool::Ellipse || (spec.tool == Tool::Spotlight && variant == 1);
    const QPoint onItem = ellipse   ? QPoint(232, 251)
        : isShape(spec.tool)        ? QPoint(250, 200)
        : spec.tool == Tool::Text   ? QPoint(216, 216)
        : spec.tool == Tool::Number ? to
                                    : (from + to) / 2;
    PinnedImage *pin = pinSelection(spec.tool == Tool::Mosaic ? gradientFrame() : plainFrame());
    QImage blank = copiedPin(pin);
    annotatePin(pin);
    QVERIFY(openTool(spec));
    variantButtons()[variant]->click();
    draw(spec, from, to);
    clickButton(toolbar(), "完成标注");

    // 每一步之后，标注上的那一点换算到贴图里的新位置。
    QPointF point = onItem - kSelection.topLeft();
    const auto check = [&](const QImage &expected, bool roughly = false) {
        const auto same = roughly ? looksAlike : [](const QImage &a, const QImage &b) { return looksSame(a, b); };
        QVERIFY(same(copiedPin(pin), expected));
        const QSize shownSize = pin->size() * kScale;
        QVERIFY(looksAlike(shownPin(pin), expected.scaled(shownSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)));
        const QPoint place = pin->geometry().topLeft() + point.toPoint();
        annotatePin(pin);
        // 再按一次方向相反的拖动，标注回到原处。
        for (const QPoint &offset : {QPoint(30, 10), QPoint(-30, -10)}) {
            const QPoint start = offset.x() > 0 ? place : place + QPoint(30, 10);
            const QImage before = copiedPin(pin);
            hover(m_view, m_view->mapFromGlobal(start));
            QCOMPARE(m_view->cursor().shape(), Qt::SizeAllCursor);
            drag(m_view, m_view->mapFromGlobal(start), m_view->mapFromGlobal(start + offset));
            QVERIFY(copiedPin(pin) != before);
        }
        clickButton(toolbar(), "完成标注");
        QVERIFY(same(copiedPin(pin), expected));
    };
    QImage image = copiedPin(pin);
    choosePinMenu(pin, "水平翻转");
    image = image.flipped(Qt::Horizontal);
    point.setX(pin->width() - point.x());
    check(image);
    choosePinMenu(pin, "向右旋转 90°");
    image = image.transformed(QTransform().rotate(90));
    point = QPointF(pin->width() - point.y(), point.x());
    check(image);
    choosePinMenu(pin, "垂直翻转");
    image = image.flipped(Qt::Vertical);
    point.setY(pin->height() - point.y());
    check(image);
    // 放大到 1.2 倍，图片的像素不变。
    QCOMPARE(pin->size(), QSize(300, 500));
    dragPin(pin, {299, 499}, {60, 100});
    QCOMPARE(pin->size(), QSize(360, 600));
    point *= 1.2;
    // 改变过大小的文字，可能整体偏一个像素。
    const bool isText = spec.tool == Tool::Text;
    check(image, isText);
    // 压扁一半，复制的图片也跟着变。拉回来以后和原来一样。
    dragPin(pin, {180, 599}, {0, -300}, Qt::ShiftModifier);
    point.ry() /= 2;
    check(image.scaled(720, 600, Qt::IgnoreAspectRatio, Qt::SmoothTransformation), true);
    dragPin(pin, {180, 299}, {0, 300}, Qt::ShiftModifier);
    point.ry() *= 2;
    check(image, isText);

    // 删掉以后只剩原来的图片。
    const QRect place = pin->geometry();
    annotatePin(pin);
    clickView(place.topLeft() + point.toPoint());
    QTest::keyClick(m_view, Qt::Key_Backspace);
    QTest::keyClick(m_view, Qt::Key_Escape);
    blank = blank.flipped(Qt::Horizontal).transformed(QTransform().rotate(90)).flipped(Qt::Vertical);
    QCOMPARE(difference(copiedPin(pin), blank), "");
}

// 涂抹的马赛克跟着图片变，不会露出遮住的内容，也不会换颜色。
void PinAnnotationTest::brushedMosaicFollowsTransforms()
{
    PinnedImage *pin = pinSelection(gradientFrame());
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    draw(toolSpec(Tool::Mosaic), {200, 200}, {420, 260});
    clickButton(toolbar(), "完成标注");
    const QImage image = copiedPin(pin);
    choosePinMenu(pin, "向左旋转 90°");
    choosePinMenu(pin, "向左旋转 90°");
    const QImage turned = copiedPin(pin);
    // 只有笔迹的边缘差一个像素。
    QVERIFY(changedPixels(turned, image.transformed(QTransform().rotate(180))).size() < 2000);
}

// 贴图转过、翻转过以后，仍然可以在原处改文字。
void PinAnnotationTest::turnedTextCanBeEdited()
{
    PinnedImage *pin = pinSelection(plainFrame());
    annotatePin(pin);
    clickAndType({200, 200}, "甲乙丙丁");
    const QRect box = onScreen(textEditor()).translated(-kSelection.topLeft());
    clickButton(toolbar(), "完成标注");
    const QImage before = copiedPin(pin);
    choosePinMenu(pin, "向右旋转 90°");
    choosePinMenu(pin, "水平翻转");

    // 输入框正好盖住转过以后的文字。
    const QRect turned(box.y(), box.x(), box.height(), box.width());
    const QPoint origin = pin->geometry().topLeft();
    annotatePin(pin);
    const QPoint start = origin + turned.topLeft();
    const QPoint middle(start.x() + turned.width() / 2, start.y());
    clickView(middle + QPoint(0, 10));
    clickView(middle + QPoint(0, 10));
    QVERIFY(textEditor());
    QCOMPARE(onScreen(textEditor()), turned.translated(origin));
    // 文字从上往下排，点最上面，光标到开头。
    QTest::mouseClick(textEditor()->viewport(), Qt::LeftButton, {}, {turned.width() / 2, 1});
    QCOMPARE(textEditor()->textCursor().position(), 0);
    const QRectF top = QGuiApplication::inputMethod()->cursorRectangle();
    QVERIFY(top.width() > top.height());
    QTest::mouseClick(textEditor()->viewport(), Qt::LeftButton, {}, {turned.width() / 2, turned.height() - 1});
    QCOMPARE(textEditor()->textCursor().position(), 4);
    // 输入法选字的窗口跟着光标走。
    QVERIFY(QGuiApplication::inputMethod()->cursorRectangle().top() > top.top() + 40);

    // 光标和选中的范围画在文字上。
    const auto painted = [&] { return textEditor()->grab().toImage(); };
    const QImage atEnd = painted();
    QInputMethodEvent composing("戊己", {{QInputMethodEvent::Cursor, 1, 1, {}}});
    QApplication::sendEvent(QApplication::focusWidget(), &composing);
    QVERIFY(painted() != atEnd);
    typeText("");
    QTest::keyClick(textEditor(), Qt::Key_Home);
    const QImage atStart = painted();
    QVERIFY(atStart != atEnd);
    QTest::keySequence(textEditor(), QKeySequence::SelectAll);
    QVERIFY(changedPixels(atStart, painted()).size() > atStart.width() * atStart.height() / 3);
    // 换成同样的字，结果和直接翻转一样。
    typeText("甲乙丙丁");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    clickButton(toolbar(), "完成标注");
    QVERIFY(looksSame(copiedPin(pin), before.transformed(QTransform().rotate(90)).flipped(Qt::Horizontal)));
}

// 标注时只多了工具栏，图片和工具栏以外的地方仍然可以操作下面的程序。
void PinAnnotationTest::pinLeavesDesktopUsableWhileAnnotating()
{
    PinnedImage *pin = pinSelection(gradientFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    const auto covers = [&](const QPoint &pos) { return pin->mask().contains(pin->mapFromGlobal(pos)); };
    QVERIFY(covers({301, 201}));
    QVERIFY(covers(onScreen(toolbar()).center()));
    QVERIFY(covers(onScreen(propertyBar()).center()));
    for (const QPoint &outside :
         {QPoint(290, 250), QPoint(510, 250), QPoint(400, 190), onScreen(toolbar()).topLeft() - QPoint(0, 3)})
        QVERIFY(!covers(outside));
    // 指针移到外面时，由下面的程序决定样子。
    hover(pin, pin->mapFromGlobal(QPoint(400, 250)));
    const QCursor drawing = pin->cursor();
    cursorRefreshes = 0;
    hover(pin, pin->mapFromGlobal(onScreen(toolbar()).topLeft() - QPoint(0, 3)));
    QCOMPARE(pin->cursor(), drawing);
    QCOMPARE(cursorRefreshes, 0);

    // 下方放不下时，工具栏放到上方。
    PinnedImage *low = pinSelection(plainFrame(), QRect(300, 400, 200, 100));
    dragPin(low, {100, 50}, {0, low->screen()->availableGeometry().bottom() - 510});
    const QRect place = low->geometry();
    annotatePin(low);
    QVERIFY(onScreen(toolbar()).bottom() < place.top());
    // 图片大半在屏幕外时，工具栏仍然完整地留在屏幕里。
    QTest::keyClick(low, Qt::Key_Escape);
    dragPin(low, {100, 50}, {-450, 0});
    annotatePin(low);
    QVERIFY(low->screen()->geometry().contains(onScreen(toolbar())));
}

// 没有选工具时，标注途中也能移动、缩放、翻转贴图，工具栏跟着它。
void PinAnnotationTest::pinCanBeAdjustedWhileAnnotating()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    openShape(Tool::Rectangle, kFilled);
    draw(toolSpec(Tool::Rectangle), {320, 220}, {360, 240});
    const QImage drawn = copiedPin(pin);
    // 滚轮调的是工具的粗细，和截图时一样，不改变不透明度。
    const auto wheel = [&](Qt::KeyboardModifiers modifiers) {
        const QPointF pos = pin->mapFromGlobal(QPointF(400, 250));
        QWheelEvent event(pos, pin->mapToGlobal(pos), {}, {0, -QWheelEvent::DefaultDeltasPerStep}, Qt::NoButton,
                          modifiers, Qt::NoScrollPhase, false);
        QApplication::sendEvent(pin, &event);
    };
    variantButtons()[kOutlined]->click();
    wheel({});
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 3);
    variantButtons()[kFilled]->click();
    closeTool();
    const QRect bar = onScreen(toolbar());
    const auto dragOnScreen = [&](const QPoint &from, const QPoint &offset) {
        dragPin(pin, pin->mapFromGlobal(from), offset);
    };
    dragOnScreen({450, 250}, {-60, -40});
    QCOMPARE(onScreen(toolbar()), bar.translated(-60, -40));
    QCOMPARE(copiedPin(pin), drawn);
    // 右下角现在是 (440, 260)。
    hover(pin, pin->mapFromGlobal(QPoint(438, 258)));
    QCOMPARE(pin->cursor().shape(), Qt::SizeFDiagCursor);
    dragOnScreen({438, 258}, {200, 100});
    QCOMPARE(onScreen(toolbar()), bar.translated(140, 60));
    QVERIFY(looksSame(copiedPin(pin), drawn));
    // 标注时滚动和中键都不改变贴图大小或不透明度，双击也不会关掉画了一半的贴图。
    const QRect window = pin->geometry();
    wheel({});
    wheel(Qt::ControlModifier);
    QTest::mouseClick(pin, Qt::MiddleButton, {}, pin->mapFromGlobal(QPoint(400, 250)));
    QCOMPARE(pin->geometry(), window);
    QCOMPARE(pin->windowOpacity(), 1.0);
    doubleClick(pin, pin->mapFromGlobal(QPoint(600, 300)));
    QVERIFY(pin->isVisible());
    choosePinMenu(pin, "水平翻转");
    QVERIFY(toolbar()->isVisible());
    QVERIFY(looksSame(copiedPin(pin), drawn.flipped(Qt::Horizontal)));
    // 标注现在在 (560..., 200...)，放大了一倍，点它的中间可以选中。
    clickView({580, 220});
    QTest::keyClick(pin, Qt::Key_Backspace);
    QTest::keyClick(pin, Qt::Key_Escape);
    QCOMPARE(pin->geometry(), QRect(240, 160, 400, 200));
    QImage blank = drawn;
    blank.fill(Qt::white);
    QCOMPARE(difference(copiedPin(pin), blank), "");

    // 正在输入文字时旋转，输入框跟着文字转，还可以接着输入。
    annotatePin(pin);
    clickAndType({260, 180}, "文");
    const QRect before = onScreen(textEditor()).translated(-240, -160);
    choosePinMenu(pin, "向右旋转 90°");
    QVERIFY(textEditor());
    const QRect turned(200 - before.y() - before.height(), before.x(), before.height(), before.width());
    QCOMPARE(onScreen(textEditor()), turned.translated(340, 60));
    QCOMPARE(pin->mask().contains(textEditor()->geometry()), true);
    pin->activateWindow();
    typeText("字");
    QCOMPARE(textEditor()->toPlainText(), "文字");
}

// 标注超出图片时，露在外面的手柄仍然能拖动。
void PinAnnotationTest::handlesOutsidePinStayReachable()
{
    PinnedImage *pin = pinSelection(plainFrame(), QRect(300, 200, 200, 100));
    annotatePin(pin);
    openShape(Tool::Rectangle, kOutlined);
    draw(toolSpec(Tool::Rectangle), {320, 220}, {560, 180});
    const auto covers = [&](const QPoint &pos) { return pin->mask().contains(pin->mapFromGlobal(pos)); };
    QVERIFY(covers({560, 180}));
    // 角的外侧用来旋转。
    QVERIFY(covers({568, 172}));
    QVERIFY(!covers({530, 195}));
    hover(pin, pin->mapFromGlobal(QPoint(560, 180)));
    QCOMPARE(pin->cursor().shape(), Qt::SizeBDiagCursor);
    drag(pin, pin->mapFromGlobal(QPoint(560, 180)), pin->mapFromGlobal(QPoint(480, 280)));
    // 拖回来以后，外面不再占用。
    QVERIFY(!covers({560, 180}));
}

static const bool registered = registerTest<PinAnnotationTest>();

#include "PinAnnotationTest.moc"
