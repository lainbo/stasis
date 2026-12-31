#include "support/Fixture.h"

#include "collage/Canvas.h"
#include "collage/Document.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"

#include <QApplication>
#include <QMouseEvent>
#include <QScrollBar>

#include <ranges>

using collage::Arrangement;

namespace {

const QColor kRed(200, 40, 40);
const QColor kGreen(40, 160, 80);
// 固定尺寸的画布在窗口里的位置。
constexpr QRect kCanvas(100, 100, 400, 300);

QImage solid(const QSize &size, const QColor &color)
{
    QImage image(size, QImage::Format_RGB32);
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(color);
    return image;
}

// 只有画布的窗口，600×500。图片自由排列，第一张是红色，第二张是绿色。
struct FreeWindow {
    collage::Document document;
    collage::Canvas canvas{&document, nullptr};
    QWidget *view = canvas.viewport();

    explicit FreeWindow(const QList<QRect> &places, std::optional<int> width = kCanvas.width(),
                        std::optional<int> height = kCanvas.height())
    {
        document.change([&](collage::Collage &collage) {
            collage.setArrangement(Arrangement::Free);
            collage.setCanvas(width, height, {});
            for (int i = 0; i < places.size(); ++i) {
                collage.add({solid(places[i].size(), i == 0 ? kRed : kGreen)});
                collage.setPlace(i, places[i]);
            }
        });
        canvas.resize(600, 500);
        platform::showInFront(&canvas);
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    }

    QImage shown() const { return view->grab().toImage().convertToFormat(QImage::Format_RGB32); }
    // 画面里这种颜色的范围。
    QRect areaOf(const QColor &color) const
    {
        const QImage image = shown();
        QRect area;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixel(x, y) == color.rgb())
                    area |= QRect(x, y, 1, 1);
            }
        }
        return area;
    }
    void press(const QPoint &pos) const { QTest::mousePress(view, Qt::LeftButton, {}, pos); }
    void release(const QPoint &pos) const { QTest::mouseRelease(view, Qt::LeftButton, {}, pos); }
    void click(const QPoint &pos) const { QTest::mouseClick(view, Qt::LeftButton, {}, pos); }
    // 点画布外面，取消选中。
    void deselect() const { click({5, 5}); }
    // 按着左键移动。
    void move(const QPoint &pos, Qt::KeyboardModifiers modifiers = {}) const
    {
        QMouseEvent event(QEvent::MouseMove, pos, view->mapToGlobal(pos), Qt::NoButton, Qt::LeftButton, modifiers);
        QApplication::sendEvent(view, &event);
    }
    // 按住 from 拖到 to，不松手。
    void hold(const QPoint &from, const QPoint &to, Qt::KeyboardModifiers modifiers = {}) const
    {
        press(from);
        move((from + to) / 2, modifiers);
        move(to, modifiers);
    }
    // 图片在画布上的位置。
    QRect place(int index = 0) const { return document.collage().items()[index].place; }
    // 贯穿画布的竖直参考线的位置，从画布的左边算起，没有时为空。
    std::optional<int> guideX() const { return guide(shown(), kCanvas); }
    std::optional<int> guideY() const
    {
        const auto turned = [](const QRect &area) { return QRect(area.y(), area.x(), area.height(), area.width()); };
        return guide(shown().transformed(QTransform(0, 1, 1, 0, 0, 0)), turned(kCanvas));
    }

private:
    static std::optional<int> guide(const QImage &image, const QRect &canvas)
    {
        for (int x = canvas.left(); x <= canvas.right() + 1; ++x) {
            const auto isBlue = [&](int y) { return image.pixel(x, y) == accentColor().rgb(); };
            if (std::ranges::all_of(std::views::iota(canvas.top(), canvas.bottom() + 1), isBlue))
                return x - canvas.left();
        }
        return {};
    }
};

} // namespace

// 拼图的画布自由排列时：移动、改大小和吸附。
class CollageFreeTest : public Fixture {
    Q_OBJECT

private slots:
    void clickSelectsTopmost();
    void imageFollowsMouse_data();
    void imageFollowsMouse();
    void canvasFitsAgainAfterDragging();
    void imageSnapsToLines_data();
    void imageSnapsToLines();
    void imageSnapsToImagesWithoutFixedCanvas();
    void lonelyImageHasNothingToSnapTo();
    void snappingDependsOnZoom();
    void snappingCanBeTurnedOff();
    void cornerResizes_data();
    void cornerResizes();
    void smallestSizeIsLimited_data();
    void smallestSizeIsLimited();
    void resizingSnapsToLines_data();
    void resizingSnapsToLines();
    void shiftStretches();
    void stretchingSnapsBothEdges();
    void resizingKeepsShape_data();
    void resizingKeepsShape();
    void resizingCanvasKeepsShape();
    void partOutsideCanvasIsHidden();
    void draggingToEdgeScrolls();
};

void CollageFreeTest::clickSelectsTopmost()
{
    FreeWindow window({{50, 50, 200, 100}, {150, 100, 200, 100}});
    // 重叠的地方，后面的图片在上面。
    window.click({270, 220});
    QCOMPARE(window.document.selected(), 1);
    QCOMPARE(window.areaOf(kGreen), QRect(250, 200, 200, 100));
    window.click({180, 180});
    QCOMPARE(window.document.selected(), 0);
    // 外框和四角的手柄。
    QCOMPARE(window.areaOf(accentColor()), QRect(145, 145, 210, 110));
    QCOMPARE(window.shown().pixelColor(150, 150), Qt::white);
    window.click({120, 380});
    QCOMPARE(window.document.selected(), -1);
    QVERIFY(window.areaOf(accentColor()).isEmpty());
}

void CollageFreeTest::imageFollowsMouse_data()
{
    QTest::addColumn<qreal>("zoom");
    // 0 是适合窗口。
    QTest::newRow("适合窗口") << 0.0;
    QTest::newRow("缩小") << 0.37;
    QTest::newRow("放大") << 3.0;
}

// 画布没有固定尺寸时跟着图片变大变小，拖动时其他图片在屏幕上不动。
void CollageFreeTest::imageFollowsMouse()
{
    QFETCH(qreal, zoom);
    FreeWindow window({{0, 0, 100, 60}, {110, 70, 120, 80}}, {}, {});
    if (zoom > 0)
        window.canvas.setZoom(zoom);
    window.canvas.setSnapping(false);
    const qreal before = window.canvas.zoom();
    const QRect red = window.areaOf(kRed);
    const QRect green = window.areaOf(kGreen);
    // 从图片靠里的地方开始拖，不碰到手柄。
    const QPoint from = red.center() + QPoint(3, 2);
    window.press(from);
    // 不超过几个像素的移动可能是点一下时手抖。
    window.move(from + QPoint(3, 3));
    QCOMPARE(window.areaOf(kRed), red);
    for (const QPoint offset : {QPoint(-40, -30), QPoint(-80, -61), QPoint(-20, 5), QPoint(4, 3)}) {
        window.move(from + offset);
        QCOMPARE(window.canvas.zoom(), before);
        QCOMPARE(window.areaOf(kGreen), green);
        // 图片停在整个像素上，缩小或放大以后可能差一点。
        const QPoint difference = window.areaOf(kRed).bottomRight() - (red.bottomRight() + offset);
        QVERIFY(std::abs(difference.x()) <= std::max(1.0, before) && std::abs(difference.y()) <= std::max(1.0, before));
    }
    window.release(from + QPoint(4, 3));
}

void CollageFreeTest::canvasFitsAgainAfterDragging()
{
    FreeWindow window({{0, 0, 200, 100}, {200, 100, 200, 100}}, {}, {});
    window.canvas.setSnapping(false);
    QCOMPARE(window.areaOf(kRed), QRect(100, 150, 200, 100));
    window.hold({200, 200}, {200, 20});
    QCOMPARE(window.areaOf(kRed), QRect(100, 0, 200, 70));
    window.release({200, 20});
    // 现在是 400×380，重新居中。
    QCOMPARE(window.areaOf(kRed), QRect(100, 60, 200, 100));
    QCOMPARE(window.areaOf(kGreen), QRect(300, 340, 200, 100));
    // 整个拖动是一步。
    window.document.undo();
    QCOMPARE(window.areaOf(kRed), QRect(100, 150, 200, 100));
    window.document.redo();
    window.hold({200, 100}, {100, 100});
    window.move({200, 100});
    window.release({200, 100});
    // 拖回原处不算。
    window.document.undo();
    QCOMPARE(window.areaOf(kRed), QRect(100, 150, 200, 100));
}

void CollageFreeTest::imageSnapsToLines_data()
{
    QTest::addColumn<QPoint>("dropped");
    QTest::addColumn<QPoint>("snapped");
    QTest::addColumn<int>("guideX");
    QTest::addColumn<int>("guideY");
    // 红色的图片是 100×60，另一张在 (200, 100)，大小是 120×80。-1 是没有对齐。
    const auto x = [](const char *name, int dropped, int snapped, int guide) {
        QTest::newRow(name) << QPoint(dropped, 233) << QPoint(snapped, 233) << guide << -1;
    };
    x("左边对齐图片的右边", 323, 320, 320);
    x("正中对齐图片的正中", 213, 210, 260);
    x("左边对齐图片的四分之一", 227, 230, 230);
    x("右边对齐图片的四分之三", 192, 190, 290);
    x("右边对齐图片的左边", 97, 100, 200);
    x("正中对齐画布的正中", 154, 150, 200);
    x("右边对齐画布的四分之一", 5, 0, 100);
    x("右边对齐画布的右边", 296, 300, 400);
    x("离得远", 337, 337, -1);
    const auto y = [](const char *name, int dropped, int snapped, int guide) {
        QTest::newRow(name) << QPoint(337, dropped) << QPoint(337, snapped) << -1 << guide;
    };
    y("正中对齐图片的水平中线", 107, 110, 140);
    y("上边对齐图片的下边", 182, 180, 180);
    y("上边对齐画布的四分之一", 73, 75, 75);
    y("下边对齐画布的下边", 243, 240, 300);
    QTest::newRow("两个方向一起") << QPoint(323, 182) << QPoint(320, 180) << 320 << 180;
}

void CollageFreeTest::imageSnapsToLines()
{
    QFETCH(QPoint, dropped);
    QFETCH(QPoint, snapped);
    QFETCH(int, guideX);
    QFETCH(int, guideY);
    FreeWindow window({{20, 20, 100, 60}, {200, 100, 120, 80}});
    const QPoint from = kCanvas.topLeft() + QPoint(70, 45);
    const QPoint to = from + dropped - QPoint(20, 20);
    window.hold(from, to);
    QCOMPARE(window.guideX().value_or(-1), guideX);
    QCOMPARE(window.guideY().value_or(-1), guideY);
    window.release(to);
    window.deselect();
    QCOMPARE(window.areaOf(kRed), QRect(kCanvas.topLeft() + snapped, QSize(100, 60)) & kCanvas);
    QVERIFY(window.areaOf(accentColor()).isEmpty());
}

// 没有固定的方向上，用其他图片合起来的范围。
void CollageFreeTest::imageSnapsToImagesWithoutFixedCanvas()
{
    FreeWindow window({{0, 0, 100, 60}, {0, 100, 200, 50}, {240, 100, 160, 150}}, 400, {});
    const QRect red = window.areaOf(kRed);
    const auto isDropped = [&](const QPoint &offset, const QPoint &expected) {
        window.hold(red.center(), red.center() + offset);
        window.release(red.center() + offset);
        QCOMPARE(window.place().topLeft(), expected);
        window.document.undo();
    };
    // 其他图片合起来的高度是 100 到 250，正中是 175。
    isDropped({20, 142}, {20, 145});
    // 宽度固定，正中是 200。
    isDropped({153, 14}, {150, 14});
}

void CollageFreeTest::lonelyImageHasNothingToSnapTo()
{
    FreeWindow window({{30, 40, 200, 100}}, {}, {});
    const auto dragged = [&](bool snapping) {
        window.canvas.setSnapping(snapping);
        window.hold({300, 250}, {272, 212});
        const QImage image = window.shown();
        window.release({272, 212});
        window.document.undo();
        return image;
    };
    // 离原点只差两个像素，也不对齐。
    QCOMPARE(difference(dragged(true), dragged(false)), "");
}

// 同样差 10 个画布像素，缩小时吸住，放大以后不吸。
void CollageFreeTest::snappingDependsOnZoom()
{
    FreeWindow window({{0, 0, 100, 60}, {200, 0, 100, 60}}, {}, {});
    for (const auto &[zoom, expected] : {std::pair(0.5, 200), std::pair(4.0, 210)}) {
        window.canvas.setZoom(zoom);
        window.canvas.horizontalScrollBar()->setValue(0);
        const QPoint from = window.areaOf(kRed).center();
        window.hold(from, from + QPoint(qRound(210 * zoom), 0));
        window.release(from + QPoint(qRound(210 * zoom), 0));
        QCOMPARE(window.place().x(), expected);
        window.document.undo();
    }
}

void CollageFreeTest::snappingCanBeTurnedOff()
{
    FreeWindow window({{20, 20, 100, 60}, {200, 100, 120, 80}});
    window.canvas.setSnapping(false);
    // 正好对齐时也没有参考线。
    window.hold({170, 145}, {350, 225});
    QCOMPARE(window.place().topLeft(), QPoint(200, 100));
    QCOMPARE(window.guideX(), std::nullopt);
    QCOMPARE(window.guideY(), std::nullopt);
    window.move({352, 226});
    window.release({352, 226});
    QCOMPARE(window.place().topLeft(), QPoint(202, 101));
}

void CollageFreeTest::cornerResizes_data()
{
    QTest::addColumn<QPoint>("corner");
    QTest::addColumn<QPoint>("offset");
    QTest::addColumn<QRect>("expected");
    QTest::addColumn<Qt::CursorShape>("cursor");
    // 图片在 (100, 100)，大小是 200×100。
    QTest::newRow("右下角") << QPoint(300, 200) << QPoint(40, 5) << QRect(100, 100, 240, 120) << Qt::SizeFDiagCursor;
    QTest::newRow("左上角") << QPoint(100, 100) << QPoint(-5, -20) << QRect(60, 80, 240, 120) << Qt::SizeFDiagCursor;
    QTest::newRow("右上角") << QPoint(300, 100) << QPoint(-40, 20) << QRect(100, 120, 160, 80) << Qt::SizeBDiagCursor;
    QTest::newRow("左下角") << QPoint(100, 200) << QPoint(-40, 0) << QRect(60, 100, 240, 120) << Qt::SizeBDiagCursor;
}

// 对面的角不动，长宽比不变。
void CollageFreeTest::cornerResizes()
{
    QFETCH(QPoint, corner);
    QFETCH(QPoint, offset);
    QFETCH(QRect, expected);
    QFETCH(Qt::CursorShape, cursor);
    FreeWindow window({{100, 100, 200, 100}});
    window.canvas.setSnapping(false);
    // 稍微偏一点也点得到，图片不会跳到鼠标的位置。
    const QPoint from = kCanvas.topLeft() + corner + QPoint(2, -1);
    hover(window.view, from);
    QCOMPARE(window.view->cursor().shape(), Qt::ArrowCursor);
    window.click({300, 250});
    hover(window.view, from);
    QCOMPARE(window.view->cursor().shape(), cursor);
    window.hold(from, from + offset);
    window.release(from + offset);
    QCOMPARE(window.place(), expected);
    window.deselect();
    QCOMPARE(window.areaOf(kRed), expected.translated(kCanvas.topLeft()));
    window.document.undo();
    QCOMPARE(window.areaOf(kRed), QRect(200, 200, 200, 100));
}

void CollageFreeTest::smallestSizeIsLimited_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QSize>("smallest");
    QTest::newRow("短边最小 16") << QSize(200, 100) << QSize(32, 16);
    QTest::newRow("原来就很小") << QSize(60, 10) << QSize(60, 10);
}

void CollageFreeTest::smallestSizeIsLimited()
{
    QFETCH(QSize, size);
    QFETCH(QSize, smallest);
    // 吸附的线在对面的角的另一边时，也不能缩得更小或者翻过去。
    FreeWindow window({QRect({100, 100}, size), {90, 90, 5, 5}});
    const QRect red = window.areaOf(kRed);
    window.click(red.center());
    window.hold(red.bottomRight(), red.topLeft() - QPoint(50, 50));
    window.release(red.topLeft() - QPoint(50, 50));
    QCOMPARE(window.place(), QRect({100, 100}, smallest));
}

void CollageFreeTest::resizingSnapsToLines_data()
{
    QTest::addColumn<QPoint>("corner");
    QTest::addColumn<QPoint>("offset");
    QTest::addColumn<QRect>("expected");
    QTest::addColumn<int>("guideX");
    QTest::addColumn<int>("guideY");
    // 图片在 (20, 150)，大小是 100×50，另一张在 (250, 20)，大小是 100×50。
    QTest::newRow("右边") << QPoint(120, 200) << QPoint(127, 0) << QRect(20, 150, 230, 115) << 250 << -1;
    QTest::newRow("下边") << QPoint(120, 200) << QPoint(44, 0) << QRect(20, 150, 150, 75) << -1 << 225;
    QTest::newRow("左边") << QPoint(20, 200) << QPoint(-17, 0) << QRect(0, 150, 120, 60) << 0 << -1;
    QTest::newRow("上边") << QPoint(120, 150) << QPoint(0, -132) << QRect(20, 20, 360, 180) << -1 << 20;
    QTest::newRow("离得远") << QPoint(120, 200) << QPoint(68, 0) << QRect(20, 150, 168, 84) << -1 << -1;
}

void CollageFreeTest::resizingSnapsToLines()
{
    QFETCH(QPoint, corner);
    QFETCH(QPoint, offset);
    QFETCH(QRect, expected);
    QFETCH(int, guideX);
    QFETCH(int, guideY);
    FreeWindow window({{20, 150, 100, 50}, {250, 20, 100, 50}});
    window.click({170, 275});
    const QPoint from = kCanvas.topLeft() + corner;
    window.hold(from, from + offset);
    QCOMPARE(window.guideX().value_or(-1), guideX);
    QCOMPARE(window.guideY().value_or(-1), guideY);
    window.release(from + offset);
    QCOMPARE(window.guideX(), std::nullopt);
    QCOMPARE(window.guideY(), std::nullopt);
    QCOMPARE(window.place(), expected);
}

// 按住 Shift 时宽和高分开变，拖到一半按下或松开也马上换。
void CollageFreeTest::shiftStretches()
{
    FreeWindow window({{100, 100, 200, 100}});
    window.canvas.setSnapping(false);
    window.click({300, 250});
    window.hold({400, 300}, {370, 340}, Qt::ShiftModifier);
    QCOMPARE(window.place(), QRect(100, 100, 170, 140));
    QTest::keyRelease(&window.canvas, Qt::Key_Shift);
    QCOMPARE(window.place(), QRect(100, 100, 280, 140));
    QTest::keyPress(&window.canvas, Qt::Key_Shift);
    QCOMPARE(window.place(), QRect(100, 100, 170, 140));
    // 两条边都不能小于 16。
    window.move({0, 0}, Qt::ShiftModifier);
    QCOMPARE(window.place(), QRect(100, 100, 16, 16));
    window.move({370, 340}, Qt::ShiftModifier);
    window.release({370, 340});
    window.deselect();
    QCOMPARE(window.areaOf(kRed), QRect(200, 200, 170, 140));

    // 再不按 Shift 拖，保持拉伸以后的长宽比。
    window.click({300, 250});
    window.hold({200, 340}, {115, 340});
    window.release({115, 340});
    QCOMPARE(window.place(), QRect(15, 100, 255, 210));
    // 没有在拖动时，Shift 没有作用。
    QTest::keyClick(&window.canvas, Qt::Key_Shift);
    QCOMPARE(window.place(), QRect(15, 100, 255, 210));
}

// 按住 Shift 时，两条边各自对齐。
void CollageFreeTest::stretchingSnapsBothEdges()
{
    FreeWindow window({{20, 150, 100, 50}, {250, 20, 100, 50}});
    window.click({170, 275});
    window.hold({220, 300}, {347, 323}, Qt::ShiftModifier);
    QCOMPARE(window.guideX(), 250);
    QCOMPARE(window.guideY(), 225);
    QCOMPARE(window.place(), QRect(20, 150, 230, 75));
    window.release({347, 323});
}

void CollageFreeTest::resizingKeepsShape_data()
{
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QPoint>("dropped");
    QTest::addColumn<QSize>("smaller");
    QTest::newRow("缩到最小") << QSize(300, 110) << QPoint(130, 120) << QSize(44, 16);
    // 高度是 17.5，取整后宽和高的比例变了。
    QTest::newRow("取整") << QSize(300, 101) << QPoint(172, 122) << QSize(52, 18);
}

// 位置和大小都是整数，反复改大小也不会因为取整而变形。
void CollageFreeTest::resizingKeepsShape()
{
    QFETCH(QSize, size);
    QFETCH(QPoint, dropped);
    QFETCH(QSize, smaller);
    FreeWindow window({QRect({20, 20}, size)});
    window.canvas.setSnapping(false);
    window.click({200, 150});
    const auto corner = [&] {
        return kCanvas.topLeft() + QPoint(20, 20) + QPoint(window.place().width(), window.place().height());
    };
    window.hold(corner(), dropped);
    window.release(dropped);
    QCOMPARE(window.place(), QRect({20, 20}, smaller));
    window.hold(corner(), {420, 136});
    window.release({420, 136});
    QCOMPARE(window.place(), QRect({20, 20}, size));
}

// 固定的画布改小再改回来，图片也不变形。拉伸过的保持拉伸以后的样子。
void CollageFreeTest::resizingCanvasKeepsShape()
{
    FreeWindow window({{0, 0, 300, 101}, {0, 150, 300, 100}});
    window.document.change([](collage::Collage &collage) { collage.setPlace(1, {0, 150, 100, 100}); });
    for (const QSize size : {QSize(40, 30), QSize(400, 300)})
        window.document.change([&](collage::Collage &collage) { collage.setCanvas(size.width(), size.height(), {}); });
    QCOMPARE(window.place(), QRect(0, 0, 300, 101));
    QCOMPARE(window.place(1), QRect(0, 150, 100, 100));
}

// 固定了尺寸的画布不显示超出的部分，选中时还能从外框里拖回来。
void CollageFreeTest::partOutsideCanvasIsHidden()
{
    FreeWindow window({{100, 100, 200, 100}});
    window.canvas.setSnapping(false);
    window.hold({300, 250}, {110, 250});
    window.release({110, 250});
    QCOMPARE(window.areaOf(kRed), QRect(100, 200, 110, 100));
    // 外框画在画布外面。
    QVERIFY(window.areaOf(accentColor()).left() < 20);
    window.hold({60, 250}, {160, 250});
    window.release({160, 250});
    QCOMPARE(window.areaOf(kRed), QRect(110, 200, 200, 100));

    window.hold({200, 250}, {100, 250});
    window.release({100, 250});
    window.click({300, 380});
    QCOMPARE(window.document.selected(), -1);
    window.click({60, 250});
    QCOMPARE(window.document.selected(), -1);
}

// 两个方向都滚动，图片一直在鼠标下面。
void CollageFreeTest::draggingToEdgeScrolls()
{
    FreeWindow window({{0, 0, 200, 100}}, 1000, 800);
    window.canvas.setSnapping(false);
    window.canvas.setZoom(1);
    window.canvas.horizontalScrollBar()->setValue(0);
    window.canvas.verticalScrollBar()->setValue(0);
    window.hold({124, 74}, {595, 495});
    QTRY_COMPARE(window.canvas.horizontalScrollBar()->value(), window.canvas.horizontalScrollBar()->maximum());
    QTRY_COMPARE(window.canvas.verticalScrollBar()->value(), window.canvas.verticalScrollBar()->maximum());
    // 右下角的正中在鼠标的位置，超出画布的部分不显示。
    QCOMPARE(window.areaOf(kRed).topLeft(), QPoint(495, 445));
    window.release({595, 495});
    QCOMPARE(window.areaOf(kRed).topLeft(), QPoint(495, 445));
}

static const bool registered = registerTest<CollageFreeTest>();

#include "CollageFreeTest.moc"
