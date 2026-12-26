#include "support/Fixture.h"

#include <algorithm>
#include <array>
#include <cmath>

// 马赛克的条形码样式。
class BarcodeTest : public Fixture {
    Q_OBJECT

private slots:
    void barcodeBlendsIntoBackground_data();
    void barcodeBlendsIntoBackground();
    void barcodeFollowsBothSides();
    void barcodeStaysInsideField();
    void barcodeIgnoresOutsideOfSelection();
    void barcodeWithoutSurroundings();
    void barcodeIsRandom();
    void barcodeGrowsWithRectangle();
    void rotatedBarcodeHidesContent();
    void barcodeCannotBeBrushed();
    void barcodeHasSquareCorners();
    void smartMosaicUsesBarcode();

private:
    bool openBarcode();
};

// 条纹的颜色。
constexpr QRgb kDarkBar = qRgb(34, 34, 34);
constexpr QRgb kLightBar = qRgb(239, 239, 239);

bool BarcodeTest::openBarcode()
{
    if (!openTool(toolSpec(Tool::Mosaic)) || variantButtons().size() <= kBarcode)
        return false;
    variantButtons()[kBarcode]->click();
    return true;
}

// 在 frame 上写三行挨得很近的字。
platform::ScreenFrame withText(platform::ScreenFrame frame, const QColor &color)
{
    QPainter painter(&frame.image);
    QFont font(kInterfaceFont);
    font.setPixelSize(14);
    painter.setFont(font);
    painter.setPen(color);
    for (int i = 0; i < 3; ++i)
        painter.drawText(QPoint(150, 182 + i * 18), "Card number 6222 0212 3456 7894 expires 12/28 soon");
    return frame;
}

bool isClose(QRgb a, QRgb b, int tolerance)
{
    return std::abs(qRed(a) - qRed(b)) <= tolerance && std::abs(qGreen(a) - qGreen(b)) <= tolerance
        && std::abs(qBlue(a) - qBlue(b)) <= tolerance;
}

// image 里的每个像素是不是都接近 colors 里的一种颜色。
bool hasOnly(const QImage &image, const QList<QRgb> &colors, int tolerance = 0)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = image.pixel(x, y);
            if (std::ranges::none_of(colors, [&](QRgb color) { return isClose(pixel, color, tolerance); }))
                return false;
        }
    }
    return true;
}

void BarcodeTest::barcodeBlendsIntoBackground_data()
{
    using Background = std::function<QRgb(int, int)>;
    QTest::addColumn<Background>("background");
    QTest::addColumn<QColor>("textColor");
    QTest::addColumn<QRgb>("bar");
    QTest::addColumn<int>("tolerance");
    const auto addRow = [](const char *name, const Background &background, const QColor &text, QRgb bar,
                           int tolerance) { QTest::newRow(name) << background << text << bar << tolerance; };
    addRow("白色", [](int, int) { return qRgb(255, 255, 255); }, Qt::black, kDarkBar, 0);
    addRow("浅蓝色", [](int, int) { return qRgb(239, 243, 250); }, Qt::black, kDarkBar, 0);
    addRow("深色", [](int, int) { return qRgb(30, 30, 32); }, Qt::white, kLightBar, 0);
    addRow("蓝色", [](int, int) { return qRgb(22, 94, 255); }, Qt::white, kLightBar, 0);
    addRow("横向渐变", [](int x, int) { return qRgb(255 - x / 8, 200, 80 + x / 10); }, Qt::black, kDarkBar, 2);
    addRow("竖向渐变", [](int, int y) { return qRgb(y / 4, 0, 255 - y / 5); }, Qt::white, kLightBar, 2);
    addRow(
        "斜向渐变", [](int x, int y) { return qRgb(255 - x / 16, 100 + (x + y) / 20, 255 - y / 8); }, Qt::black,
        kDarkBar, 2);
    addRow(
        "多段渐变",
        [](int x, int) { return x < 700 ? qRgb(255, 120 + x / 7, 160) : qRgb(255 - (x - 700) / 4, 220, x / 4 - 15); },
        Qt::black, kDarkBar, 6);
    // 纸上的光照就是这样，从一处往四周变暗。
    addRow(
        "圆形渐变",
        [](int x, int y) {
            const int shade = int(std::hypot(x - 300, y - 200)) / 6;
            return qRgb(250 - shade, 240 - shade, 220 - shade / 2);
        },
        Qt::black, kDarkBar, 4);
}

// 四周紧挨着文字，条纹之间露出的仍然是原来的背景，看不到盖住的字。
void BarcodeTest::barcodeBlendsIntoBackground()
{
    QFETCH(std::function<QRgb(int, int)>, background);
    QFETCH(QColor, textColor);
    QFETCH(QRgb, bar);
    QFETCH(int, tolerance);
    const platform::ScreenFrame blank = makeFrame({}, background);
    openWithSelection(blank);
    const QImage expected = exported();
    openWithSelection(withText(blank, textColor));
    const QImage written = exported();
    QVERIFY(openBarcode());
    QVERIFY(!colorButtons().first()->isVisible());
    QVERIFY(!propertyBar()->findChild<QSlider *>("blockSize")->isVisible());
    const QRect area(236, 187, 150, 17);
    drag(m_overlay, area.topLeft(), area.topLeft() + QPoint(area.width(), area.height()));
    const QImage covered = exported();

    const QRect pixels((area.topLeft() - kSelection.topLeft()) * kScale, area.size() * kScale);
    int bars = 0;
    for (int y = pixels.top(); y <= pixels.bottom(); ++y) {
        for (int x = pixels.left(); x <= pixels.right(); ++x) {
            const QRgb pixel = covered.pixel(x, y);
            if (pixel == bar)
                ++bars;
            else
                QVERIFY2(isClose(pixel, expected.pixel(x, y), tolerance), qPrintable(QColor(pixel).name()));
        }
    }
    const int count = pixels.width() * pixels.height();
    QVERIFY(bars > count * 4 / 10 && bars < count * 8 / 10);
    // 矩形外面不变。
    for (const QPoint &pixel : changedPixels(written, covered))
        QVERIFY(pixels.contains(pixel));
}

// 两头的背景一浅一深时，各自接上，深的那一头换成浅色条纹。
void BarcodeTest::barcodeFollowsBothSides()
{
    const QRgb navy = qRgb(24, 32, 64);
    openWithSelection(makeFrame({}, [&](int x, int) { return x < 600 ? qRgb(255, 255, 255) : navy; }));
    QVERIFY(openBarcode());
    drag(m_overlay, {200, 200}, {400, 220});
    const QImage covered = exported();
    // 两种颜色差得很多时，两头会有几级偏差，肉眼看不出。
    QVERIFY(hasOnly(partOf(covered, {200, 200, 60, 20}), {kDarkBar, qRgb(255, 255, 255)}, 6));
    QVERIFY(hasOnly(partOf(covered, {340, 200, 60, 20}), {kLightBar, navy}, 6));
}

// 输入框只比矩形大一点，条纹之间是输入框的颜色。
void BarcodeTest::barcodeStaysInsideField()
{
    auto frame = grayFrame();
    QPainter painter(&frame.image);
    painter.fillRect(QRect(198, 198, 204, 24), qRgb(250, 251, 252));
    painter.end();
    openWithSelection(frame);
    QVERIFY(openBarcode());
    drag(m_overlay, {200, 200}, {400, 220});
    QVERIFY(hasOnly(partOf(exported(), {200, 200, 200, 20}), {kDarkBar, qRgb(250, 251, 252)}));
}

// 矩形拖出了选区，选区外面的颜色不会混进来。
void BarcodeTest::barcodeIgnoresOutsideOfSelection()
{
    auto frame = plainFrame();
    frame.image.fill(Qt::red);
    frame.image.setDevicePixelRatio(kScale);
    QPainter(&frame.image).fillRect(kSelection, Qt::white);
    openWithSelection(frame);
    QVERIFY(openBarcode());
    drag(m_overlay, {450, 340}, {640, 420});
    QVERIFY(hasOnly(exported(), {kDarkBar, qRgb(255, 255, 255)}));
}

// 整个选区都盖住时没有可以参考的背景，用白色。
void BarcodeTest::barcodeWithoutSurroundings()
{
    openWithSelection(grayFrame());
    QVERIFY(openBarcode());
    drag(m_overlay, {90, 70}, {620, 390});
    QVERIFY(hasOnly(exported(), {kDarkBar, qRgb(255, 255, 255)}));
}

void BarcodeTest::barcodeIsRandom()
{
    QVERIFY(openBarcode());
    const QRect area(200, 200, 200, 20);
    const QImage first = drawnOnce(area);
    const QImage second = drawnOnce(area);
    QVERIFY(first != second);
    // 条纹从上到下贯穿矩形，宽窄不一。
    for (const QImage &image : {partOf(first, area), partOf(second, area)}) {
        QSet<int> widths;
        int start = 0;
        for (int x = 0; x < image.width(); ++x) {
            const QRgb color = image.pixel(x, 0);
            QVERIFY(hasOnly(image.copy(x, 0, 1, image.height()), {color}));
            if (x > 0 && image.pixel(x - 1, 0) != color) {
                widths.insert(x - start);
                start = x;
            }
        }
        QVERIFY(widths.size() >= 3);
    }
}

// 拉长以后，原来的条纹不变，右边接着画。最后一条总是画到右边，所以不比较它。
void BarcodeTest::barcodeGrowsWithRectangle()
{
    QVERIFY(openBarcode());
    drag(m_overlay, {200, 200}, {300, 220});
    const QImage before = partOf(exported(), {200, 200, 80, 20});
    drag(m_overlay, {300, 210}, {400, 210});
    const QImage after = exported();
    QCOMPARE(difference(partOf(after, {200, 200, 80, 20}), before), "");
    QVERIFY(!hasOnly(partOf(after, {300, 200, 100, 20}), {qRgb(255, 255, 255)}));
}

void BarcodeTest::rotatedBarcodeHidesContent()
{
    auto frame = plainFrame();
    QPainter(&frame.image).fillRect(QRect(280, 190, 40, 20), Qt::red);
    openWithSelection(frame);
    const QImage blank = exported();
    QVERIFY(openBarcode());
    drag(m_overlay, {200, 150}, {400, 250});
    // 转 20° 左右。
    drag(m_overlay, {405, 255}, {360, 290});
    const QImage rotated = exported();
    // 角转走了，露出原来的画面。
    QCOMPARE(rotated.pixel((QPoint(396, 154) - kSelection.topLeft()) * kScale), qRgb(255, 255, 255));
    // 中间的红色一点也看不到。
    QVERIFY(changedPixels(blank, rotated).size() > 200 * 100);
    for (int y = 0; y < rotated.height(); ++y) {
        for (int x = 0; x < rotated.width(); ++x) {
            const QRgb pixel = rotated.pixel(x, y);
            QVERIFY(qRed(pixel) == qGreen(pixel) && qGreen(pixel) == qBlue(pixel));
        }
    }
}

// 条形码只能是矩形。从画笔换过来时变回矩形，换成别的样式后画笔又可以用。
void BarcodeTest::barcodeCannotBeBrushed()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    auto *brush = propertyBar()->findChild<QToolButton *>("brush");
    auto *rectangle = propertyBar()->findChild<QToolButton *>("rectangle");
    QTest::mouseClick(brush, Qt::LeftButton);
    QVERIFY(openBarcode());
    QVERIFY(rectangle->isChecked());
    QVERIFY(!brush->isEnabled());
    drag(m_overlay, {200, 200}, {300, 220});
    QVERIFY(!hasOnly(partOf(exported(), {200, 200, 100, 20}), {qRgb(255, 255, 255)}));

    // 画好的条形码还选中着，可以换成别的样式。
    variantButtons()[1]->click();
    QVERIFY(rectangle->isChecked());
    QVERIFY(isCovered(partOf(exported(), {200, 200, 100, 20})));
    QTest::mouseClick(brush, Qt::LeftButton);
    QVERIFY(brush->isChecked());
}

// 条形码的四个角总是直角，也没有地方可以调圆角。别的样式设的圆角换回去后还在。
void BarcodeTest::barcodeHasSquareCorners()
{
    openWithSelection(gradientFrame());
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "24");
    const QRect area(200, 150, 200, 100);
    // 四个角上盖住了几个像素。
    const auto coveredCorners = [&] {
        const QImage image = exported();
        const QRect pixels((area.topLeft() - kSelection.topLeft()) * kScale, area.size() * kScale);
        return std::ranges::count_if(
            std::array{pixels.topLeft(), pixels.topRight(), pixels.bottomLeft(), pixels.bottomRight()},
            [&](const QPoint &corner) { return image.pixel(corner) != blank.pixel(corner); });
    };
    const auto drawArea = [&] {
        drag(m_overlay, area.topLeft(), area.topLeft() + QPoint(area.width(), area.height()));
    };
    const QPoint radiusHandle = area.topLeft() + QPoint(30, 30);
    drawArea();
    QCOMPARE(coveredCorners(), 0);
    hover(m_overlay, radiusHandle);
    QCOMPARE(m_overlay->cursor().shape(), Qt::PointingHandCursor);

    // 选中的圆角矩形换成条形码，四个角变成直角。
    QVERIFY(repaintsEverythingChangedBy([&] { variantButtons()[kBarcode]->click(); }));
    QCOMPARE(coveredCorners(), 4);
    QVERIFY(!cornerRadiusInput()->isVisible());
    // 四角内侧没有手柄，按住拖动的是整个条形码。
    for (const QPoint &inside : {QPoint(12, 12), QPoint(30, 30)}) {
        hover(m_overlay, area.topLeft() + inside);
        QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);
    }

    // 新画的也一样。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(coveredCorners(), 0);
    drawArea();
    QCOMPARE(coveredCorners(), 4);

    variantButtons()[1]->click();
    QCOMPARE(coveredCorners(), 0);
    QVERIFY(cornerRadiusInput()->isVisible());
    QCOMPARE(cornerRadiusInput()->text(), "24");
    hover(m_overlay, radiusHandle);
    QCOMPARE(m_overlay->cursor().shape(), Qt::PointingHandCursor);
}

void BarcodeTest::smartMosaicUsesBarcode()
{
    const QPoint line(120, 200);
    openWithSelection(textFrame({{line, "手机号码：13812345678，已经验证过了"}}));
    const QImage blank = exported();
    QVERIFY(openBarcode());
    runSmartMosaic();
    QCOMPARE(smartMosaicStatus(), "盖住了 1 处，漏掉的点一下补上");
    const QImage covered = exported();
    const QRect number = textArea(line, "手机号码：", "13812345678");
    QVERIFY(hasOnly(partOf(covered, number.adjusted(1, 1, -1, -1)), {kDarkBar, qRgb(255, 255, 255)}));
    // 冒号右边的空白也可能盖住。
    const QRect before(line - QPoint(5, 20), QPoint(number.left() - 14, line.y() + 10));
    QCOMPARE(difference(partOf(covered, before), partOf(blank, before)), "");
}

static const bool registered = registerTest<BarcodeTest>();

#include "BarcodeTest.moc"
