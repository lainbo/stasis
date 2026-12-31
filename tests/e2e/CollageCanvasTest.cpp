#include "support/Fixture.h"

#include "collage/Canvas.h"
#include "collage/Document.h"
#include "platform/Windowing.h"
#include "ui/Colors.h"

#include <QApplication>
#include <QLabel>
#include <QScrollBar>
#include <QSignalSpy>
#include <QWheelEvent>

using collage::Arrangement;

namespace {

const QColor kRed(200, 40, 40);
const QColor kGreen(40, 160, 80);
const QColor kYellow(240, 200, 60);

QImage solid(const QSize &size, const QColor &color)
{
    QImage image(size, QImage::Format_RGB32);
    image.setColorSpace(QColorSpace::SRgb);
    image.fill(color);
    return image;
}

// 每个像素的颜色说明它在第几行、第几列，列数超过 256 时从 0 重新开始。
QImage numbered(const QSize &size)
{
    QImage image = solid(size, Qt::black);
    for (int y = 0; y < size.height(); ++y) {
        for (int x = 0; x < size.width(); ++x)
            image.setPixel(x, y, qRgb(x % 256, y % 256, y / 256));
    }
    return image;
}

QPoint numberAt(const QImage &image, const QPoint &pos)
{
    const QRgb pixel = image.pixel(pos);
    return {qRed(pixel), qGreen(pixel) + 256 * qBlue(pixel)};
}

// 盖住全部 pixels 的范围。
QRect boundsOf(const QList<QPoint> &pixels)
{
    QRect bounds;
    for (const QPoint &pixel : pixels)
        bounds |= QRect(pixel, QSize(1, 1));
    return bounds;
}

// 只有画布的窗口，600×500。
struct CanvasWindow {
    collage::Document document;
    collage::Canvas canvas{&document, nullptr};
    QWidget *view = canvas.viewport();

    explicit CanvasWindow(const QList<QImage> &images, Arrangement arrangement = Arrangement::Vertical)
    {
        document.change([&](collage::Collage &collage) {
            collage.add(images);
            collage.setArrangement(arrangement);
        });
        canvas.resize(600, 500);
        platform::showInFront(&canvas);
        QVERIFY(QTest::qWaitForWindowExposed(&canvas));
    }

    // 看到的画面，坐标是物理像素。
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
    // 点画布外面，取消选中。选中的外框会盖住旁边的图片。
    void deselect() const { click({5, 5}); }
    // 按着左键移动。
    void move(const QPoint &pos) const
    {
        QMouseEvent event(QEvent::MouseMove, pos, view->mapToGlobal(pos), Qt::NoButton, Qt::LeftButton, {});
        QApplication::sendEvent(view, &event);
    }
    // 按住 from 拖到 to，不松手。
    void hold(const QPoint &from, const QPoint &to) const
    {
        press(from);
        move((from + to) / 2);
        move(to);
    }
    void wheel(const QPoint &pos, int steps, Qt::KeyboardModifiers modifiers = {}) const
    {
        QWheelEvent event(pos, view->mapToGlobal(pos), {}, {0, steps * QWheelEvent::DefaultDeltasPerStep}, Qt::NoButton,
                          modifiers, Qt::NoScrollPhase, false);
        QApplication::sendEvent(view, &event);
    }
    void pinch(const QPoint &pos, qreal value) const
    {
        for (const auto &[type, amount] :
             {std::pair(Qt::BeginNativeGesture, 0.0), std::pair(Qt::ZoomNativeGesture, value),
              std::pair(Qt::EndNativeGesture, 0.0)})
            QWindowSystemInterface::handleGestureEventWithRealValue(canvas.windowHandle(), 0,
                                                                    QPointingDevice::primaryPointingDevice(), type,
                                                                    amount, pos, view->mapToGlobal(pos));
        QCoreApplication::processEvents();
    }
    // 拖动缝隙时显示的数值，没有显示时为空。
    QString gapText() const
    {
        const auto *label = view->findChild<QLabel *>("gap");
        return label->isVisible() ? label->text() : QString();
    }
    QSize canvasSize() const { return document.collage().layOut().canvas; }
};

} // namespace

// 拼图窗口的画布：显示、缩放、换顺序和调缝隙。
class CollageCanvasTest : public Fixture {
    Q_OBJECT

private slots:
    void emptyCanvasTellsHowToAddImages();
    void wholeCollageFitsWindow();
    void longCollageStaysReadable_data();
    void longCollageStaysReadable();
    void zoomChosenByUserStays();
    void zoomStepsStopAtLimits();
    void zoomKeepsPointUnderMouse();
    void wheelScrolls();
    void fullSizeMatchesExport_data();
    void fullSizeMatchesExport();
    void magnifiedPixelsAreSharp();
    void hugeImageIsShownToItsEnd_data();
    void hugeImageIsShownToItsEnd();
    void adjacentImagesHaveNoSeam();
    void shrunkImagesAreSmooth();
    void transparentBackgroundIsCheckered();
    void backgroundMatchesExport();
    void canvasEdgeIsVisible_data();
    void canvasEdgeIsVisible();
    void clickSelects();
    void draggingChangesOrder_data();
    void draggingChangesOrder();
    void reorderingKeepsGaps();
    void undoKeepsSelectedImage();
    void draggingBackChangesNothing();
    void scrollingWhileDraggingReachesFurther();
    void draggingToEdgeScrolls_data();
    void draggingToEdgeScrolls();
    void draggingAwayFromEdgeDoesNotScroll();
    void secondClickCanDrag();
    void gapCanBeDragged_data();
    void gapCanBeDragged();
    void gapColorFollowsAppearance();
    void gapIsLimited();
    void smallGapStaysWhenZoomedIn();
    void gapSnapsToSpacing();
    void gapSpansWiderImage();
    void gapTextStaysInWindow();
    void undoEndsDragging();
};

void CollageCanvasTest::emptyCanvasTellsHowToAddImages()
{
    CanvasWindow window({});
    const QImage shown = window.shown();
    const QColor backdrop = shown.pixelColor(0, 0);
    QList<int> contrasts;
    const auto isLine = [&](const QRect &half, const QString &text, double fontSize) {
        const QImage part = shown.copy(half);
        const QList<QPoint> pixels = changedPixels(solid(half.size(), backdrop), part);
        const QRect bounds = boundsOf(pixels);
        QFont font = window.canvas.font();
        font.setPointSizeF(font.pointSizeF() * fontSize);
        const QFontMetrics metrics(font);
        const QRect expected = metrics.tightBoundingRect(text).translated(300 - metrics.horizontalAdvance(text) / 2, 0);
        QVERIFY(std::abs(bounds.left() - expected.left()) <= 2);
        QVERIFY(std::abs(bounds.right() - expected.right()) <= 2);
        int darkest = 255;
        for (const QPoint &pixel : pixels)
            darkest = std::min(darkest, part.pixelColor(pixel).lightness());
        contrasts.append(backdrop.lightness() - darkest);
    };
    isLine({0, 0, 600, 250}, "把图片拖到这里", 1);
    isLine({0, 250, 600, 250}, nativeKeys("也可以按 Cmd+V 粘贴，或者点左边的“添加图片”"), 0.85);
    QCOMPARE(contrasts.size(), 2);
    // 第二行淡一些。
    QVERIFY(contrasts[1] > 60);
    QVERIFY(contrasts[0] > contrasts[1] + 30);

    window.document.change([](collage::Collage &collage) { collage.add({solid({500, 400}, kRed)}); });
    QCOMPARE(window.areaOf(kRed), QRect(50, 50, 500, 400));
}

void CollageCanvasTest::wholeCollageFitsWindow()
{
    CanvasWindow window({solid({1000, 1000}, kRed), solid({1000, 1000}, kGreen)});
    const auto isWhole = [&](const QSize &size) {
        const QRect red = window.areaOf(kRed);
        const QRect green = window.areaOf(kGreen);
        const QRect all = red | green;
        QCOMPARE(red.bottom() + 1, green.top());
        // 差一个像素是取整的误差。
        QVERIFY(std::abs(all.height() - 2 * all.width()) <= 2);
        QVERIFY((all.center() - QRect(QPoint(), size).center()).manhattanLength() <= 2);
        QVERIFY(std::abs(all.height() - (size.height() - 48)) <= 1);
        QVERIFY(!window.canvas.verticalScrollBar()->isVisible());
    };
    isWhole({600, 500});
    QSignalSpy changed(&window.canvas, &collage::Canvas::zoomChanged);
    window.canvas.resize(700, 900);
    isWhole({700, 900});
    QCOMPARE(changed.count(), 1);
    // 拼图变短以后也跟着变。小图不放大。
    window.document.change([](collage::Collage &collage) { collage.join(0, solid({80, 40}, kYellow)); });
    QCOMPARE(window.areaOf(kYellow), QRect(310, 430, 80, 40));
    QCOMPARE(window.canvas.zoom(), 1);
}

void CollageCanvasTest::longCollageStaysReadable_data()
{
    QTest::addColumn<Arrangement>("arrangement");
    QTest::addColumn<bool>("wide");
    QTest::newRow("纵向") << Arrangement::Vertical << false;
    QTest::newRow("横向") << Arrangement::Horizontal << true;
    QTest::newRow("自由，很高") << Arrangement::Free << false;
    QTest::newRow("自由，很宽") << Arrangement::Free << true;
}

// 很长的拼图不缩成一条细线，其余的部分滚动查看。
void CollageCanvasTest::longCollageStaysReadable()
{
    QFETCH(Arrangement, arrangement);
    QFETCH(bool, wide);
    QImage image = solid({400, 12000}, kRed);
    QPainter(&image).fillRect(0, 11900, 400, 100, kGreen);
    CanvasWindow window({wide ? image.transformed(QTransform().rotate(-90)) : image}, arrangement);
    const auto turned = [wide](const QRect &area) {
        return wide ? QRect(area.y(), area.x(), area.height(), area.width()) : area;
    };
    QCOMPARE(turned(window.areaOf(kRed)).width(), 160);
    QCOMPARE(turned(window.areaOf(kRed)).top(), 24);
    QVERIFY(window.areaOf(kGreen).isEmpty());
    QScrollBar *bar = wide ? window.canvas.horizontalScrollBar() : window.canvas.verticalScrollBar();
    QVERIFY(bar->isVisible());
    // 可以拖滚动条，也可以点它后面的空处翻页。
    const auto onBar = [wide](int along) { return wide ? QPoint(along, 6) : QPoint(6, along); };
    drag(bar, onBar(14), onBar(34));
    const int dragged = bar->value();
    QVERIFY(dragged > 0 && dragged < bar->maximum());
    QTest::mouseClick(bar, Qt::LeftButton, {}, onBar(std::max(bar->width(), bar->height()) - 3));
    QVERIFY(bar->value() > dragged);
    bar->setValue(bar->maximum());
    const int length = wide ? window.view->width() : window.view->height();
    QCOMPARE(turned(window.areaOf(kGreen)).bottom() + 1, length - 24);

    // 点“看全图”以后再长也全部显示，再加入图片也一样。
    window.canvas.zoomToFit();
    const auto isWhole = [&] {
        const QRect all = turned(window.areaOf(kRed) | window.areaOf(kGreen));
        return !bar->isVisible() && all.top() == 24 && std::abs(all.bottom() + 1 - (length - 24)) <= 1;
    };
    QTRY_VERIFY(isWhole());
    window.document.change([](collage::Collage &collage) { collage.add({collage.items().first().image}); });
    QTRY_VERIFY(isWhole());
}

void CollageCanvasTest::zoomChosenByUserStays()
{
    CanvasWindow window({solid({1000, 1000}, kRed)});
    const qreal fitting = window.canvas.zoom();
    QCOMPARE(fitting, 0.452);
    window.canvas.zoomIn();
    QCOMPARE(window.canvas.zoom(), 0.5);
    window.canvas.resize(900, 900);
    window.document.change([](collage::Collage &collage) { collage.add({solid({1000, 1000}, kGreen)}); });
    QCOMPARE(window.canvas.zoom(), 0.5);
    QCOMPARE(window.areaOf(kRed).size(), QSize(500, 500));
    window.canvas.zoomToFit();
    QCOMPARE(window.canvas.zoom(), 0.426);
    window.canvas.resize(600, 500);
    QCOMPARE(window.canvas.zoom(), 0.226);
}

void CollageCanvasTest::zoomStepsStopAtLimits()
{
    CanvasWindow window({numbered({60, 40})});
    QSignalSpy changed(&window.canvas, &collage::Canvas::zoomChanged);
    QList<qreal> zooms;
    for (int i = 0; i < 9; ++i) {
        window.canvas.zoomIn();
        zooms.append(window.canvas.zoom());
        // 正中的像素一直在正中。
        QVERIFY((numberAt(window.shown(), window.view->rect().center()) - QPoint(30, 20)).manhattanLength() <= 2);
    }
    QCOMPARE(zooms, QList<qreal>({1.5, 2, 3, 4, 8, 16, 32, 32, 32}));
    QCOMPARE(changed.count(), 7);
    zooms.clear();
    for (int i = 0; i < 15; ++i) {
        window.canvas.zoomOut();
        zooms.append(window.canvas.zoom());
    }
    QCOMPARE(zooms, QList<qreal>({16, 8, 4, 3, 2, 1.5, 1, 0.75, 0.5, 0.25, 0.1, 0.05, 0.02, 0.01, 0.01}));
    // 适合窗口的比例很接近常用比例时，直接跳到再下一个，否则看不出变化。
    window.canvas.setZoom(0.4999);
    window.canvas.zoomIn();
    QCOMPARE(window.canvas.zoom(), 0.75);
}

void CollageCanvasTest::zoomKeepsPointUnderMouse()
{
    CanvasWindow window({numbered({250, 1000})});
    window.canvas.setZoom(4);
    const QPoint mouse(180, 130);
    const QPoint number = numberAt(window.shown(), mouse);
    const auto isKept = [&] { return (numberAt(window.shown(), mouse) - number).manhattanLength() <= 1; };
    window.wheel(mouse, 2, Qt::ControlModifier);
    QCOMPARE(window.canvas.zoom(), 5.76);
    QVERIFY(isKept());
    window.pinch(mouse, 0.5);
    QCOMPARE(window.canvas.zoom(), 8.64);
    QVERIFY(isKept());
    window.pinch(mouse, -0.5);
    QCOMPARE(window.canvas.zoom(), 4.32);
    QVERIFY(isKept());
    window.wheel(mouse, -100, Qt::ControlModifier);
    QCOMPARE(window.canvas.zoom(), 0.01);
    window.pinch(mouse, 10000);
    QCOMPARE(window.canvas.zoom(), 32);
}

void CollageCanvasTest::wheelScrolls()
{
    CanvasWindow window({numbered({200, 3000})});
    window.canvas.setZoom(1);
    const QPoint mouse(300, 250);
    const QPoint number = numberAt(window.shown(), mouse);
    window.wheel(mouse, -1);
    const QPoint moved = numberAt(window.shown(), mouse) - number;
    QCOMPARE(moved.x(), 0);
    QVERIFY(moved.y() > 10);
    QCOMPARE(window.canvas.zoom(), 1);
    // 点一下画布，再按键也能滚动。
    window.press(mouse);
    window.release(mouse);
    QVERIFY(window.canvas.hasFocus());
    QTest::keyClick(&window.canvas, Qt::Key_PageDown);
    QVERIFY(numberAt(window.shown(), mouse).y() > number.y() + 300);
}

void CollageCanvasTest::fullSizeMatchesExport_data()
{
    QTest::addColumn<bool>("retina");
    QTest::addColumn<QSize>("fixed");
    QTest::addColumn<QSize>("expected");
    QTest::newRow("普通屏幕") << false << QSize() << QSize(429, 327);
    QTest::newRow("Retina 屏幕") << true << QSize() << QSize(429, 327);
    QTest::newRow("放大图片") << false << QSize(500, 440) << QSize(500, 440);
    QTest::newRow("Retina 屏幕，放大一点点") << true << QSize(430, 440) << QSize(430, 440);
}

// 100% 时屏幕上的每个物理像素都和导出的图片相同。
void CollageCanvasTest::fullSizeMatchesExport()
{
    QFETCH(bool, retina);
    QFETCH(QSize, fixed);
    QFETCH(QSize, expected);
    const SecondScreen second;
    CanvasWindow window({numbered({400, 150}), numbered({300, 100}), numbered({399, 51})});
    window.document.change([&](collage::Collage &collage) {
        const auto side = [](int length) { return length > 0 ? std::optional(length) : std::nullopt; };
        collage.setCanvas(side(fixed.width()), side(fixed.height()), {9, 5, 20, 14});
        collage.setGap(0, 7);
        collage.setBackground(kYellow);
    });
    window.canvas.setZoom(1);
    if (retina)
        window.canvas.move(SecondScreen::kLeft + 50, 50);
    QCOMPARE(window.canvas.devicePixelRatioF(), retina ? 2 : 1);
    QCOMPARE(window.canvas.zoom(), 1);
    const QImage shown = window.shown();
    const QImage exported = window.document.collage().render();
    QCOMPARE(exported.size(), expected);
    const QPoint corner((shown.width() - expected.width() + 1) / 2, (shown.height() - expected.height() + 1) / 2);
    QCOMPARE(difference(shown.copy(QRect(corner, expected)), exported), "");
}

void CollageCanvasTest::magnifiedPixelsAreSharp()
{
    CanvasWindow window({numbered({200, 150})});
    window.canvas.setZoom(8);
    const QImage shown = window.shown();
    const QPoint first = numberAt(shown, {0, 0});
    // 第一个像素可能只露出一部分。
    int left = 0;
    while (numberAt(shown, {left, 0}).x() == first.x())
        ++left;
    int top = 0;
    while (numberAt(shown, {0, top}).y() == first.y())
        ++top;
    QVERIFY(left <= 8 && top <= 8);
    for (int y = 0; y < shown.height(); ++y) {
        for (int x = 0; x < shown.width(); ++x)
            QCOMPARE(numberAt(shown, {x, y}), first + QPoint((x - left + 8) / 8, (y - top + 8) / 8));
    }
}

void CollageCanvasTest::hugeImageIsShownToItsEnd_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("缩小") << 0.9;
    QTest::newRow("原来的大小") << 1.0;
    QTest::newRow("放大到最大") << 32.0;
}

// 绘图引擎一次最多画 32767 像素高的图片，长截图可以比它长。
void CollageCanvasTest::hugeImageIsShownToItsEnd()
{
    QFETCH(qreal, zoom);
    CanvasWindow window({numbered({200, 40000})});
    window.canvas.setZoom(zoom);
    QScrollBar *bar = window.canvas.verticalScrollBar();
    bar->setValue(bar->maximum());
    const QPoint bottom(window.view->width() / 2, window.view->height() - 24 - 1);
    const QImage shown = window.shown();
    QVERIFY(numberAt(shown, bottom).y() >= (zoom < 1 ? 39997 : 39999));
    QCOMPARE(shown.pixelColor(bottom + QPoint(0, 5)), shown.pixelColor(bottom + QPoint(0, 20)));
}

void CollageCanvasTest::adjacentImagesHaveNoSeam()
{
    CanvasWindow window({solid({300, 177}, kRed), solid({300, 53}, kRed), solid({300, 90}, kRed)});
    window.document.change([](collage::Collage &collage) { collage.setBackground(kGreen); });
    for (const int width : {300, 301}) {
        window.document.change([&](collage::Collage &collage) { collage.setCanvas(width, {}, {}); });
        const QSize canvas = window.document.collage().layOut().canvas;
        for (const qreal zoom : {0.07, 0.1, 0.33, 0.5, 0.613, 0.75, 0.97, 1.0, 1.03, 1.25}) {
            window.canvas.setZoom(zoom);
            const QSize size = window.areaOf(kRed).size();
            QVERIFY(std::abs(size.width() - canvas.width() * zoom) <= 1);
            QVERIFY(std::abs(size.height() - canvas.height() * zoom) <= 1);
            QVERIFY2(window.areaOf(kGreen).isEmpty(), qPrintable(QString::number(zoom)));
        }
    }
}

// 缩小时和直接缩放到这么大的图片一样，不会再丢掉或重复几行。
void CollageCanvasTest::shrunkImagesAreSmooth()
{
    const QImage image = numbered({300, 90});
    CanvasWindow window({solid({300, 177}, kRed), image});
    for (const qreal zoom : {0.33, 0.5, 0.613, 0.75, 0.97}) {
        window.canvas.setZoom(zoom);
        const QRect red = window.areaOf(kRed);
        const QSize size(red.width(), qRound(267 * zoom) - red.height());
        const QImage part = window.shown().copy(QRect(red.bottomLeft() + QPoint(0, 1), size));
        QCOMPARE(difference(part, image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)), "");
    }
}

void CollageCanvasTest::transparentBackgroundIsCheckered()
{
    CanvasWindow window({solid({200, 100}, kRed)});
    window.document.change([](collage::Collage &collage) {
        collage.setBackground(Qt::transparent);
        collage.setCanvas({}, {}, {50, 50, 50, 50});
    });
    const QImage shown = window.shown();
    const QPoint corner(150, 150);
    for (const QPoint cell : {QPoint(0, 0), QPoint(1, 0), QPoint(0, 1), QPoint(1, 1), QPoint(5, 0)})
        QCOMPARE(shown.pixelColor(corner + cell * 8 + QPoint(4, 4)),
                 (cell.x() + cell.y()) % 2 ? Qt::white : Qt::lightGray);
    QCOMPARE(window.areaOf(kRed), QRect(200, 200, 200, 100));
}

// 广色域屏幕上的截图带有屏幕的色彩空间，背景色要换算，和导出的一样。
void CollageCanvasTest::backgroundMatchesExport()
{
    QImage image = solid({200, 100}, kGreen);
    image.setColorSpace(QColorSpace::DisplayP3);
    CanvasWindow window({image});
    window.document.change([](collage::Collage &collage) {
        collage.setBackground(kRed);
        collage.setCanvas({}, {}, {50, 50, 50, 50});
    });
    const QColor background = window.document.collage().render().pixelColor(0, 0);
    QVERIFY(background != kRed);
    QCOMPARE(window.areaOf(background), QRect(150, 150, 300, 200));
}

void CollageCanvasTest::canvasEdgeIsVisible_data()
{
    QTest::addColumn<Qt::ColorScheme>("scheme");
    QTest::addColumn<QColor>("background");
    QTest::newRow("浅色外观，白色背景") << Qt::ColorScheme::Light << QColor(Qt::white);
    QTest::newRow("深色外观，黑色背景") << Qt::ColorScheme::Dark << QColor(Qt::black);
}

void CollageCanvasTest::canvasEdgeIsVisible()
{
    QFETCH(Qt::ColorScheme, scheme);
    QFETCH(QColor, background);
    FakeAppearance::current->changeSystem(scheme);
    CanvasWindow window({solid({200, 100}, kRed)});
    window.document.change([&](collage::Collage &collage) {
        collage.setBackground(background);
        collage.setCanvas({}, {}, {50, 50, 50, 50});
    });
    const QImage shown = window.shown();
    const int outside = shown.pixelColor(0, 0).lightness();
    const int inside = shown.pixelColor(150, 250).lightness();
    const int edge = shown.pixelColor(149, 250).lightness();
    QCOMPARE(inside, background.lightness());
    QVERIFY(scheme == Qt::ColorScheme::Dark || outside < inside - 20);
    QVERIFY(std::abs(edge - inside) > 40);
    QVERIFY(std::abs(edge - outside) > 40);
}

void CollageCanvasTest::clickSelects()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen)});
    window.click({300, 300});
    QCOMPARE(window.document.selected(), 1);
    // 外框在图片的外面，不挡住图片。
    QCOMPARE(window.areaOf(kGreen), QRect(200, 250, 200, 100));
    QCOMPARE(window.areaOf(accentColor()), QRect(198, 248, 204, 104));
    window.click({300, 200});
    QCOMPARE(window.areaOf(accentColor()), QRect(198, 148, 204, 104));
    // 右键不改变选中的图片。
    QTest::mouseClick(window.view, Qt::RightButton, {}, {300, 300});
    QCOMPARE(window.document.selected(), 0);
    // 点在图片外面取消选中。
    window.click({100, 200});
    QCOMPARE(window.document.selected(), -1);
    QVERIFY(window.areaOf(accentColor()).isEmpty());

    // 缩得很小，两张图片中间的缝隙旁边也点得到图片。
    window.canvas.setZoom(0.08);
    window.click(window.areaOf(kGreen).center());
    QCOMPARE(window.document.selected(), 1);
}

void CollageCanvasTest::draggingChangesOrder_data()
{
    QTest::addColumn<bool>("horizontal");
    QTest::newRow("纵向") << false;
    QTest::newRow("横向") << true;
}

void CollageCanvasTest::draggingChangesOrder()
{
    QFETCH(bool, horizontal);
    // 横向的全部按对角线翻转。
    const auto at = [horizontal](int x, int y) { return horizontal ? QPoint(y, x) : QPoint(x, y); };
    const auto area = [&](int x, int y, int width, int height) {
        const QPoint size = at(width, height);
        return QRect(at(x, y), QSize(size.x(), size.y()));
    };
    const auto image = [&](int height, const QColor &color) { return solid(area(0, 0, 200, height).size(), color); };
    CanvasWindow window({image(100, kRed), image(60, kGreen), image(80, kYellow)},
                        horizontal ? Arrangement::Horizontal : Arrangement::Vertical);
    window.canvas.resize(at(600, 500).x(), at(600, 500).y());
    QCOMPARE(window.areaOf(kRed), area(200, 130, 200, 100));
    QCOMPARE(window.areaOf(kGreen), area(200, 230, 200, 60));
    QCOMPARE(window.areaOf(kYellow), area(200, 290, 200, 80));

    // 点一下时手抖了几个像素，不算拖动。
    window.hold(at(300, 180), at(303, 184));
    QCOMPARE(window.areaOf(kRed), area(200, 130, 200, 100));
    window.release(at(303, 184));

    // 鼠标还没有过第二张的正中，顺序不变，图片已经跟着鼠标走。
    window.hold(at(300, 180), at(330, 255));
    QVERIFY(window.areaOf(kGreen).contains(at(210, 285)));
    QVERIFY(!window.areaOf(kGreen).contains(at(210, 180)));
    const QColor behind = window.shown().pixelColor(0, 0);
    const auto isLifted = [&](const QPoint &pos) {
        const QColor color = window.shown().pixelColor(pos);
        return color != kRed && color.red() > behind.red() - 40 && color.green() < behind.green() - 60;
    };
    QVERIFY(!isLifted(at(425, 200)));
    QVERIFY(isLifted(at(425, 210)));
    QVERIFY(isLifted(at(425, 300)));
    // 过了以后马上让位，空位在第二张的下面。
    window.move(at(330, 265));
    QCOMPARE(window.areaOf(kGreen).topLeft(), at(200, 130));
    QCOMPARE(window.areaOf(accentColor()).topLeft(), at(198, 188));
    QCOMPARE(window.shown().pixelColor(at(210, 200)), Qt::white);
    QVERIFY(!isLifted(at(425, 210)));
    QVERIFY(isLifted(at(425, 220)));
    window.release(at(330, 265));

    // 选中的还是拖动的那张。
    QCOMPARE(window.document.selected(), 1);
    QCOMPARE(window.areaOf(accentColor()), area(198, 188, 204, 104));
    window.deselect();
    QCOMPARE(window.areaOf(kGreen), area(200, 130, 200, 60));
    QCOMPARE(window.areaOf(kRed), area(200, 190, 200, 100));
    QCOMPARE(window.areaOf(kYellow), area(200, 290, 200, 80));

    // 最后一张拖到最前面。
    window.hold(at(300, 330), at(300, 60));
    window.release(at(300, 60));
    window.deselect();
    QCOMPARE(window.areaOf(kYellow), area(200, 130, 200, 80));
    QCOMPARE(window.areaOf(kRed), area(200, 270, 200, 100));

    // 每次拖动是一步。
    window.document.undo();
    QCOMPARE(window.areaOf(kRed), area(200, 190, 200, 100));
    window.document.undo();
    QCOMPARE(window.areaOf(kRed), area(200, 130, 200, 100));
}

// 调好的缝隙留在原来的位置，换到这里的图片接着用。
void CollageCanvasTest::reorderingKeepsGaps()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen), solid({200, 100}, kYellow)});
    window.document.change([](collage::Collage &collage) { collage.setGap(0, 30); });
    QCOMPARE(window.areaOf(kGreen), QRect(200, 215, 200, 100));
    window.hold({300, 130}, {300, 290});
    window.release({300, 290});
    window.deselect();
    QCOMPARE(window.areaOf(kGreen), QRect(200, 85, 200, 100));
    QCOMPARE(window.areaOf(kRed), QRect(200, 215, 200, 100));
    QCOMPARE(window.areaOf(kYellow), QRect(200, 315, 200, 100));
    // 最后一张换到最前面。
    window.hold({300, 370}, {300, 90});
    window.release({300, 90});
    window.deselect();
    QCOMPARE(window.areaOf(kYellow), QRect(200, 85, 200, 100));
    QCOMPARE(window.areaOf(kGreen), QRect(200, 215, 200, 100));
    QCOMPARE(window.document.collage().ownGaps(), 1);
}

// 撤销以后按删除，删掉的不会是另一张。
void CollageCanvasTest::undoKeepsSelectedImage()
{
    CanvasWindow window({solid({200, 100}, kRed)});
    window.document.change([](collage::Collage &collage) { collage.add({solid({200, 100}, kGreen)}); });
    const auto outline = [&] { return window.areaOf(accentColor()); };
    window.hold({300, 200}, {300, 320});
    window.release({300, 320});
    QCOMPARE(outline(), QRect(198, 248, 204, 104));
    window.document.undo();
    QCOMPARE(window.areaOf(kRed), QRect(200, 150, 200, 100));
    QCOMPARE(outline(), QRect(198, 148, 204, 104));
    window.document.redo();
    QCOMPARE(outline(), QRect(198, 248, 204, 104));
    window.document.undo();
    // 选中的图片没有了。
    window.click({300, 300});
    window.document.undo();
    QCOMPARE(window.areaOf(kRed), QRect(200, 200, 200, 100));
    QVERIFY(outline().isEmpty());
}

void CollageCanvasTest::draggingBackChangesNothing()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen)});
    window.hold({300, 200}, {300, 320});
    QCOMPARE(window.areaOf(kGreen).topLeft(), QPoint(200, 150));
    window.move({300, 200});
    window.release({300, 200});
    window.deselect();
    QCOMPARE(window.areaOf(kRed), QRect(200, 150, 200, 100));
    // 缝隙也一样。
    window.hold({300, 250}, {300, 290});
    QCOMPARE(window.gapText(), "40 px");
    window.move({300, 250});
    window.release({300, 250});
    QCOMPARE(window.areaOf(kGreen), QRect(200, 250, 200, 100));
    // 撤销的是最开始的添加。
    window.document.undo();
    QVERIFY(window.document.collage().items().isEmpty());
}

// 拼图很长时，按住图片再滚动，可以放到原来看不见的地方。
void CollageCanvasTest::scrollingWhileDraggingReachesFurther()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 1500}, kGreen), solid({200, 100}, kYellow)});
    window.canvas.setZoom(1);
    window.canvas.verticalScrollBar()->setValue(0);
    window.hold({300, 70}, {300, 100});
    for (int i = 0; i < 100; ++i)
        window.wheel({300, 100}, -1);
    QCOMPARE(window.document.selected(), 1);
    window.move({300, 460});
    window.release({300, 460});
    window.deselect();
    // 现在是最后一张。
    QCOMPARE(window.areaOf(kRed).bottom() + 1, window.view->height() - 24);
    window.document.undo();
    window.canvas.verticalScrollBar()->setValue(0);
    QCOMPARE(window.areaOf(kRed).top(), 24);
}

void CollageCanvasTest::draggingToEdgeScrolls_data()
{
    draggingChangesOrder_data();
}

// 拖到窗口边缘停住，画布一直滚动，图片可以放到原来看不见的地方。
void CollageCanvasTest::draggingToEdgeScrolls()
{
    QFETCH(bool, horizontal);
    const auto at = [horizontal](int x, int y) { return horizontal ? QPoint(y, x) : QPoint(x, y); };
    const auto image = [&](int length, const QColor &color) {
        const QPoint size = at(700, length);
        return solid({size.x(), size.y()}, color);
    };
    CanvasWindow window({image(100, kRed), image(900, kGreen), image(100, kYellow)},
                        horizontal ? Arrangement::Horizontal : Arrangement::Vertical);
    window.canvas.resize(at(600, 500).x(), at(600, 500).y());
    window.canvas.setZoom(1);
    QScrollBar *along = horizontal ? window.canvas.horizontalScrollBar() : window.canvas.verticalScrollBar();
    QScrollBar *across = horizontal ? window.canvas.verticalScrollBar() : window.canvas.horizontalScrollBar();
    along->setValue(0);
    across->setValue(40);
    const auto length = [&] { return horizontal ? window.view->width() : window.view->height(); };

    // 靠近边缘时慢，越靠边越快。
    const auto scrolledIn = [&](int distance) {
        window.move(at(300, length() - distance));
        const int before = along->value();
        QTest::qWait(100);
        return along->value() - before;
    };
    window.press(at(300, 70));
    QCOMPARE(scrolledIn(100), 0);
    const int slow = scrolledIn(28);
    QVERIFY(slow > 0);
    QVERIFY(scrolledIn(2) > slow * 2);
    // 鼠标可以拖到窗口外面。
    window.move(at(300, length() + 50));
    QTRY_COMPARE(along->value(), along->maximum());
    window.release(at(300, length() + 50));
    QCOMPARE(window.document.selected(), 2);

    // 拖回最前面。
    window.hold(at(300, length() - 60), at(300, 5));
    QTRY_COMPARE(along->value(), 0);
    // 换顺序只看一个方向，另一个方向不动。
    window.move(at(5, 60));
    QTest::qWait(100);
    QCOMPARE(across->value(), 40);
    window.move(at(300, 5));
    window.release(at(300, 5));
    QCOMPARE(window.document.selected(), 0);
    // 松手以后不再滚动。
    along->setValue(100);
    QTest::qWait(100);
    QCOMPARE(along->value(), 100);
}

// 缝隙本来就在窗口边缘时，按住或者往里拖，画布不动。
void CollageCanvasTest::draggingAwayFromEdgeDoesNotScroll()
{
    CanvasWindow window({solid({200, 446}, kRed), solid({200, 900}, kGreen)});
    window.canvas.setZoom(1);
    QScrollBar *bar = window.canvas.verticalScrollBar();
    bar->setValue(0);
    // 交界处在 470，离窗口的下边 30。
    window.press({300, 470});
    for (const int y : {470, 472, 470, 460}) {
        window.move({300, y});
        const int before = bar->value();
        QTest::qWait(60);
        QCOMPARE(bar->value() > before, y == 472);
    }
    window.release({300, 460});
}

// 点两下后马上拖动。
void CollageCanvasTest::secondClickCanDrag()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen)});
    QTest::mouseClick(window.view, Qt::LeftButton, {}, {300, 200});
    QTest::mouseDClick(window.view, Qt::LeftButton, {}, {300, 200});
    window.move({300, 320});
    window.release({300, 320});
    QCOMPARE(window.areaOf(kGreen).topLeft(), QPoint(200, 150));
}

void CollageCanvasTest::gapCanBeDragged_data()
{
    draggingChangesOrder_data();
}

// 间距是 0 时也能从两张图片的交界处拖出缝隙。
void CollageCanvasTest::gapCanBeDragged()
{
    QFETCH(bool, horizontal);
    const auto at = [horizontal](int x, int y) { return horizontal ? QPoint(y, x) : QPoint(x, y); };
    const QPoint size = at(200, 100);
    const auto image = [&](const QColor &color) { return solid(QSize(size.x(), size.y()), color); };
    CanvasWindow window({image(kRed), image(kGreen), image(kYellow)},
                        horizontal ? Arrangement::Horizontal : Arrangement::Vertical);
    window.canvas.resize(at(600, 500).x(), at(600, 500).y());
    QCOMPARE(window.areaOf(kGreen).topLeft(), at(200, 200));

    // 鼠标移到交界处才出现手柄。
    hover(window.view, at(300, 215));
    QCOMPARE(window.view->cursor().shape(), Qt::ArrowCursor);
    QVERIFY(window.areaOf(accentColor()).isEmpty());
    hover(window.view, at(280, 203));
    QCOMPARE(window.view->cursor().shape(), horizontal ? Qt::SplitHCursor : Qt::SplitVCursor);
    QVERIFY(window.areaOf(accentColor()).contains(at(300, 200)));
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(window.view, &leave);
    QVERIFY(window.areaOf(accentColor()).isEmpty());

    window.hold(at(280, 203), at(280, 215));
    QCOMPARE(window.gapText(), "12 px");
    const auto *label = window.view->findChild<QLabel *>("gap");
    QVERIFY(QRect(at(300, 206) - QPoint(60, 60), QSize(120, 120)).intersects(label->geometry()));
    QCOMPARE(window.areaOf(kRed).topLeft(), at(200, 100));
    QCOMPARE(window.areaOf(kGreen).topLeft(), at(200, 212));
    QCOMPARE(window.areaOf(kYellow).topLeft(), at(200, 312));
    window.release(at(280, 215));
    QCOMPARE(window.gapText(), "");
    // 重新居中。只有这一处变了。
    QCOMPARE(window.areaOf(kRed).topLeft(), at(200, 94));
    QCOMPARE(window.areaOf(kGreen).topLeft(), at(200, 206));
    QCOMPARE(window.areaOf(kYellow).topLeft(), at(200, 306));
    QCOMPARE(window.document.selected(), -1);

    window.document.undo();
    QCOMPARE(window.areaOf(kGreen).topLeft(), at(200, 200));
    QVERIFY(window.document.canUndo());
}

// 窗口开着时换外观，手柄和旁边的数值也换成那种外观的强调色。
void CollageCanvasTest::gapColorFollowsAppearance()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen)});
    auto *label = window.view->findChild<QLabel *>("gap");
    for (const Qt::ColorScheme system : {Qt::ColorScheme::Light, Qt::ColorScheme::Dark, Qt::ColorScheme::Light}) {
        FakeAppearance::current->changeSystem(system);
        QCoreApplication::processEvents();
        window.hold({300, 250}, {300, 280});
        QCOMPARE(window.gapText(), "30 px");
        QCOMPARE(label->grab().toImage().pixelColor(label->width() / 2, 2), accentColor());
        QVERIFY(!window.areaOf(accentColor()).isEmpty());
        window.release({300, 280});
        window.document.undo();
    }
}

void CollageCanvasTest::gapIsLimited()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen)});
    window.canvas.setZoom(0.2);
    window.hold({300, 250}, {300, 490});
    QCOMPARE(window.gapText(), "1000 px");
    window.move({300, 20});
    QCOMPARE(window.gapText(), "0 px");
    window.release({300, 20});
}

// 吸附按屏幕上的距离算，放大以后可以留很小的缝。
void CollageCanvasTest::smallGapStaysWhenZoomedIn()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen)});
    const auto gapAt = [&](qreal zoom) {
        window.canvas.setZoom(zoom);
        window.hold({300, 250}, {300, 250 + qRound(8 * zoom)});
        const QString text = window.gapText();
        window.release({300, 250 + qRound(8 * zoom)});
        const int gap = window.canvasSize().height() - 200;
        window.document.undo();
        window.document.redo();
        return std::pair(text, gap);
    };
    QCOMPARE(gapAt(0.5), std::pair(QString("0 px"), 0));
    // 上一次没有留下缝隙，所以没有新的一步，撤销和重做的是添加图片。
    QCOMPARE(gapAt(4), std::pair(QString("8 px"), 8));
    window.document.undo();
    window.canvas.setSnapping(false);
    QCOMPARE(gapAt(0.5), std::pair(QString("8 px"), 8));
}

void CollageCanvasTest::gapSnapsToSpacing()
{
    CanvasWindow window({solid({200, 100}, kRed), solid({200, 100}, kGreen)});
    window.document.change([](collage::Collage &collage) { collage.setSpacing(20); });
    window.hold({300, 250}, {300, 255});
    QCOMPARE(window.gapText(), "20 px");
    window.move({300, 257});
    QCOMPARE(window.gapText(), "27 px");
    window.move({300, 235});
    QCOMPARE(window.gapText(), "0 px");
    window.move({300, 243});
    QCOMPARE(window.gapText(), "13 px");
    window.release({300, 243});
    QCOMPARE(window.document.collage().ownGaps(), 1);
    // 拖回统一的间距，之后又跟着它变。
    window.hold({300, 250}, {300, 256});
    QCOMPARE(window.gapText(), "20 px");
    window.release({300, 256});
    window.document.change([](collage::Collage &collage) { collage.setSpacing(50); });
    QCOMPARE(window.canvasSize(), QSize(200, 250));
}

// 图片不一样宽时，在宽的那张旁边也能拖动缝隙，不用对准窄的那张。
void CollageCanvasTest::gapSpansWiderImage()
{
    CanvasWindow window({solid({80, 100}, kRed), solid({200, 100}, kGreen)});
    window.click({350, 200});
    // 窄的图片右边空着，点那里不会选中它。
    QCOMPARE(window.document.selected(), -1);
    window.hold({390, 250}, {390, 280});
    QCOMPARE(window.gapText(), "30 px");
    QCOMPARE(window.areaOf(kRed), QRect(200, 150, 80, 100));
    window.release({390, 280});
    QCOMPARE(window.canvasSize(), QSize(200, 230));
}

void CollageCanvasTest::gapTextStaysInWindow()
{
    CanvasWindow window({solid({520, 300}, kRed), solid({200, 300}, kGreen)}, Arrangement::Horizontal);
    window.canvas.setZoom(1);
    window.canvas.horizontalScrollBar()->setValue(0);
    window.hold({544, 200}, {574, 200});
    QCOMPARE(window.gapText(), "30 px");
    QVERIFY(window.view->rect().contains(window.view->findChild<QLabel *>("gap")->geometry()));
    window.release({574, 200});
}

// 拖到一半时按了撤销，图片可能已经没有了。
void CollageCanvasTest::undoEndsDragging()
{
    CanvasWindow window({solid({200, 100}, kRed)});
    window.document.change([](collage::Collage &collage) { collage.add({solid({200, 100}, kGreen)}); });
    window.hold({300, 250}, {300, 280});
    QCOMPARE(window.gapText(), "30 px");
    window.document.undo();
    QCOMPARE(window.gapText(), "");
    window.document.undo();
    window.move({300, 290});
    window.release({300, 290});
    QCOMPARE(window.areaOf(kRed), QRect(200, 200, 200, 100));
    QVERIFY(window.areaOf(kGreen).isEmpty());
}

static const bool registered = registerTest<CollageCanvasTest>();

#include "CollageCanvasTest.moc"
