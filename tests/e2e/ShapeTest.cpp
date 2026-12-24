#include "support/Fixture.h"

#include "annotation/Style.h"
#include "ui/ColorControl.h"

#include <QApplication>
#include <QLabel>
#include <QSettings>
#include <QSignalSpy>
#include <QWheelEvent>

#include <array>

// 矩形、圆形和聚光灯。
class ShapeTest : public Fixture {
    Q_OBJECT

private slots:
    void shapeFillsDraggedArea_data();
    void shapeFillsDraggedArea();
    void shiftDrawsSquareOrCircle_data() { shapeFillsDraggedArea_data(); }
    void shiftDrawsSquareOrCircle();
    void shapeCanBeResized_data();
    void shapeCanBeResized();
    void shapeCanBeRotated_data() { shapeFillsDraggedArea_data(); }
    void shapeCanBeRotated();
    void rotationLeavesSelectionEdgesAlone();
    void insideOfOutlinedShapeCanBeDrawnOn();
    void smallShapeCanBeMoved();
    void filledShapeHasNoWidth();
    void cornerRadiusCanBeTyped();
    void cornerRadiusInputKeepsKeysToItself();
    void cornerRadiusCanBeDragged();
    void cornerRadiusIsSaved();
    void spotlightDimsTheRest_data();
    void spotlightDimsTheRest();
    void spotlightsShareOneMask();
    void maskDepthCanBeChanged();
    void maskComesAndGoesWithSpotlights();
    void insideOfSpotlightCanBeDrawnOn();
    void maskDepthIsSaved();
    void sliderIsFilledWithAccentColor();
    void arrowKeysFineTuneSlider_data();
    void arrowKeysFineTuneSlider();
};

void ShapeTest::shapeFillsDraggedArea_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<int>("variant");
    QTest::newRow("空心矩形") << Tool::Rectangle << kOutlined;
    QTest::newRow("实心矩形") << Tool::Rectangle << kFilled;
    QTest::newRow("空心圆形") << Tool::Ellipse << kOutlined;
    QTest::newRow("实心圆形") << Tool::Ellipse << kFilled;
}

void ShapeTest::shapeFillsDraggedArea()
{
    QFETCH(Tool, tool);
    QFETCH(int, variant);
    const QImage blank = exported();
    const QPoint start(200, 150);
    // 图形的外缘正好是拖动的范围，线条再粗也不会超出，粗到中间没有空隙时就是实心的。
    for (const auto &[size, width] : {std::pair(QSize(200, 100), 8), std::pair(QSize(20, 12), annotation::kMaxWidth),
                                      std::pair(QSize(3, 3), annotation::kMaxWidth)}) {
        openShape(tool, variant, width);
        const QImage drawn = drawnOnce({start, size});
        const QList<QPoint> pixels = changedPixels(blank, drawn);
        QRect area;
        for (const QPoint &pixel : pixels)
            area |= QRect(pixel, QSize(1, 1));
        const QPoint corner = (start - kSelection.topLeft()) * kScale;
        QCOMPARE(area, QRect(corner, size * kScale));

        const QPoint center = corner + QPoint(size.width(), size.height()) * kScale / 2;
        const bool hollow = variant == kOutlined && width * 2 < size.height();
        QCOMPARE(pixels.contains(center), !hollow);
        if (!hollow)
            continue;
        // 四边正中的线条和设定的一样粗。
        for (const QPoint &offset : {QPoint(corner.x() + width, center.y()), QPoint(center.x(), corner.y() + width)})
            QVERIFY(pixels.contains(offset));
        const int inner = width * kScale;
        QVERIFY(pixels.contains(QPoint(corner.x() + inner - 1, center.y())));
        QVERIFY(!pixels.contains(QPoint(corner.x() + inner + 1, center.y())));
        QVERIFY(pixels.contains(QPoint(center.x(), corner.y() + inner - 1)));
        QVERIFY(!pixels.contains(QPoint(center.x(), corner.y() + inner + 1)));
    }

    // 宽或高太小时看不出是什么图形，当作误点。
    for (const QSize &size : {QSize(1, 1), QSize(200, 0), QSize(2, 100)})
        QCOMPARE(drawnOnce({start, size}), blank);
}

void ShapeTest::shiftDrawsSquareOrCircle()
{
    QFETCH(Tool, tool);
    QFETCH(int, variant);
    openShape(tool, variant);
    const QPoint start(350, 230);
    // 边长取横竖两个方向里拖得更远的那个，四个方向都一样。
    const QList<std::pair<QPoint, QPoint>> drags{
        {{100, 40}, {100, 100}}, {{-40, 90}, {-90, 90}}, {{-100, -30}, {-100, -100}}, {{60, -90}, {90, -90}}};
    for (const auto &[offset, expected] : drags) {
        drag(m_overlay, start, start + expected);
        const QImage regular = exported();
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
        drag(m_overlay, start, start + offset, Qt::ShiftModifier);
        QCOMPARE(exported(), regular);

        // 画完后按住 Shift 拖角上的手柄也一样，对角不动。
        const QPoint moved = start + QPoint(33, 47);
        drag(m_overlay, start + expected, moved);
        QVERIFY(exported() != regular);
        drag(m_overlay, moved, start + offset, Qt::ShiftModifier);
        QCOMPARE(exported(), regular);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void ShapeTest::shapeCanBeResized_data()
{
    QTest::addColumn<QPoint>("from");
    QTest::addColumn<QPoint>("to");
    QTest::addColumn<QRect>("expected");
    QTest::addColumn<Qt::CursorShape>("cursor");
    // 图形一开始是 (200, 150) 到 (400, 250)。
    const auto rect = [](int left, int top, int right, int bottom) {
        return QRect(left, top, right - left, bottom - top);
    };
    QTest::newRow("左上角") << QPoint(200, 150) << QPoint(230, 170) << rect(230, 170, 400, 250) << Qt::SizeFDiagCursor;
    QTest::newRow("右上角") << QPoint(400, 150) << QPoint(430, 170) << rect(200, 170, 430, 250) << Qt::SizeBDiagCursor;
    QTest::newRow("左下角") << QPoint(200, 250) << QPoint(230, 270) << rect(230, 150, 400, 270) << Qt::SizeBDiagCursor;
    QTest::newRow("右下角") << QPoint(400, 250) << QPoint(430, 270) << rect(200, 150, 430, 270) << Qt::SizeFDiagCursor;
    QTest::newRow("左边") << QPoint(200, 200) << QPoint(230, 220) << rect(230, 150, 400, 250) << Qt::SizeHorCursor;
    QTest::newRow("右边") << QPoint(400, 200) << QPoint(430, 220) << rect(200, 150, 430, 250) << Qt::SizeHorCursor;
    QTest::newRow("上边") << QPoint(300, 150) << QPoint(330, 170) << rect(200, 170, 400, 250) << Qt::SizeVerCursor;
    QTest::newRow("下边") << QPoint(300, 250) << QPoint(330, 270) << rect(200, 150, 400, 270) << Qt::SizeVerCursor;
    // 拖过对边或对角后图形翻到另一侧。
    QTest::newRow("右边拖过左边") << QPoint(400, 200) << QPoint(150, 200) << rect(150, 150, 200, 250)
                                  << Qt::SizeHorCursor;
    QTest::newRow("右下角拖过左上角") << QPoint(400, 250) << QPoint(120, 100) << rect(120, 100, 200, 150)
                                      << Qt::SizeFDiagCursor;
}

void ShapeTest::shapeCanBeResized()
{
    QFETCH(QPoint, from);
    QFETCH(QPoint, to);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    for (const Tool tool : {Tool::Rectangle, Tool::Ellipse}) {
        openShape(tool, kOutlined);
        const QImage resized = drawnOnce(expected);
        drag(m_overlay, {200, 150}, {400, 250});
        hover(m_overlay, from);
        QCOMPARE(m_overlay->cursor().shape(), cursor);
        // 手柄是白色的圆点。
        QCOMPARE(shown().pixelColor(from * kScale), QColor(Qt::white));
        QVERIFY(repaintsEverythingChangedBy([&] { drag(m_overlay, from, to); }));
        QVERIFY(looksSame(exported(), resized));
        QTest::keyClick(m_overlay, Qt::Key_Backspace);

        // 边上的手柄只改一个方向，按住 Shift 也一样。
        if (cursor == Qt::SizeHorCursor || cursor == Qt::SizeVerCursor) {
            drag(m_overlay, {200, 150}, {400, 250});
            drag(m_overlay, from, to, Qt::ShiftModifier);
            QVERIFY(looksSame(exported(), resized));
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
        }
    }
}

void ShapeTest::shapeCanBeRotated()
{
    QFETCH(Tool, tool);
    QFETCH(int, variant);
    openShape(tool, variant);
    const QImage upright = drawnOnce({250, 100, 100, 200});
    const QImage resized = drawnOnce({230, 100, 120, 230});

    // 中心是 (300, 200)。鼠标在四角外侧时，指针是两端带箭头、弯成直角的线，拐角朝着图形外面；离开后变回十字。
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage original = exported();
    hover(m_overlay, {150, 100});
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    // 从左上角开始顺时针排列。
    QList<QImage> rotateCursors;
    for (const QPoint &corner : {QPoint(190, 140), QPoint(410, 140), QPoint(410, 260), QPoint(190, 260)}) {
        hover(m_overlay, corner);
        QCOMPARE(m_overlay->cursor().shape(), Qt::BitmapCursor);
        const QImage image = m_overlay->cursor().pixmap().toImage();
        const auto isBlack = [&](const QPointF &offset) {
            const QPointF pos = QTransform().rotate(90 * rotateCursors.size()).map(offset);
            return image.pixelColor(((pos + m_overlay->cursor().hotSpot()) * kScale).toPoint()) == QColor(Qt::black);
        };
        // 左上角的指向 3 点和 6 点，后面几个依次多转 90°。拐角是圆的，里面是空的。
        QVERIFY(isBlack({6, -4}));
        QVERIFY(isBlack({-4, 6}));
        QVERIFY(!isBlack({-4, -4}));
        QVERIFY(!isBlack({4, 4}));
        rotateCursors.append(image);
        hover(m_overlay, {150, 100});
        QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
    }
    // 离角更近时调大小，不旋转。
    hover(m_overlay, {405, 255});
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeFDiagCursor);
    hover(m_overlay, {410, 260});
    // 改样式时指针不会变回十字。
    QTest::mouseClick(colorButtons()[1], Qt::LeftButton);
    QCOMPARE(m_overlay->cursor().pixmap().toImage(), rotateCursors[2]);
    QTest::mouseClick(colorButtons()[0], Qt::LeftButton);

    // 斜着的时候画出来的内容都重绘过，转回去和原来一样。(410, 260) 和 (360, 310) 到中心的距离相同。
    QVERIFY(repaintsEverythingChangedBy([&] { drag(m_overlay, {410, 260}, {360, 310}); }));
    const QImage tilted = exported();
    QVERIFY(!looksSame(tilted, original));
    drag(m_overlay, {360, 310}, {410, 260});
    QVERIFY(looksSame(exported(), original));

    // 斜着缩放时对角不动。
    drag(m_overlay, {410, 260}, {360, 310});
    const auto tiltedPoint = [](const QPointF &offset) {
        const qreal degrees = QLineF({300, 200}, {360, 310}).angleTo(QLineF({300, 200}, {410, 260}));
        return (QTransform().rotate(degrees).map(offset) + QPointF(300, 200)).toPoint();
    };
    const QPoint opposite = tiltedPoint({-100, -50});
    const QRect nearOpposite((opposite - QPoint(8, 8) - kSelection.topLeft()) * kScale, QSize(16, 16) * kScale);
    drag(m_overlay, tiltedPoint({100, 50}), tiltedPoint({130, 80}));
    QVERIFY(!looksSame(exported(), tilted));
    if (tool == Tool::Rectangle)
        QVERIFY(looksSame(exported().copy(nearOpposite), tilted.copy(nearOpposite)));
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 顺时针转 90° 后宽高互换，中心不变。
    drag(m_overlay, {200, 150}, {400, 250});
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {190, 140});
    QTest::mouseEvent(QTest::MouseMove, m_overlay, Qt::NoButton, {}, {360, 90});
    // 拖动时指针跟着转，左上角的变成右上角的。
    QVERIFY(looksSame(m_overlay->cursor().pixmap().toImage(), rotateCursors[1]));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {360, 90});
    QVERIFY(looksSame(exported(), upright));
    // 手柄和指针的方向也跟着转。原来的右下角转到了左下角。
    for (const auto &[pos, cursor] :
         {std::pair(QPoint(250, 300), Qt::SizeBDiagCursor), std::pair(QPoint(300, 300), Qt::SizeVerCursor),
          std::pair(QPoint(250, 200), Qt::SizeHorCursor)}) {
        hover(m_overlay, pos);
        QCOMPARE(m_overlay->cursor().shape(), cursor);
    }
    drag(m_overlay, {250, 300}, {230, 330});
    QVERIFY(looksSame(exported(), resized));
}

void ShapeTest::rotationLeavesSelectionEdgesAlone()
{
    // 图形的角离选区的角很近，选区的角仍然可以拖动。
    openShape(Tool::Rectangle, kOutlined);
    drag(m_overlay, kSelection.topLeft() + QPoint(10, 10), {400, 250});
    hover(m_overlay, kSelection.topLeft());
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeFDiagCursor);
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() - QPoint(20, 20));
    QCOMPARE(exported().size(), (kSelection.size() + QSize(20, 20)) * kScale);
}

void ShapeTest::insideOfOutlinedShapeCanBeDrawnOn()
{
    // 圈出来的内容上可以继续画标注，不会拖走圈它的图形。
    for (const Tool tool : {Tool::Rectangle, Tool::Ellipse}) {
        openShape(tool, kOutlined);
        drag(m_overlay, {200, 150}, {400, 250});
        const QImage outer = exported();
        drag(m_overlay, {270, 180}, {330, 220});
        QVERIFY(exported() != outer);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
        QCOMPARE(exported(), outer);
        // 实心的图形里面都能拖动。
        QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
        variantButtons()[kFilled]->click();
        const QImage filled = exported();
        hover(m_overlay, {270, 190});
        QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);
        drag(m_overlay, {270, 190}, {290, 200});
        QVERIFY(exported() != filled);
        drag(m_overlay, {290, 200}, {270, 190});
        QCOMPARE(exported(), filled);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
}

void ShapeTest::smallShapeCanBeMoved()
{
    // 图形很小时只有四角有手柄，边上留出拖动整个图形的地方。
    openShape(Tool::Rectangle, kOutlined);
    const QImage moved = drawnOnce({250, 180, 30, 30});
    drag(m_overlay, {200, 150}, {230, 180});
    drag(m_overlay, {215, 150}, {265, 180});
    QCOMPARE(exported(), moved);
}

void ShapeTest::filledShapeHasNoWidth()
{
    const QPoint blank(150, 120);
    const auto scroll = [&] {
        QWheelEvent event(blank, m_overlay->mapToGlobal(blank), {}, {0, 5 * QWheelEvent::DefaultDeltasPerStep},
                          Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(m_overlay, &event);
    };
    for (const Tool tool : {Tool::Rectangle, Tool::Ellipse}) {
        openShape(tool, kFilled, 7);
        auto *slider = propertyBar()->findChild<QSlider *>();
        QVERIFY(!slider->isEnabled());
        drag(m_overlay, {200, 150}, {400, 250});
        const QImage drawn = exported();
        scroll();
        QCOMPARE(exported(), drawn);
        // 在不能用的滑块上拖动，不会在滑块下面画出标注。那里在选区外，看原来的图形是不是还选中着。
        const QImage screen = shown();
        drag(slider, {10, 5}, {60, 15});
        QCOMPARE(shown(), screen);
        QTest::keyClick(m_overlay, Qt::Key_Backspace);

        // 换回空心时粗细还在。
        variantButtons()[kOutlined]->click();
        QVERIFY(slider->isEnabled());
        QCOMPARE(slider->value(), 7);
        scroll();
        QCOMPARE(slider->value(), 12);
    }
}

void ShapeTest::cornerRadiusCanBeTyped()
{
    // 圆形没有圆角可调。
    openShape(Tool::Ellipse, kFilled);
    QVERIFY(!cornerRadiusInput()->isVisible());
    const QImage circle = drawnOnce({200, 150, 100, 100});

    openShape(Tool::Rectangle, kFilled);
    QVERIFY(cornerRadiusInput()->isVisible());
    QCOMPARE(cornerRadiusInput()->text(), "0");
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {300, 250});
    const auto painted = [&](const QPoint &fromCorner) {
        const QPoint pixel = (QPoint(200, 150) + fromCorner - kSelection.topLeft()) * kScale;
        return exported().pixel(pixel) != blank.pixel(pixel);
    };
    QVERIFY(painted({0, 0}));

    // 点一下选中原来的数值，直接输入新的，选中的矩形马上跟着变。
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "2x0");
    QCOMPARE(cornerRadiusInput()->text(), "20");
    // 圆角半径是 20 时，离角 (3, 3) 的地方在圆弧外面，(8, 8) 在里面。
    QVERIFY(!painted({3, 3}));
    QVERIFY(painted({8, 8}));
    QVERIFY(painted({20, 0}));

    // 点“圆角”两个字没有作用，不会在下面的截图上画标注，也不会取消选中。
    const QImage screen = shown();
    QTest::mouseClick(cornerRadiusInput()->parentWidget(), Qt::LeftButton, {}, {16, 10});
    QCOMPARE(shown(), screen);

    // 再点一下移动光标，不会重新全选。
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QVERIFY(!cornerRadiusInput()->hasSelectedText());
    // 数值最多三位。超过边长的一半时按一半画，正方形就成了圆。
    QTest::keyClick(cornerRadiusInput(), Qt::Key_End);
    QTest::keyClicks(cornerRadiusInput(), "09");
    QCOMPARE(cornerRadiusInput()->text(), "200");
    QVERIFY(looksSame(exported(), circle));

    // 空心矩形的线条在圆角处也一样粗，内侧的圆角按线条的粗细缩小。
    cornerRadiusInput()->selectAll();
    QTest::keyClicks(cornerRadiusInput(), "20");
    variantButtons()[kOutlined]->click();
    propertyBar()->findChild<QSlider *>()->setValue(4);
    QVERIFY(!painted({3, 3}));
    QVERIFY(painted({7, 7}));
    QVERIFY(!painted({9, 9}));
}

void ShapeTest::cornerRadiusInputKeepsKeysToItself()
{
    openShape(Tool::Rectangle, kFilled);
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {300, 250});
    const QImage drawn = exported();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    auto *input = cornerRadiusInput();

    // 输入数值时，delete 删的是数字，回车和 Esc 结束输入，不会删掉标注或结束截图。
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Enter, Qt::Key_Escape}) {
        QTest::mouseClick(input, Qt::LeftButton);
        QTest::keyClicks(input, "15");
        QTest::keyClick(input, Qt::Key_Backspace);
        QCOMPARE(input->text(), "1");
        QTest::keyClick(input, Qt::Key_Backspace);
        // 删空的时候还是原来的数值，结束输入后显示出来。
        QCOMPARE(input->text(), "");
        QTest::keyClick(input, key);
        QVERIFY(!input->hasFocus());
        QCOMPARE(input->text(), "1");
        QCOMPARE(finished.count(), 0);
    }
    QVERIFY(exported() != blank);

    // 点截图也会结束输入，之后 delete 删的是标注。
    QTest::mouseClick(input, Qt::LeftButton);
    QTest::keyClicks(input, "0");
    QCOMPARE(exported(), drawn);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {250, 170});
    QVERIFY(!input->hasFocus());
    QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);

    // 输入到一半收起工具，按键也回到截图窗口。
    QTest::mouseClick(input, Qt::LeftButton);
    QVERIFY(input->hasFocus());
    closeTool();
    QVERIFY(!input->hasFocus());
    QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : m_overlay, Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

void ShapeTest::cornerRadiusCanBeDragged()
{
    openShape(Tool::Rectangle, kOutlined);
    const auto typed = [&](const QString &radius) {
        QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
        QTest::keyClicks(cornerRadiusInput(), radius);
        QTest::keyClick(cornerRadiusInput(), Qt::Key_Return);
    };
    typed("25");
    const QImage rounded = drawnOnce({200, 150, 200, 100});
    typed("0");
    drag(m_overlay, {200, 150}, {400, 250});

    // 四角内侧各有一个手柄，拖哪一个都同时改四个圆角，输入框里的数值跟着变。
    const std::array corners{QPoint(200, 150), QPoint(400, 150), QPoint(200, 250), QPoint(400, 250)};
    const auto inside = [](const QPoint &corner, int distance) {
        return corner + QPoint(corner.x() < 300 ? distance : -distance, corner.y() < 200 ? distance : -distance);
    };
    for (const QPoint &corner : corners) {
        hover(m_overlay, inside(corner, 12));
        QCOMPARE(m_overlay->cursor().shape(), Qt::PointingHandCursor);
        QVERIFY(repaintsEverythingChangedBy([&] { drag(m_overlay, inside(corner, 12), inside(corner, 31)); }));
        QCOMPARE(cornerRadiusInput()->text(), "25");
        QCOMPARE(exported(), rounded);
        // 往外拖最小是 0。
        drag(m_overlay, inside(corner, 31), corner - QPoint(10, 10));
        drag(m_overlay, inside(corner, 12), inside(corner, 5));
        QCOMPARE(cornerRadiusInput()->text(), "0");
    }

    // 拖到短边的一半为止。这时上下两个手柄重合，往哪个角拖都能改小。
    for (const QPoint &corner : {corners[0], corners[2]}) {
        drag(m_overlay, inside(corner, 12), inside(corner, 90));
        QCOMPARE(cornerRadiusInput()->text(), "50");
        drag(m_overlay, inside(corner, 50), inside(corner, 31));
        QCOMPARE(exported(), rounded);
        drag(m_overlay, inside(corner, 31), inside(corner, 12));
    }

    // 旋转后手柄还在四角内侧。
    drag(m_overlay, {410, 260}, {240, 310});
    drag(m_overlay, {262, 288}, {281, 269});
    QCOMPARE(cornerRadiusInput()->text(), "25");
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 没有选工具时也能拖。
    typed("0");
    drag(m_overlay, {200, 150}, {400, 250});
    closeTool();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {330, 150});
    drag(m_overlay, inside(corners[0], 12), inside(corners[0], 31));
    QCOMPARE(exported(), rounded);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 矩形太扁时放不下这些手柄，里面留给新的标注。
    openShape(Tool::Rectangle, kOutlined);
    drag(m_overlay, {200, 150}, {400, 180});
    hover(m_overlay, {212, 162});
    QCOMPARE(m_overlay->cursor().shape(), Qt::CrossCursor);
}

void ShapeTest::cornerRadiusIsSaved()
{
    openShape(Tool::Rectangle, kFilled);
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "18");
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QCOMPARE(cornerRadiusInput()->text(), "18");
    QVERIFY(!QSettings().contains("annotation/ellipse/cornerRadius"));

    // 点选另一个矩形时，换成它的圆角。
    drag(m_overlay, {200, 150}, {300, 250});
    drag(m_overlay, {400, 150}, {500, 250});
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "6");
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {250, 200});
    QCOMPARE(cornerRadiusInput()->text(), "18");

    // 设置文件里的数值超出范围时取最近的边界值。
    for (const auto &[saved, expected] : {std::pair(-5, "0"), std::pair(100000, "999")}) {
        QSettings settings;
        settings.setValue("annotation/rectangle/cornerRadius", saved);
        settings.sync();
        openWithSelection();
        QVERIFY(openTool(toolSpec(Tool::Rectangle)));
        QCOMPARE(cornerRadiusInput()->text(), expected);
    }
}

void ShapeTest::spotlightDimsTheRest_data()
{
    QTest::addColumn<int>("variant");
    QTest::newRow("矩形") << 0;
    QTest::newRow("圆形") << 1;
}

void ShapeTest::spotlightDimsTheRest()
{
    QFETCH(int, variant);
    // 每个像素的颜色都不同，亮的地方要和原来的画面完全一样。
    open({gradientFrame()});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    const QImage original = exported();
    const QImage screen = shown();

    // 打开工具时没有遮罩。按下鼠标开始画，整个选区盖上遮罩，选区外不变。
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    variantButtons()[variant]->click();
    const int dimming = dimmingSlider()->value();
    QCOMPARE(dimming, 35);
    QCOMPARE(exported(), original);
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150}); }));
    const auto isDimmed = [&](const QImage &image, const QPoint &pixel) {
        const QColor from = original.pixelColor(pixel);
        const auto darker = [&](int channel) { return channel * (100 - dimming) / 100; };
        return sameColor(image.pixelColor(pixel),
                         QColor(darker(from.red()), darker(from.green()), darker(from.blue())));
    };
    const QImage dark = exported();
    for (const QPoint &pixel : {QPoint(0, 0), QPoint(500, 300), QPoint(999, 599)})
        QVERIFY(isDimmed(dark, pixel));
    const QRect outside(QPoint(0, 0), QSize(kScreenSize.width(), kSelection.y() - 30) * kScale);
    QCOMPARE(shown().copy(outside), screen.copy(outside));

    // 画出来的地方没有遮罩，其余地方不变。画的过程中就是这样。
    QTest::mouseEvent(QTest::MouseMove, m_overlay, Qt::NoButton, {}, {400, 250});
    const QImage drawing = exported();
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 250});
    const QImage lit = exported();
    QCOMPARE(lit, drawing);
    const QRect spotlight((QPoint(200, 150) - kSelection.topLeft()) * kScale, QSize(200, 100) * kScale);
    const QRect middle = spotlight.adjusted(80, 50, -80, -50);
    QCOMPARE(lit.copy(middle), original.copy(middle));
    QRect changed;
    for (const QPoint &pixel : changedPixels(dark, lit))
        changed |= QRect(pixel, QSize(1, 1));
    // 圆弧顶点处只露出极少的一点，颜色本来就暗时看不出变化。
    QVERIFY(spotlight.contains(changed));
    QVERIFY(changed.contains(spotlight.adjusted(2, 2, -2, -2)));
    // 矩形的角是圆的，圆形的角离得更远。
    QVERIFY(isDimmed(lit, spotlight.topLeft() + QPoint(4, 4)));
    const QPoint insideCorner = spotlight.topLeft() + QPoint(16, 16);
    QCOMPARE(isDimmed(lit, insideCorner), variant == 1);
    QCOMPARE(lit.pixel(insideCorner) == original.pixel(insideCorner), variant == 0);

    // 屏幕上看到的和导出的一样。骨架和手柄显示在边上，这里只比较中间和远处。
    const QPoint offset = kSelection.topLeft() * kScale;
    const QRect far(QPoint(700, 300), QSize(200, 200));
    for (const QRect &area : {middle, far})
        QVERIFY(changedPixels(shown().copy(area.translated(offset)), lit.copy(area)).isEmpty());
}

void ShapeTest::spotlightsShareOneMask()
{
    const QImage original = exported();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    // 后画的聚光灯不会让前一个变暗，重叠的地方也是亮的。
    drag(m_overlay, {200, 150}, {350, 250});
    drag(m_overlay, {400, 280}, {300, 200});
    const QImage both = exported();
    const auto pixelAt = [](const QPoint &pos) { return (pos - kSelection.topLeft()) * kScale; };
    for (const QPoint &pos : {QPoint(230, 180), QPoint(325, 225), QPoint(380, 265)})
        QCOMPARE(both.pixel(pixelAt(pos)), original.pixel(pixelAt(pos)));
    QVERIFY(both.pixel(pixelAt({150, 100})) != original.pixel(pixelAt({150, 100})));

    // 改深浅时所有聚光灯四周一起变，再点选另一个，深浅也不变。
    dimmingSlider()->setValue(80);
    const QImage darker = exported();
    QVERIFY(darker.pixelColor(pixelAt({150, 100})).red() < both.pixelColor(pixelAt({150, 100})).red());
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {230, 180});
    QCOMPARE(dimmingSlider()->value(), 80);
    QCOMPARE(exported(), darker);
    // 点选中的是第一个，删掉后第二个还在。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported().pixel(pixelAt({230, 180})), darker.pixel(pixelAt({150, 100})));
    QCOMPARE(exported().pixel(pixelAt({380, 265})), original.pixel(pixelAt({380, 265})));
}

void ShapeTest::maskDepthCanBeChanged()
{
    const QImage original = exported();
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    drag(m_overlay, {200, 150}, {400, 250});
    // 聚光灯没有粗细、颜色和圆角。
    QVERIFY(dimmingSlider()->isVisible());
    QVERIFY(!propertyBar()->findChild<QSlider *>()->isVisible());
    QVERIFY(!propertyBar()->findChild<ui::ColorControl *>()->isVisible());
    QVERIFY(!cornerRadiusInput()->isVisible());

    // 0 是没有遮罩，100 是全黑。
    QVERIFY(repaintsEverythingChangedBy([&] { dimmingSlider()->setValue(0); }));
    QCOMPARE(exported(), original);
    QVERIFY(repaintsEverythingChangedBy([&] { dimmingSlider()->setValue(100); }));
    QCOMPARE(exported().pixelColor(10, 10), QColor(Qt::black));
    QCOMPARE(exported().pixelColor(400, 240), QColor(Qt::white));

    // 滚轮向上变深，向下变浅，到头为止。
    const auto scroll = [&](int steps) {
        QTest::wheelEvent(m_overlay->windowHandle(), QPoint(150, 100), {0, steps * QWheelEvent::DefaultDeltasPerStep});
    };
    scroll(1);
    QCOMPARE(dimmingSlider()->value(), 100);
    scroll(-2);
    QCOMPARE(dimmingSlider()->value(), 90);
    scroll(1);
    QCOMPARE(dimmingSlider()->value(), 95);
    QVERIFY(std::ranges::any_of(propertyBar()->findChildren<QLabel *>(),
                                [](const QLabel *label) { return label->text() == "95"; }));
    // 有的鼠标一格分几次发送，凑满一格才改变一次。
    for (const int expected : {95, 90}) {
        QTest::wheelEvent(m_overlay->windowHandle(), QPoint(150, 100), {0, -QWheelEvent::DefaultDeltasPerStep / 2});
        QCOMPARE(dimmingSlider()->value(), expected);
    }
    scroll(-50);
    QCOMPARE(dimmingSlider()->value(), 0);
    QCOMPARE(exported(), original);

    // 换到别的工具，二级菜单换回原来的控件，滚轮调的是粗细。
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    QVERIFY(!dimmingSlider()->isVisible());
    QVERIFY(propertyBar()->findChild<ui::ColorControl *>()->isVisible());
    const int width = propertyBar()->findChild<QSlider *>()->value();
    scroll(1);
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), width + 1);
    QCOMPARE(exported(), original);
}

void ShapeTest::maskComesAndGoesWithSpotlights()
{
    const QImage original = exported();
    const ToolSpec &spec = toolSpec(Tool::Spotlight);
    QVERIFY(openTool(spec));
    // 只点一下没有画出聚光灯，松开后遮罩消失。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {300, 200});
    QVERIFY(exported() != original);
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {300, 200}); }));
    QCOMPARE(exported(), original);

    // 画了聚光灯，收起工具后遮罩还在。
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage lit = exported();
    closeTool();
    QCOMPARE(exported(), lit);
    // 没有选工具时点边缘选中它。删掉最后一个聚光灯，遮罩也没有了。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::keyClick(m_overlay, Qt::Key_Backspace); }));
    QCOMPARE(exported(), original);
}

void ShapeTest::insideOfSpotlightCanBeDrawnOn()
{
    const ToolSpec &spec = toolSpec(Tool::Spotlight);
    const ToolSpec &line = toolSpec(Tool::Line);
    const auto pixelAt = [](const QPoint &pos) { return (pos - kSelection.topLeft()) * kScale; };
    // 先画一条从暗处伸进亮处的直线，再画聚光灯。直线在遮罩上面，颜色不变。
    QVERIFY(openTool(line));
    drag(m_overlay, {150, 200}, {250, 200});
    const QRgb lineColor = exported().pixel(pixelAt({160, 200}));
    QVERIFY(openTool(spec));
    drag(m_overlay, {200, 150}, {400, 250});
    QCOMPARE(exported().pixel(pixelAt({160, 200})), lineColor);
    QCOMPARE(exported().pixel(pixelAt({240, 200})), lineColor);

    // 用聚光灯工具时，亮的地方都能拖动它。
    const QImage lit = exported();
    hover(m_overlay, {330, 220});
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);
    drag(m_overlay, {330, 220}, {350, 230});
    QVERIFY(exported() != lit);
    drag(m_overlay, {350, 230}, {330, 220});
    QCOMPARE(exported(), lit);

    // 用别的工具时，在亮的地方画标注，聚光灯不动。
    QVERIFY(openTool(line));
    drag(m_overlay, {300, 220}, {360, 220});
    QCOMPARE(exported().pixel(pixelAt({330, 220})), lineColor);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), lit);

    // 直线和聚光灯的边缘交叉的地方，点中的是上面的直线，不管先画的是哪个。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {200, 200});
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QVERIFY(exported().pixel(pixelAt({160, 200})) != lineColor);
    QCOMPARE(exported().pixelColor(pixelAt({240, 200})), QColor(Qt::white));

    // 点聚光灯的边缘选中它，工具换成聚光灯。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 150});
    QVERIFY(dimmingSlider()->isVisible());
}

void ShapeTest::maskDepthIsSaved()
{
    const auto openedDepth = [&] {
        openWithSelection();
        return openTool(toolSpec(Tool::Spotlight)) ? dimmingSlider()->value() : -1;
    };
    QVERIFY(openTool(toolSpec(Tool::Spotlight)));
    dimmingSlider()->setValue(70);
    QCOMPARE(openedDepth(), 70);
    // 设置文件里的数值超出范围时取最近的边界值。
    for (const auto &[saved, expected] : {std::pair(-5, 0), std::pair(250, 100)}) {
        QSettings settings;
        settings.setValue("annotation/spotlight/dimming", saved);
        settings.sync();
        QCOMPARE(openedDepth(), expected);
    }
}

// 滑杆左边填充的部分是系统的强调色，不能调时是灰色。
void ShapeTest::sliderIsFilledWithAccentColor()
{
    for (const ToolSpec &spec : toolSpecs()) {
        QVERIFY(openTool(spec));
        for (qsizetype i = 0; i < spec.variants.size(); ++i) {
            if (spec.variants.size() > 1)
                QTest::mouseClick(variantButtons()[i], Qt::LeftButton);
            for (QSlider *slider : propertyBar()->findChildren<QSlider *>()) {
                if (!slider->isVisible())
                    continue;
                slider->setValue(slider->maximum());
                const QColor filled = slider->grab().toImage().pixelColor(10, slider->height() / 2);
                const bool isAccent = sameColor(filled, slider->palette().color(QPalette::Accent));
                QVERIFY2(isAccent == slider->isEnabled(),
                         qPrintable(spec.name + spec.variants[i].name + "：" + filled.name()));
            }
        }
    }
}

void ShapeTest::arrowKeysFineTuneSlider_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<int>("wheelStep");
    QTest::newRow("粗细") << Tool::Line << 1;
    QTest::newRow("遮罩") << Tool::Spotlight << 5;
}

void ShapeTest::arrowKeysFineTuneSlider()
{
    QFETCH(Tool, tool);
    QFETCH(int, wheelStep);
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(tool)));
    drag(m_overlay, {200, 150}, {400, 250});
    QSlider *slider = tool == Tool::Spotlight ? dimmingSlider() : propertyBar()->findChild<QSlider *>();
    slider->setValue(20);
    // 按键发给窗口，由窗口交给当前接收按键的控件。
    const auto press = [this](Qt::Key key) { QTest::keyClick(m_overlay->windowHandle(), key); };

    // 没有动过滑杆时，方向键不改变数值。
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), 20);

    // 用鼠标拖过滑杆，之后上和右加 1，下和左减 1，选中的标注跟着变。
    drag(slider, {slider->width() / 4, slider->height() / 2}, {slider->width() / 2, slider->height() / 2});
    const int dragged = slider->value();
    const QImage before = exported();
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), dragged + 1);
    QVERIFY(exported() != before);
    press(Qt::Key_Right);
    QCOMPARE(slider->value(), dragged + 2);
    press(Qt::Key_Down);
    QCOMPARE(slider->value(), dragged + 1);
    press(Qt::Key_Left);
    QCOMPARE(slider->value(), dragged);
    QCOMPARE(exported(), before);

    // 点一下截图，方向键就不再调整。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {150, 100});
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), dragged);

    // 用滚轮调过以后也一样可以微调。
    QTest::wheelEvent(m_overlay->windowHandle(), QPoint(150, 100), {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(slider->value(), dragged + wheelStep);
    press(Qt::Key_Down);
    QCOMPARE(slider->value(), dragged + wheelStep - 1);

    // 收起工具后方向键不再调整。
    closeTool();
    press(Qt::Key_Up);
    QCOMPARE(slider->value(), dragged + wheelStep - 1);

    // 调过滑杆以后，delete 仍然删除选中的标注，Esc 仍然退出截图。
    QVERIFY(openTool(toolSpec(tool)));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, tool == Tool::Spotlight ? QPoint(300, 150) : QPoint(300, 200));
    drag(slider, {slider->width() / 2, slider->height() / 2}, {slider->width() / 4, slider->height() / 2});
    QVERIFY(exported() != blank);
    press(Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    press(Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

static const bool registered = registerTest<ShapeTest>();

#include "ShapeTest.moc"
