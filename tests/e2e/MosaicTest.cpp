#include "support/Fixture.h"

#include "ui/Colors.h"

#include <QClipboard>
#include <QColorTransform>
#include <QSettings>

#include <array>
#include <cmath>

// 手动画的马赛克。
class MosaicTest : public Fixture {
    Q_OBJECT

private slots:
    void mosaicRectangle();
    void mosaicBrush_data();
    void mosaicBrush();
    void noiseCoversOriginal();
    void noiseGridOnRetina();
    void blackNoiseUsesDarkGrays();
    void noiseAdaptsToLightness();
    void continuousMosaicStroke();
    void mosaicModeAfterReselecting();
    void mosaicSuppressesFineDetail();
    void smallBlocksVaryMore();
    void mosaicKeepsMutedColors();
    void mosaicStaysPutWhenCropping();
    void mosaicSamplesSurroundings();
};

void MosaicTest::mosaicRectangle()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(variantButtons()[0]->isChecked());
    QVERIFY(!colorButtons().first()->isVisible());
    QVERIFY(cornerRadiusInput()->isVisible());
    auto *blocks = propertyBar()->findChild<QSlider *>("blockSize");
    QVERIFY(blocks && blocks->isVisible());
    QCOMPARE(blocks->minimum(), 16);
    QCOMPARE(blocks->value(), 32);
    const QImage blank = exported();
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage original = exported();
    blocks->setValue(16);
    const QImage smaller = exported();
    QVERIFY(smaller != original);
    // 最小档每个 16×16 逻辑像素的块只显示一种颜色，下一块单独取色。
    const QRect cell((QPoint(240, 192) - kSelection.topLeft()) * kScale, QSize(16, 16) * kScale);
    QImage solid = smaller.copy(cell);
    solid.fill(smaller.pixel(cell.center()));
    QCOMPARE(smaller.copy(cell), solid);
    QVERIFY(smaller.pixel(cell.center() + QPoint(cell.width(), 0)) != smaller.pixel(cell.center()));
    QTest::wheelEvent(m_overlay->windowHandle(), {150, 120}, {0, 120});
    QCOMPARE(blocks->value(), 17);
    blocks->setValue(32);
    QCOMPARE(exported(), original);

    QTest::mouseClick(cornerRadiusInput(), Qt::LeftButton);
    QTest::keyClicks(cornerRadiusInput(), "24");
    const QPoint corner(204, 144);
    QCOMPARE(exported().pixel(corner), blank.pixel(corner));
    QVERIFY(original.pixel(corner) != blank.pixel(corner));
    drag(m_overlay, {410, 260}, {240, 310});
    const QImage rotated = exported();
    QCOMPARE(rotated.pixel(220, 240), blank.pixel(220, 240));
    QVERIFY(rotated.pixel(400, 100) != blank.pixel(400, 100));
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
}

void MosaicTest::mosaicBrush_data()
{
    QTest::addColumn<int>("variant");
    QTest::newRow("像素块") << 0;
    QTest::newRow("噪点色块") << 1;
}

void MosaicTest::mosaicBrush()
{
    QFETCH(int, variant);
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[variant]->click();
    const QImage blank = exported();
    const QImage filled = drawnOnce({150, 110, 350, 220});
    auto *brush = propertyBar()->findChild<QToolButton *>("brush");
    QVERIFY(brush && brush->isVisible());
    QTest::mouseClick(brush, Qt::LeftButton);
    QVERIFY(!cornerRadiusInput()->isVisible());
    QCOMPARE(colorButtons().first()->isVisible(), variant == 1);
    auto *blocks = propertyBar()->findChild<QSlider *>("blockSize");
    QVERIFY(blocks);
    QCOMPARE(blocks->isVisible(), variant == 0);
    auto *width = propertyBar()->findChild<QSlider *>();
    QVERIFY(width->isVisible());
    width->setValue(29);
    hover(m_overlay, {200, 200});
    const QImage cursor = m_overlay->cursor().pixmap().toImage();
    QTest::wheelEvent(m_overlay->windowHandle(), {200, 200}, {0, 120});
    QCOMPARE(width->value(), 30);
    QCOMPARE(blocks->value(), 32);
    QVERIFY(m_overlay->cursor().pixmap().toImage() != cursor);

    // 点一下也能补洞，快速折返时两次鼠标事件之间不能漏画。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {200, 200});
    const QImage dot = exported();
    QCOMPARE(dot.pixel(200, 268), filled.pixel(200, 268));
    QVERIFY(dot.pixel(200, 268) != blank.pixel(200, 268));
    QCOMPARE(dot.pixel(200, 272), blank.pixel(200, 272));
    QVERIFY(repaintsEverythingChangedBy([&] {
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 200});
        QTest::mouseMove(m_overlay, {440, 200});
        QTest::mouseMove(m_overlay, {440, 260});
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 260});
    }));
    const QImage bent = exported();
    QCOMPARE(bent.pixel(630, 360), filled.pixel(630, 360));
    QCOMPARE(bent.pixel(420, 320), blank.pixel(420, 320));
    const QRect strip(220, 214, 440, 52);
    QCOMPARE(bent.copy(strip), filled.copy(strip));
    drag(m_overlay, {440, 200}, {200, 200});
    QCOMPARE(exported(), bent);
    for (int y = 180; y <= 240; y += 12)
        drag(m_overlay, {200, y}, {440, y + 8});
    const QRect inside(220, 200, 440, 120);
    const QImage painted = exported();
    QCOMPARE(painted.copy(inside), filled.copy(inside));
    QVERIFY(
        changedPixels(shown().copy(inside.translated(kSelection.topLeft() * kScale)), filled.copy(inside)).isEmpty());

    // 改粗细、改样式、删除和换工具后点击，都不能改动已经画完的笔迹。
    width->setValue(8);
    variantButtons()[1 - variant]->click();
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), painted);
    QVERIFY(openTool(toolSpec(Tool::Line)));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {280, 200});
    QTest::keyClick(m_overlay, Qt::Key_Delete);
    QCOMPARE(exported(), painted);
    // 其他工具换样式，马赛克仍然用画笔。
    variantButtons()[1]->click();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(brush->isChecked());
    auto *rectangle = propertyBar()->findChild<QToolButton *>("rectangle");
    QVERIFY(rectangle);
    QTest::mouseClick(rectangle, Qt::LeftButton);
    QVERIFY(cornerRadiusInput()->isVisible());
    QVERIFY(drawnOnce({170, 130, 250, 120}) != painted);
    QCOMPARE(exported(), painted);
}

void MosaicTest::continuousMosaicStroke()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    const QImage filled = drawnOnce({150, 100, 380, 250});
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150});
    // 一笔往返填满整片区域，每一行折返时都检查已涂部分。
    for (int row = 0; row < 16; ++row) {
        const int y = 150 + row * 10;
        for (int i = 0; i <= 60; ++i) {
            const int x = row % 2 ? 500 - 5 * i : 200 + 5 * i;
            QTest::mouseEvent(QTest::MouseMove, m_overlay, Qt::NoButton, {}, {x, y});
            m_overlay->repaint(QRect(x - 25, y - 25, 50, 50));
        }
        const QRect strip(200, (y - 80) * kScale, 600, 10);
        QCOMPARE(exported().copy(strip), filled.copy(strip));
    }
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {200, 300});
    const QRect area(200, 140, 600, 300);
    QCOMPARE(exported().copy(area), filled.copy(area));
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(QGuiApplication::clipboard()->image().copy(area), filled.copy(area));
}

void MosaicTest::mosaicModeAfterReselecting()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    drag(m_overlay, {200, 150}, {400, 250});
    const QImage box = exported();
    auto *brush = propertyBar()->findChild<QToolButton *>("brush");
    QVERIFY(brush);
    QTest::mouseClick(brush, Qt::LeftButton);
    variantButtons()[0]->click();
    QCOMPARE(exported(), box);
    closeTool();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 200});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(cornerRadiusInput()->isVisible());
    QVERIFY(!brush->isChecked());
    QVERIFY(variantButtons()[1]->isChecked());
    QTest::mouseClick(brush, Qt::LeftButton);
    variantButtons()[0]->click();
    drag(m_overlay, {300, 200}, {450, 200});
    const QImage painted = exported();
    // 白色截图的平均色仍是白色，笔迹应覆盖下层蓝色矩形。
    QCOMPARE(painted.pixel(400, 240), qRgb(255, 255, 255));
    QCOMPARE(painted.pixel(250, 180), box.pixel(250, 180));
    QTest::keyClick(m_overlay, Qt::Key_Delete);
    QCOMPARE(exported(), painted);
}

void MosaicTest::mosaicSuppressesFineDetail()
{
    QSettings().setValue("annotation/mosaic/blockSize", 1);
    auto frame = plainFrame();
    frame.image = QImage(kScreenSize, QImage::Format_RGB32);
    frame.image.setColorSpace(QColorSpace::SRgb);
    frame.image.fill(Qt::red);
    // 选区内黑白相间的细线。即使拖到边缘，也不能把选区外的红色带进来。
    for (int x = 100; x < 300; ++x)
        for (int y = 80; y < 180; ++y)
            frame.image.setPixel(x, y, x % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
    open({frame});
    drag(m_overlay, {100, 80}, {300, 180});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    auto *blocks = propertyBar()->findChild<QSlider *>("blockSize");
    QVERIFY(blocks);
    QCOMPARE(blocks->value(), 16);
    drag(m_overlay, {85, 65}, {315, 195});
    const QImage covered = exported();
    // 等宽黑白细线混成深浅不同的灰色，选区外的红色不能混入边缘。
    // 取色是随机的，这里的范围是理论波动的 5 倍以上，正常情况不会超出。
    qint64 sum = 0;
    int extreme = 0;
    for (int y = 0; y < covered.height(); ++y) {
        for (int x = 0; x < covered.width(); ++x) {
            const QRgb pixel = covered.pixel(x, y);
            QCOMPARE(qRed(pixel), qGreen(pixel));
            QCOMPARE(qGreen(pixel), qBlue(pixel));
            extreme += std::abs(qRed(pixel) - 128) > 115;
            sum += qRed(pixel);
        }
    }
    const int area = covered.width() * covered.height();
    QVERIFY(extreme < area / 20);
    QVERIFY(std::abs(sum / area - 128) < 22);
    blocks->setValue(52);
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QCOMPARE(propertyBar()->findChild<QSlider *>("blockSize")->value(), 52);
}

void MosaicTest::smallBlocksVaryMore()
{
    auto frame = plainFrame();
    for (int y = 0; y < frame.image.height(); ++y)
        for (int x = 0; x < frame.image.width(); ++x)
            frame.image.setPixel(x, y, x % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
    openWithSelection(frame);
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    auto *blocks = propertyBar()->findChild<QSlider *>("blockSize");
    QVERIFY(blocks);
    drag(m_overlay, {90, 70}, {630, 390});
    // 整片图案相同，方块之间的深浅差别全部来自随机取色。
    const auto spread = [&](int size) {
        blocks->setValue(size);
        const QImage covered = exported();
        double squares = 0;
        for (int y = 0; y < covered.height(); ++y)
            for (int x = 0; x < covered.width(); ++x)
                squares += std::pow(qRed(covered.pixel(x, y)) - 127.5, 2);
        return std::sqrt(squares / (covered.width() * covered.height()));
    };
    // 方块小，露出的细节多，要用更乱的颜色挡住。理论上是默认大小的两倍。
    QVERIFY(spread(16) > spread(32) * 1.5);
}

void MosaicTest::mosaicKeepsMutedColors()
{
    // 冷灰、暖灰、近中性灰、橙色和纯灰。每条 96 个逻辑像素，恰好容纳三个默认块。
    const std::array colors{qRgb(120, 130, 140), qRgb(140, 130, 120), qRgb(126, 129, 129), qRgb(200, 100, 50),
                            qRgb(128, 128, 128)};
    auto frame = plainFrame();
    const QPoint origin(128, 96);
    QPainter painter(&frame.image);
    for (int i = 0; i < int(colors.size()); ++i)
        painter.fillRect(QRect(128 + i * 96, 96, 96, 256), QColor::fromRgb(colors[i]));
    painter.end();
    open({frame});
    drag(m_overlay, origin, {608, 352});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    drag(m_overlay, {110, 80}, {620, 366});
    // 每条中间那一列块的四周都是同一种颜色，应逐像素保留原色，包括只有少量色差的灰色。
    const QImage covered = exported();
    for (int i = 0; i < int(colors.size()); ++i) {
        const QImage middle = covered.copy(QRect(QPoint(i * 96 + 32, 0) * kScale, QSize(32, 256) * kScale));
        QImage expected = middle;
        expected.fill(colors[i]);
        QCOMPARE(middle, expected);
    }
}

void MosaicTest::mosaicStaysPutWhenCropping()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    drag(m_overlay, {90, 70}, {630, 230});
    QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
    drag(m_overlay, {80, 285}, {670, 315});
    closeTool();
    const QImage initial = exported();
    // 从左上角扩选，拖动中和松手后，原来可见的每个像素都应保持不变。
    const QPoint expanded(39, 43);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, kSelection.topLeft());
    QTest::mouseMove(m_overlay, expanded);
    const QRect original((kSelection.topLeft() - expanded) * kScale, initial.size());
    QCOMPARE(exported().copy(original), initial);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, expanded);
    QCOMPARE(exported().copy(original), initial);
    // 再露出右边的矩形和笔迹，缩小到穿过打码区域，最后恢复。
    drag(m_overlay, {600, 380}, {690, 391});
    const QImage wide = exported();
    QCOMPARE(wide.copy(original), initial);
    const QPoint edge = (QPoint(621, 300) - expanded) * kScale;
    QVERIFY(wide.pixel(edge) != gradientFrame().image.pixel(QPoint(621, 300) * kScale));
    drag(m_overlay, {690, 391}, {475, 301});
    const QImage cropped = exported();
    QCOMPARE(cropped, wide.copy(cropped.rect()));
    drag(m_overlay, {475, 301}, {690, 391});
    QCOMPARE(exported(), wide);
    // 移动选区后，屏幕与导出的共同区域也要对齐。
    drag(m_overlay, {160, 260}, {177, 267});
    const QRect overlap(200, 120, 330, 170);
    const QRect reference((overlap.topLeft() - expanded) * kScale, overlap.size() * kScale);
    QCOMPARE(exported().copy(reference.translated(-QPoint(17, 7) * kScale)), wide.copy(reference));
    QVERIFY(changedPixels(shown().copy(QRect(overlap.topLeft() * kScale, reference.size())), wide.copy(reference))
                .isEmpty());
}

void MosaicTest::mosaicSamplesSurroundings()
{
    auto frame = plainFrame();
    QPainter painter(&frame.image);
    // 正中间一块是白色，四周一圈是黑色，再往外是白色。
    painter.fillRect(QRect(128, 128, 96, 96), Qt::black);
    painter.fillRect(QRect(160, 160, 32, 32), Qt::white);
    painter.end();
    const auto cover = [&] {
        openWithSelection(frame);
        openTool(toolSpec(Tool::Mosaic));
        drag(m_overlay, {110, 90}, {350, 260});
        return exported();
    };
    const auto at = [](const QImage &image, const QPoint &pos) {
        return image.pixel((pos - kSelection.topLeft()) * kScale);
    };
    const QImage first = cover();
    // 中间的块混进了四周的黑色，看不出它原来是纯白。远处的块四周都是白色，仍是白色。
    const QRgb center = at(first, {176, 176});
    QVERIFY(qRed(center) > 0 && qRed(center) < 170);
    QCOMPARE(at(first, {304, 176}), qRgb(255, 255, 255));
    // 每次截图重新随机取色，同样的内容打出来不一样，无法照着算一遍来比对。
    QVERIFY(cover() != first);
}

void MosaicTest::noiseGridOnRetina()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    drag(m_overlay, {204, 156}, {396, 252});
    const QImage image = exported();
    const QPoint origin = (QPoint(204, 156) - kSelection.topLeft()) * kScale;
    // 2 倍屏上每格 12×12 个物理像素。避开圆角和缝隙，格内纯色，横纵相邻格能看到明暗变化。
    int horizontal = 0;
    int vertical = 0;
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 32; ++x) {
            const QPoint center = origin + QPoint(x * 12 + 6, y * 12 + 6);
            const QRgb shade = image.pixel(center);
            for (int i = -4; i < 4; ++i) {
                QCOMPARE(image.pixel(center + QPoint(i, 0)), shade);
                QCOMPARE(image.pixel(center + QPoint(0, i)), shade);
            }
            if (x > 0 && image.pixel(center - QPoint(12, 0)) != shade)
                ++horizontal;
            if (y > 0 && image.pixel(center - QPoint(0, 12)) != shade)
                ++vertical;
        }
    }
    QVERIFY(horizontal > 32 * 16 * 3 / 4);
    QVERIFY(vertical > 32 * 16 * 3 / 4);
}

void MosaicTest::blackNoiseUsesDarkGrays()
{
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    QCOMPARE(colorButtons()[5]->toolTip(), "#000000");
    QTest::mouseClick(colorButtons()[5], Qt::LeftButton);
    drag(m_overlay, {144, 156}, {552, 216});
    const QRect area((QPoint(144, 156) - kSelection.topLeft()) * kScale, QSize(408, 60) * kScale);
    const QImage black = exported().copy(area);
    QCOMPARE(black.size(), area.size());
    // 整块看上去仍是黑色，且在彩色底图上保持中性深灰。
    for (int y = 6; y < black.height(); y += 12) {
        for (int x = 6; x < black.width(); x += 12) {
            const QRgb pixel = black.pixel(x, y);
            QCOMPARE(qAlpha(pixel), 255);
            QCOMPARE(qRed(pixel), qGreen(pixel));
            QCOMPARE(qGreen(pixel), qBlue(pixel));
            QVERIFY(qRed(pixel) < 48);
        }
    }
    QTest::mouseClick(colorButtons()[0], Qt::LeftButton);
    QTest::mouseClick(colorButtons()[5], Qt::LeftButton);
    QCOMPARE(exported().copy(area), black);
}

void MosaicTest::noiseAdaptsToLightness()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    drag(m_overlay, {144, 156}, {552, 216});
    const QRect area((QPoint(144, 156) - kSelection.topLeft()) * kScale, QSize(408, 60) * kScale);
    // 通过自定义颜色逐步改变底色。同一格应连续变化，纯黑和纯白也要有比缝隙亮和比缝隙暗的方格。
    QImage previous;
    int last = 0;
    for (int level : {0, 1, 16, 32, 48, 64, 80, 96, 128, 160, 176, 192, 208, 224, 240, 254, 255}) {
        typeColor(QColor(level, level, level).name());
        const QImage current = exported().copy(area);
        const int gap = qRed(current.pixel(0, 0));
        int darkest = 255;
        int lightest = 0;
        int darker = 0;
        int lighter = 0;
        int cells = 0;
        for (int y = 6; y < current.height(); y += 12) {
            for (int x = 6; x < current.width(); x += 12) {
                const int shade = qRed(current.pixel(x, y));
                darkest = std::min(darkest, shade);
                lightest = std::max(lightest, shade);
                darker += shade < gap;
                lighter += shade > gap;
                ++cells;
                if (!previous.isNull())
                    QVERIFY(std::abs(shade - qRed(previous.pixel(x, y))) <= level - last + 2);
            }
        }
        QVERIFY(lightest - darkest >= 16);
        QVERIFY(darker > cells / 3 && lighter > cells / 3);
        previous = current;
        last = level;
    }
}

void MosaicTest::noiseCoversOriginal()
{
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    QVERIFY(colorButtons().first()->isVisible());
    // 噪点默认是蓝色，常用色里蓝色的位置换成红色。
    QStringList listed;
    for (const QAbstractButton *button : colorButtons())
        listed.append(button->toolTip());
    QCOMPARE(listed, (QStringList{"#2a76f1", "#e77412", "#25a351", "#e43c3b", "#ffffff", "#000000", "自定义颜色"}));
    QVERIFY(!propertyBar()->findChild<QSlider *>("blockSize")->isVisible());
    drag(m_overlay, {200, 150}, {400, 250});
    const QRect area(200, 140, 400, 200);
    const QImage blue = exported().copy(area);
    QImage white = blue;
    white.fill(Qt::white);
    QSet<QRgb> shades;
    for (int y = 0; y < blue.height(); ++y)
        for (int x = 0; x < blue.width(); ++x)
            shades.insert(blue.pixel(x, y));
    QVERIFY(shades.size() >= 8);
    const QColor base = ui::fromSRgb(QColorSpace::DisplayP3).map(QColor("#2a76f1"));
    QVERIFY(sameColor(mainColor(blue, changedPixels(white, blue)), QColor("#2a76f1")));
    for (QRgb shade : shades) {
        QCOMPARE(qAlpha(shade), 255);
        QVERIFY(std::abs(qBlue(shade) - base.blue()) < 35);
    }
    QTest::mouseClick(colorButtons()[1], Qt::LeftButton);
    const QImage orange = exported().copy(area);
    QVERIFY(orange != blue);
    QVERIFY(orange.pixelColor(100, 100).red() > 200);
    QTest::mouseClick(colorButtons()[0], Qt::LeftButton);
    QCOMPARE(exported().copy(area), blue);

    // 换掉每个底图像素，连边缘和色块缝隙的导出结果也必须完全一致。
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    QVERIFY(variantButtons()[1]->isChecked());
    drag(m_overlay, {200, 150}, {400, 250});
    QCOMPARE(exported().copy(area), blue);
}

static const bool registered = registerTest<MosaicTest>();

#include "MosaicTest.moc"
