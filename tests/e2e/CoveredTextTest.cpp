#include "support/Fixture.h"

#include <cmath>

namespace {

// 每一行前一半的字笔画密，后一半的字笔画少，直接取色的方块一边深一边浅。
constexpr QSize kHalf(216, 40);
constexpr QPoint kDense(140, 134);
constexpr int kPitch = 64;
constexpr int kLines = 3;
constexpr QRect kText(kDense, QSize(kHalf.width() * 2, kPitch *(kLines - 1) + kHalf.height()));

platform::ScreenFrame denseFrame()
{
    QList<std::pair<QPoint, QString>> lines;
    for (int line = 0; line < kLines; ++line)
        lines.append({kDense + QPoint(0, 34 + line * kPitch), "鑫囊罐鹰警疆一二十人小丁"});
    return textFrame(lines, kHalf.width() / 6);
}

double darkness(const QImage &image)
{
    double sum = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            sum += 255 - qGray(image.pixel(x, y));
    return sum / (image.width() * image.height());
}

// 导出的图片里，文字的前一半比后一半深多少。
double unevenness(const QImage &image)
{
    double sum = 0;
    for (int line = 0; line < kLines; ++line) {
        const QRect dense(kDense + QPoint(0, line * kPitch), kHalf);
        sum += darkness(partOf(image, dense)) - darkness(partOf(image, dense.translated(kHalf.width(), 0)));
    }
    return sum / kLines;
}

// 颜色随机时，两边的差别在 15 以内波动；直接取色时在 36 以上。
constexpr double kRandom = 24;

} // namespace

// 像素马赛克盖住文字的地方，方块的颜色是随机的，和文字的内容无关。
class CoveredTextTest : public Fixture {
    Q_OBJECT

private slots:
    void colorsDoNotDependOnText_data();
    void colorsDoNotDependOnText();
    void blocksMatchBackground();
    void screenUpdatesAfterReading();
    void otherContentKeepsItsColors();
    void colorsStayAfterwards();
    void linesCoveredOneByOne();
    void movedMosaicReadsAgain();
    void failedReadingKeepsMosaic();
    void readsDuringSmartMosaic();
    void pointerChangesWhileReading();
    void longCaptureReadsAgain();
    void pinReadsAgain();

private:
    // 打开像素马赛克，用最小的方块。
    void openPixels()
    {
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        variantButtons()[0]->click();
        propertyBar()->findChild<QSlider *>("blockSize")->setValue(16);
    }
    // 屏幕上看到的和 exported() 一样大的一块。选区的边上画着边框和手柄，里面才一样。
    QImage shownSelection() const
    {
        QImage image = shown().copy(QRect(kSelection.topLeft() * kScale, kSelection.size() * kScale));
        return image.convertToFormat(QImage::Format_RGB32);
    }
    // 框选的下面多留一块空白，放得下盖住全部文字的矩形。
    static constexpr QRect kTall{kSelection.topLeft(), QSize(500, 420)};
    static constexpr QRect kBlank{120, 312, 470, 184};
    static constexpr QPoint kBlankToText{0, -190};
};

void CoveredTextTest::colorsDoNotDependOnText_data()
{
    QTest::addColumn<QString>("way");
    for (const char *way : {"矩形", "画笔", "画笔画完马上复制", "换样式", "点文字"})
        QTest::newRow(way) << way;
}

void CoveredTextTest::colorsDoNotDependOnText()
{
    QFETCH(QString, way);
    openWithSelection(denseFrame());
    const QImage blank = exported();
    QVERIFY(unevenness(blank) > kRandom * 1.5);
    openPixels();
    std::optional<BusyThreads> busy;
    // 后台的识别还没开始就复制。
    if (way == "画笔画完马上复制")
        busy.emplace();
    if (way.startsWith("画笔")) {
        QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
        for (int line = 0; line < kLines; ++line) {
            const int y = kDense.y() + line * kPitch;
            for (int row : {8, 32})
                drag(m_overlay, {130, y + row}, {580, y + row});
        }
    } else if (way == "换样式") {
        variantButtons()[1]->click();
        drag(m_overlay, {120, 120}, {590, 320});
        variantButtons()[0]->click();
    } else if (way == "点文字") {
        runSmartMosaic();
        // 识别过整个选区，点了马上就是随机的颜色。
        busy.emplace();
        for (int line = 0; line < kLines; ++line)
            clickView(kDense + QPoint(200, 20 + line * kPitch));
        QVERIFY(std::abs(unevenness(shownSelection())) < kRandom);
    } else {
        drag(m_overlay, {120, 120}, {590, 320});
    }
    const QImage covered = exported();
    QVERIFY2(std::abs(unevenness(covered)) < kRandom, qPrintable(QString::number(unevenness(covered))));
    // 仍然看得出这里有文字。
    QVERIFY(darkness(partOf(covered, kText)) > 10);
    // 原来的笔画一点都看不到：每个方块里只有一种颜色。
    for (int line = 0; line < kLines; ++line) {
        for (int x = 144; x < 560; x += 16) {
            const int y = (kDense.y() + line * kPitch) / 16 * 16 + 16;
            const QImage block = partOf(covered, {x, y, 16, 16});
            QImage solid = block;
            solid.fill(block.pixel(0, 0));
            QCOMPARE(block, solid);
        }
    }
}

// 渐变的蓝色按钮上写着白字，盖住以后还是蓝白相间的一条，和周围接得上。
void CoveredTextTest::blocksMatchBackground()
{
    platform::ScreenFrame frame = plainFrame();
    const QRect button(110, 160, 480, 90);
    const auto backgroundAt = [&](int x) {
        const double right = double(x - button.x()) / button.width();
        return QColor(20 + int(60 * right), 60 + int(60 * right), 200);
    };
    QPainter painter(&frame.image);
    for (int x = button.left(); x <= button.right(); ++x)
        painter.fillRect(QRect(x, button.y(), 1, button.height()), backgroundAt(x));
    QFont font(kInterfaceFont);
    font.setPixelSize(36);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QPoint(160, 218), "验证码 583920 请勿转发");
    painter.end();
    openWithSelection(frame);
    openPixels();
    drag(m_overlay, {130, 170}, {570, 240});
    const QImage covered = exported();
    double least = 1;
    double most = 0;
    for (int x = 168; x < 520; x += 16) {
        for (int y : {200, 216}) {
            const QColor color = partOf(covered, {x, y, 1, 1}).pixelColor(0, 0);
            const QColor background = backgroundAt(x);
            // 在背景色和白色之间，三个分量变化的比例相同。
            const double red = double(color.red() - background.red()) / (255 - background.red());
            const double green = double(color.green() - background.green()) / (255 - background.green());
            const double blue = double(color.blue() - background.blue()) / (255 - background.blue());
            QVERIFY2(std::abs(red - green) < 0.06 && std::abs(red - blue) < 0.12, qPrintable(color.name()));
            least = std::min(least, red);
            most = std::max(most, red);
        }
    }
    QVERIFY(least > -0.06 && least < 0.2);
    QVERIFY(most > 0.3);
}

// 松开鼠标马上就盖住，识别完再换成随机的颜色。没有文字的地方不变。
void CoveredTextTest::screenUpdatesAfterReading()
{
    platform::ScreenFrame frame = denseFrame();
    QPainter painter(&frame.image);
    for (int x = 110; x < 590; x += 4)
        painter.fillRect(QRect(x, 340, 2, 30), QColor::fromHsv((x - 110) * 359 / 480, 200, 220));
    painter.end();
    openWithSelection(frame);
    const QImage blank = exported();
    openPixels();
    BusyThreads busy;
    drag(m_overlay, {110, 110}, {590, 370});
    closeTool();
    const QImage before = shownSelection();
    QVERIFY(before != blank);
    QVERIFY(unevenness(before) > kRandom);
    QVERIFY(repaintsEverythingChangedBy([&] {
        busy.release();
        QTRY_VERIFY(std::abs(unevenness(shownSelection())) < kRandom);
    }));
    const QImage after = shownSelection();
    const QRect inside = kSelection.adjusted(8, 8, -8, -8);
    QCOMPARE(difference(partOf(after, inside), partOf(exported(), inside)), "");
    const QRect stripes(110, 352, 480, 18);
    QCOMPARE(partOf(after, stripes), partOf(before, stripes));
}

// 照片里的一棵树会被认成把握很低的一个字，不当作文字，仍然看得出大概是什么。
void CoveredTextTest::otherContentKeepsItsColors()
{
    platform::ScreenFrame frame = plainFrame();
    QPainter painter(&frame.image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(kSelection, QColor(120, 160, 200));
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(40, 60, 50));
    painter.drawRect(330, 240, 24, 110);
    painter.drawEllipse(270, 120, 150, 140);
    painter.end();
    openWithSelection(frame);
    openPixels();
    BusyThreads busy;
    drag(m_overlay, {112, 92}, {588, 368});
    closeTool();
    const QImage before = shownSelection();
    busy.release();
    const QRect inside = kSelection.adjusted(8, 8, -8, -8);
    QCOMPARE(difference(partOf(exported(), inside), partOf(before, inside)), "");
}

// 换过随机的颜色以后，移走再撤销、调整选区、重新打开以前的截图，颜色都不变。
void CoveredTextTest::colorsStayAfterwards()
{
    openWithSelection(denseFrame());
    openPixels();
    drag(m_overlay, {120, 120}, {590, 320});
    const QImage covered = exported();
    // 移到旁边，原来的地方露出来，再撤销。
    drag(m_overlay, {300, 220}, {340, 330});
    QVERIFY(exported() != covered);
    clickButton(toolbar(), "撤销");
    QCOMPARE(difference(exported(), covered), "");
    // 从旁边空白的地方开始再画一个，和它重叠的文字已经识别过。
    drag(m_overlay, {118, 356}, {400, 200});
    QCOMPARE(difference(partOf(exported(), kText), partOf(covered, kText)), "");
    clickButton(toolbar(), "撤销");
    closeTool();
    // 从右下角缩小选区，再拖回来。
    const QPoint corner = kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height());
    drag(m_overlay, corner, corner - QPoint(200, 100));
    QCOMPARE(difference(exported(), covered.copy(QRect(QPoint(), exported().size()))), "");
    drag(m_overlay, corner - QPoint(200, 100), corner);
    QCOMPARE(difference(exported(), covered), "");
}

// 一行一行地盖住。盖下一行时，上一行的颜色不变。
void CoveredTextTest::linesCoveredOneByOne()
{
    openWithSelection(denseFrame());
    openPixels();
    const QRect line(120, 124, 470, 60);
    const QRect text(kDense, QSize(kHalf.width() * 2, kHalf.height()));
    drag(m_overlay, line.topLeft(), line.bottomRight());
    const QImage first = exported();
    const QRect next = line.translated(0, kPitch);
    // 左上角挨着上一个矩形的手柄，从右下角开始拖。
    drag(m_overlay, next.bottomRight(), next.topLeft());
    QVERIFY(partOf(exported(), text.translated(0, kPitch)) != partOf(first, text.translated(0, kPitch)));
    QCOMPARE(difference(partOf(exported(), text), partOf(first, text)), "");
}

// 先画在空白的地方，再拖到文字上。
void CoveredTextTest::movedMosaicReadsAgain()
{
    open({denseFrame()});
    drag(m_overlay, kTall.topLeft(), kTall.topLeft() + QPoint(kTall.width(), kTall.height()));
    openPixels();
    drag(m_overlay, kBlank.topLeft(), kBlank.bottomRight());
    QVERIFY(unevenness(exported()) > kRandom);
    drag(m_overlay, kBlank.center(), kBlank.center() + kBlankToText);
    QVERIFY(std::abs(unevenness(exported())) < kRandom);
}

void CoveredTextTest::failedReadingKeepsMosaic()
{
    openWithSelection(denseFrame());
    const QImage blank = exported();
    openPixels();
    memoryFull = true;
    drag(m_overlay, {120, 120}, {590, 320});
    const QImage covered = exported();
    memoryFull = false;
    QVERIFY(partOf(covered, kText) != partOf(blank, kText));
    QVERIFY(unevenness(covered) > kRandom);
    QCOMPARE(difference(exported(), covered), "");
}

// 智能打码还在识别时又画了矩形，两次识别同时进行。处理器核心少的电脑上，后台只有两个线程。
void CoveredTextTest::readsDuringSmartMosaic()
{
    QThreadPool *pool = QThreadPool::globalInstance();
    const auto restore = qScopeGuard([pool, count = pool->maxThreadCount()] { pool->setMaxThreadCount(count); });
    pool->setMaxThreadCount(2);
    openWithSelection(denseFrame());
    openPixels();
    startSmartMosaic();
    drag(m_overlay, {120, 120}, {590, 320});
    QTRY_VERIFY(propertyBar()->findChild<QToolButton *>("smartMosaic")->isEnabled());
    QTRY_VERIFY(std::abs(unevenness(shownSelection())) < kRandom);
}

// 识别到一半画面变了，按新的画面重新识别。
void CoveredTextTest::pointerChangesWhileReading()
{
    platform::ScreenFrame frame = denseFrame();
    QImage pointer(40, 60, QImage::Format_RGB32);
    pointer.fill(Qt::red);
    frame.pointer = {pointer, QPoint(620, 370)};
    openWithSelection(frame);
    openPixels();
    BusyThreads busy;
    drag(m_overlay, {120, 120}, {590, 320});
    closeTool();
    QTest::keyClick(m_overlay, Qt::Key_QuoteLeft);
    QVERIFY(unevenness(shownSelection()) > kRandom);
    busy.release();
    QTRY_VERIFY(std::abs(unevenness(shownSelection())) < kRandom);
    QCOMPARE(difference(partOf(shownSelection(), kText), partOf(exported(), kText)), "");
}

// 盖住文字以后再滚动截取，长图里原来的地方仍然是随机的颜色。
void CoveredTextTest::longCaptureReadsAgain()
{
    ScrollingPage page({1360, 4000});
    page.page.fill(Qt::white);
    QPainter painter(&page.page);
    QFont font(kInterfaceFont);
    font.setPixelSize(28);
    painter.setFont(font);
    for (int y = 700; y < 3800; y += 44)
        painter.drawText(400, y, QString("第 %1 行").arg(y));
    QImage lines = denseFrame().image;
    lines.setDevicePixelRatio(1);
    const QPoint start = page.visible(kText, {}).topLeft();
    painter.drawImage(start, lines, QRect(kText.topLeft() * kScale, kText.size() * kScale));
    painter.end();
    startLongCapture(page);
    page.scrollTo({0, 1500});
    const QImage blank = stoppedLongCapture();
    QVERIFY(unevenness(blank) > kRandom);
    openPixels();
    // 长图刚打开时显示末尾，翻回开头。
    turnWheel(m_overlay, kSelection.center(), 40);
    drag(m_overlay, {120, 120}, {590, 320});
    const QImage covered = exported();
    QVERIFY(covered != blank);
    QVERIFY(std::abs(unevenness(covered)) < kRandom);
}

// 贴图旋转过以后，之前画的马赛克拖到别的文字上也一样。
void CoveredTextTest::pinReadsAgain()
{
    PinnedImage *pin = pinSelection(denseFrame(), kTall);
    const auto dragOnScreen = [pin](const QPoint &from, const QPoint &to) {
        drag(pin, pin->mapFromGlobal(from), pin->mapFromGlobal(to));
    };
    annotatePin(pin);
    openPixels();
    dragOnScreen(kBlank.topLeft(), kBlank.bottomRight());
    choosePinMenu(pin, "向左旋转 90°");
    choosePinMenu(pin, "向右旋转 90°");
    QVERIFY(unevenness(copiedPin(pin)) > kRandom);
    dragOnScreen(kBlank.center(), kBlank.center() + kBlankToText);
    QVERIFY(std::abs(unevenness(copiedPin(pin))) < kRandom);
    // 换过画面以后新画的。
    clickButton(toolbar(), "撤销");
    QVERIFY(unevenness(copiedPin(pin)) > kRandom);
    dragOnScreen({110, 120}, {585, 306});
    QVERIFY(std::abs(unevenness(copiedPin(pin))) < kRandom);
}

static const bool registered = registerTest<CoveredTextTest>();

#include "CoveredTextTest.moc"
