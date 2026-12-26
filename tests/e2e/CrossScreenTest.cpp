#include "support/Fixture.h"

#include "capture/PanelLayout.h"

#include <QClipboard>
#include <QCursor>
#include <QSignalSpy>

namespace {

// 左边的屏幕是 2 倍。右边的是 1 倍，竖着放，上下都比左边的多出一截。
constexpr QRect kLeft(QPoint(0, 0), kScreenSize);
constexpr QRect kRight(800, -100, 760, 900);
// 两块屏幕都铺得到的选区，左下角有 200×100 的一块没有屏幕。
constexpr QRect kAcross(600, 50, 400, 650);
// 同上，没有空白。
constexpr QRect kLevel(600, 100, 500, 300);

QPoint endOf(const QRect &rect)
{
    return rect.topLeft() + QPoint(rect.width(), rect.height());
}

platform::ScreenFrame rightFrame(const std::function<QRgb(int x, int y)> &pixel,
                                 const QColorSpace &colorSpace = QColorSpace::DisplayP3)
{
    QImage image(kRight.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x)
            image.setPixel(x, y, pixel(x, y));
    }
    image.setColorSpace(colorSpace);
    return {kRight, image};
}

platform::ScreenFrame rightGradient(const QColorSpace &colorSpace = QColorSpace::DisplayP3)
{
    return rightFrame([](int x, int y) { return qRgb(y % 256, 90 + x % 100, x % 256); }, colorSpace);
}

platform::ScreenFrame rightPlain()
{
    return rightFrame([](int, int) { return qRgb(255, 255, 255); });
}

// 桌面上的 area 在 image 里的部分，image 是 selection 的截图。
QImage partOf(const QImage &image, const QRect &selection, const QRect &area)
{
    const qreal scale = image.devicePixelRatio();
    return image.copy(QRect((area.topLeft() - selection.topLeft()) * scale, area.size() * scale));
}

// 桌面上的 area 应该截成什么样：按桌面上的位置拼起来，右边的画面放大到 2 倍，没有屏幕的地方是黑色。
QImage joined(const platform::ScreenFrame &left, const platform::ScreenFrame &right, const QRect &area)
{
    QImage image(area.size() * kScale, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::black);
    QPainter painter(&image);
    for (const platform::ScreenFrame &frame : {left, right}) {
        QImage picture = frame.image.convertedToColorSpace(left.image.colorSpace());
        picture.setDevicePixelRatio(1);
        const QRect place = frame.geometry.translated(-area.topLeft());
        painter.drawImage(QRect(place.topLeft() * kScale, place.size() * kScale), picture);
    }
    return image;
}

bool isColor(const QImage &image, const QPoint &pixel, const QColor &color)
{
    return image.pixelColor(pixel) == color;
}

} // namespace

// 选区从一块屏幕拖到另一块。下面的坐标除了注明的，都是桌面上的位置。
class CrossScreenTest : public Fixture {
    Q_OBJECT

private slots:
    void selectionJoinsScreens_data();
    void selectionJoinsScreens();
    void bothScreensShowSelection();
    void toolbarFollowsMouse();
    void selectionMovesAcrossScreens();
    void selectionEdgesCrossScreens();
    void selectionStaysOnScreens();
    void clickExtendsAcrossScreens();
    void rightClickLeavesBothScreens();
    void magnifierFollowsMouse();
    void separateScreensAreNotJoined();
    void emptySpaceCannotBeSelected();
    void annotationsCrossScreens_data() { everyVariant_data(); }
    void annotationsCrossScreens();
    void editingContinuesOnOtherScreen();
    void textStaysWhereItIsWritten();
    void mosaicUsesColorsOfEachScreen();
    void noiseMatchesFinestScreen();
    void smartMosaicCoversBothScreens();
    void textIsReadAcrossScreens();
    void qrCodesAreFoundOnBothScreens();
    void pointerIsShownOnBothScreens();
    void earlierCapturesCanCrossScreens();
    void longCaptureAndRecordingNeedOneScreen();
    void pinIsPlacedOnOneScreen();
    void keysMoveMouseAcrossScreens();

private:
    CaptureOverlay *right() const { return secondOverlay(); }
    // 桌面上的 pos 所在的窗口，没有屏幕的地方是左边的。
    CaptureOverlay *overlayAt(const QPoint &pos) const { return kRight.contains(pos) ? right() : m_overlay; }
    static QRect placeOf(const CaptureOverlay *overlay) { return overlay->geometry(); }
    void openScreens(const platform::ScreenFrame &left = gradientFrame(),
                     const platform::ScreenFrame &second = rightGradient())
    {
        open({left, second});
    }
    // 移动鼠标，不按键。之后的工具栏在鼠标所在的屏幕上，由那里的窗口接收按键。
    void moveTo(const QPoint &pos)
    {
        CaptureOverlay *overlay = overlayAt(pos);
        hover(overlay, pos - placeOf(overlay).topLeft());
        QCoreApplication::processEvents();
        m_view = overlay;
    }
    // 从 from 拖到 to。拖动时的事件都发给按下的窗口，和系统一样。
    void dragOver(const QPoint &from, const QPoint &to)
    {
        CaptureOverlay *overlay = overlayAt(from);
        const QPoint origin = placeOf(overlay).topLeft();
        drag(overlay, from - origin, to - origin);
        moveTo(to);
    }
    void select(const QRect &area) { dragOver(area.topLeft(), endOf(area)); }
    void click(const QPoint &pos, Qt::MouseButton button = Qt::LeftButton)
    {
        CaptureOverlay *overlay = overlayAt(pos);
        QTest::mouseClick(overlay, button, {}, pos - placeOf(overlay).topLeft());
        QCoreApplication::processEvents();
    }
    // 有选区的窗口，没有时为空。
    CaptureOverlay *selected() const
    {
        for (CaptureOverlay *overlay : {m_overlay, right()}) {
            if (overlay->hasSelection())
                return overlay;
        }
        return nullptr;
    }
    // 选区在桌面上的位置。
    QRect selection() const
    {
        const CaptureOverlay *overlay = selected();
        return overlay ? overlay->selection().translated(placeOf(overlay).topLeft()) : QRect();
    }
    QImage image() const { return selected()->selectedImage(); }
    // overlay 显示的画面，不包括工具栏这些控件，缩放和屏幕的一样。
    QImage picture(CaptureOverlay *overlay) const
    {
        const int scale = overlay == m_overlay ? kScale : 1;
        QImage shown(overlay->size() * scale, QImage::Format_ARGB32_Premultiplied);
        shown.setDevicePixelRatio(scale);
        overlay->render(&shown, {}, {}, {});
        return shown;
    }
    // 两块屏幕上看到的选区内容和导出的图片不一样的地方，完全一样时为空。边框、手柄附近和尺寸标签不算。
    QString shownDifference() const;
};

QString CrossScreenTest::shownDifference() const
{
    const QRect area = selection();
    const QImage exported = image();
    for (CaptureOverlay *overlay : {m_overlay, right()}) {
        const QRect place = placeOf(overlay);
        const QRect part = area.adjusted(10, 30, -10, -10) & place;
        if (part.isEmpty())
            continue;
        const int scale = overlay == m_overlay ? kScale : 1;
        const QImage shown =
            picture(overlay).copy(QRect((part.topLeft() - place.topLeft()) * scale, part.size() * scale));
        const QImage expected = partOf(exported, area, part).scaled(shown.size());
        if (const QString found = difference(shown, expected); !found.isEmpty())
            return QString(overlay == m_overlay ? "左边：" : "右边：") + found;
    }
    return {};
}

void CrossScreenTest::selectionJoinsScreens_data()
{
    QTest::addColumn<QPoint>("from");
    QTest::addColumn<QPoint>("to");
    const QPoint bottomRight = endOf(kAcross);
    QTest::newRow("从左到右") << kAcross.topLeft() << bottomRight;
    QTest::newRow("从右到左") << bottomRight << kAcross.topLeft();
    QTest::newRow("从右上到左") << QPoint(1000, 50) << QPoint(600, 599);
}

void CrossScreenTest::selectionJoinsScreens()
{
    QFETCH(QPoint, from);
    QFETCH(QPoint, to);
    // 两块屏幕的色彩空间也不同。
    const platform::ScreenFrame left = gradientFrame();
    const platform::ScreenFrame second = rightGradient(QColorSpace::SRgb);
    openScreens(left, second);
    dragOver(from, to);
    const QRect area = QRect(from, QSize(1, 1)).united(QRect(to, QSize(1, 1))).adjusted(0, 0, -1, -1);
    QCOMPARE(selection(), area);
    const QImage result = image();
    QCOMPARE(difference(result, joined(left, second, area)), "");
    QCOMPARE(result.devicePixelRatio(), kScale);
    QCOMPARE(result.colorSpace(), left.image.colorSpace());
    QCOMPARE(qRound(result.dotsPerMeterX() * 0.0254), kImageDpi);
    QTest::keyClick(selected(), Qt::Key_Return);
    QCOMPARE(QGuiApplication::clipboard()->image(), result);
}

void CrossScreenTest::bothScreensShowSelection()
{
    openScreens(plainFrame(), rightPlain());
    QVERIFY(repaintsEverythingChangedBy([this] { select(kAcross); }));
    QCOMPARE(shownDifference(), "");
    // 选区外面压暗，边框画在选区外侧，在两块屏幕之间没有。
    const QImage left = m_overlay->grab().toImage();
    const QImage second = picture(right());
    const QColor dim = left.pixelColor(300, 300);
    QVERIFY(dim.lightness() < 200);
    const auto rightPixel = [&](int x, int y) { return second.pixelColor(QPoint(x, y) - kRight.topLeft()); };
    QCOMPARE(left.pixelColor(597, 300), dim);
    QCOMPARE(left.pixelColor(599, 200), kAccent);
    QCOMPARE(left.pixelColor(600, 200), QColor(Qt::white));
    QCOMPARE(left.pixelColor(799, 200), QColor(Qt::white));
    QCOMPARE(rightPixel(800, 200), QColor(Qt::white));
    QCOMPARE(rightPixel(999, 200), QColor(Qt::white));
    QCOMPARE(rightPixel(1000, 200), kAccent);
    QCOMPARE(rightPixel(1010, 200), dim);
    QCOMPARE(rightPixel(900, 700), kAccent);
    // 尺寸标签只在左边的屏幕上，写的是导出图片的大小：和单独一块屏幕上同样大小的选区写的一样。
    for (int x = 800; x < 960; ++x)
        QCOMPARE(rightPixel(x, 40), dim);
    const QRect label(600, 20, 80, 24);
    const QImage written = left.copy(label);
    openScreens(plainFrame(), rightPlain());
    select({600, 50, 200, 550});
    QVERIFY(m_overlay->grab().toImage().copy(label) != written);

    // 移动时两块屏幕上都不留残影，收起选区以后两块屏幕都恢复原样。
    openScreens();
    const auto shownWhileMouseIsOn = [this](CaptureOverlay *mouse, CaptureOverlay *overlay) {
        hover(mouse, {300, 300});
        skipMotion();
        return picture(overlay);
    };
    const QImage plainLeft = shownWhileMouseIsOn(right(), m_overlay);
    const QImage plainRight = shownWhileMouseIsOn(m_overlay, right());
    select(kLevel);
    QVERIFY(repaintsEverythingChangedBy([this] { dragOver({900, 300}, {930, 340}); }));
    QCOMPARE(selection(), kLevel.translated(30, 40));
    QVERIFY(repaintsEverythingChangedBy([this] { click({1000, 300}, Qt::RightButton); }));
    QVERIFY(!selected());
    QCOMPARE(difference(shownWhileMouseIsOn(right(), m_overlay), plainLeft), "");
    QCOMPARE(difference(shownWhileMouseIsOn(m_overlay, right()), plainRight), "");
}

void CrossScreenTest::toolbarFollowsMouse()
{
    openScreens();
    const auto shownOn = [this](CaptureOverlay *overlay, const QRect &area) {
        CaptureOverlay *other = overlay == m_overlay ? right() : m_overlay;
        const auto *bar = overlay->findChild<CaptureToolbar *>();
        // 和选区在这块屏幕上的部分右对齐，放不下时离屏幕边缘 8 像素。
        const QRect part = (area & placeOf(overlay)).translated(-placeOf(overlay).topLeft());
        const int right = std::min(part.x() + part.width(), overlay->width() - 8);
        return bar->isVisible() && !other->findChild<CaptureToolbar *>()->isVisible()
            && overlay->rect().contains(bar->geometry()) && (bar->x() + bar->width() == right || bar->x() == 8);
    };
    // 松开鼠标时就在鼠标所在的屏幕上，不用再动一下。
    drag(m_overlay, kLevel.topLeft(), endOf(kLevel));
    QVERIFY(shownOn(right(), kLevel));
    QTRY_VERIFY(right()->isActiveWindow());
    moveTo({700, 200});
    QVERIFY(shownOn(m_overlay, kLevel));
    QTRY_VERIFY(m_overlay->isActiveWindow());
    // 选了工具也一样，二级菜单一起跟过去。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    moveTo({900, 200});
    QVERIFY(shownOn(right(), kLevel));
    QVERIFY(propertyBar()->isVisible());
    QCOMPARE(right()->cursor().shape(), Qt::CrossCursor);
    closeTool();
    // 按键和中键都在鼠标所在的屏幕上起作用。
    QTest::keyClick(right(), Qt::Key_3);
    QVERIFY(!openedTool().isEmpty());
    closeTool();

    // 选区整个移到左边以后，鼠标在右边也不会把工具栏带走。
    openScreens();
    select({600, 100, 100, 100});
    moveTo({900, 200});
    QVERIFY(shownOn(m_overlay, {600, 100, 100, 100}));

    // 远程控制软件发出的点击可能没有先移动鼠标。
    openScreens();
    select(kLevel);
    QTest::mouseClick(m_overlay, Qt::MiddleButton, {}, {700, 200});
    QCOMPARE(pins().size(), 1);
}

void CrossScreenTest::selectionMovesAcrossScreens()
{
    const platform::ScreenFrame left = gradientFrame();
    const platform::ScreenFrame second = rightGradient();
    openScreens(left, second);
    const QRect start(500, 100, 200, 150);
    select(start);
    moveTo({600, 200});
    QCOMPARE(m_overlay->cursor().shape(), Qt::SizeAllCursor);
    dragOver({600, 200}, {800, 250});
    QCOMPARE(selection(), start.translated(200, 50));
    QCOMPARE(difference(image(), joined(left, second, selection())), "");
    // 整个移到另一块屏幕，图片只有那块屏幕的，按它的缩放。
    dragOver({820, 250}, {1050, 250});
    QCOMPARE(selection(), start.translated(430, 50));
    QCOMPARE(selected(), right());
    QCOMPARE(image().devicePixelRatio(), 1);
    const QRect part = selection().translated(-kRight.topLeft());
    QCOMPARE(difference(image(), second.image.copy(part)), "");
    QCOMPARE(shownDifference(), "");
}

void CrossScreenTest::selectionEdgesCrossScreens()
{
    const platform::ScreenFrame left = gradientFrame();
    const platform::ScreenFrame second = rightGradient();
    openScreens(left, second);
    select({500, 100, 200, 150});
    // 右边拖到另一块屏幕，角也可以。
    dragOver({700, 180}, {950, 180});
    QCOMPARE(selection(), QRect(500, 100, 450, 150));
    moveTo({950, 250});
    QCOMPARE(right()->cursor().shape(), Qt::SizeFDiagCursor);
    dragOver({950, 250}, {1000, 650});
    QCOMPARE(selection(), QRect(500, 100, 500, 550));
    QCOMPARE(difference(image(), joined(left, second, selection())), "");
    // 从另一块屏幕上拖左边，再拖回来。
    dragOver({500, 300}, {900, 300});
    QCOMPARE(selection(), QRect(900, 100, 100, 550));
    QCOMPARE(selected(), right());
    dragOver({900, 300}, {780, 300});
    QCOMPARE(selection(), QRect(780, 100, 220, 550));
    // 选了工具时也可以调整。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    dragOver({780, 300}, {700, 300});
    QCOMPARE(selection(), QRect(700, 100, 300, 550));
}

// 选区不会伸到铺到的屏幕外面。
void CrossScreenTest::selectionStaysOnScreens()
{
    openScreens();
    const QRect start(500, 100, 200, 150);
    select(start);
    // 右边的屏幕更高，左边屏幕上的选区仍然停在自己的上边。
    dragOver({600, 100}, {600, -60});
    QCOMPARE(selection(), QRect(500, 0, 200, 250));
    // 铺到右边以后可以更高。
    dragOver({700, 100}, {900, 100});
    dragOver({850, 0}, {850, -60});
    QCOMPARE(selection(), QRect(500, -60, 400, 310));
    // 移动时大小不变，停在两块屏幕合起来的边上。
    dragOver({850, 100}, {2000, 2000});
    QCOMPARE(selection(), QRect(1160, 490, 400, 310));
    dragOver({1200, 600}, {-1000, -1000});
    QCOMPARE(selection(), QRect(0, 0, 400, 310));

    // 比右边的屏幕还宽的，移不到只剩右边。
    openScreens();
    select({100, 100, 900, 100});
    dragOver({120, 150}, {1490, 150});
    QCOMPARE(selection(), QRect(660, 100, 900, 100));

    // 左边的把手拖过右边的边，到了没有屏幕的地方，停在原来的位置。
    openScreens();
    select({700, 20, 90, 60});
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {790, 50});
    QTest::mouseMove(m_overlay, {1290, 50});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {1290, 50});
    QCOMPARE(selection(), QRect(700, 20, 590, 60));
}

void CrossScreenTest::clickExtendsAcrossScreens()
{
    const platform::ScreenFrame left = gradientFrame();
    const platform::ScreenFrame second = rightGradient();
    openScreens(left, second);
    select(kLevel);
    click({1200, 600});
    QCOMPARE(selection(), QRect(QPoint(600, 100), QPoint(1200, 600)));
    click({300, 200});
    QCOMPARE(selection(), QRect(QPoint(300, 100), QPoint(1200, 600)));
    QCOMPARE(difference(image(), joined(left, second, selection())), "");
    // 拖动是重新框选。
    dragOver({1210, 700}, {1260, 740});
    QCOMPARE(selection(), QRect(1210, 700, 50, 40));
    QCOMPARE(selected(), right());

    // 没有铺到的屏幕上，点击不会延长。
    openScreens();
    select({500, 100, 200, 150});
    click({1000, 300});
    QVERIFY(!selected());
}

void CrossScreenTest::rightClickLeavesBothScreens()
{
    for (const QPoint &pos : {QPoint(700, 200), QPoint(900, 200), QPoint(300, 500)}) {
        openScreens();
        QSignalSpy finished(m_session.get(), &CaptureSession::finished);
        select(kLevel);
        click(pos, Qt::RightButton);
        QVERIFY(!selected());
        for (CaptureOverlay *overlay : {m_overlay, right()})
            QVERIFY(overlay->isVisible() && !overlay->findChild<CaptureToolbar *>()->isVisible());
        QCOMPARE(finished.count(), 0);
        // 之后可以重新框选。
        select(kAcross);
        QCOMPARE(selection(), kAcross);
        // 双击复制。
        doubleClick(m_overlay, {700, 300});
        QCOMPARE(finished.count(), 1);
    }
}

void CrossScreenTest::magnifierFollowsMouse()
{
    const platform::ScreenFrame second = rightGradient();
    openScreens(gradientFrame(), second);
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {600, 100});
    QTest::mouseMove(m_overlay, {700, 200});
    QVERIFY(magnifier(m_overlay));
    QTest::mouseMove(m_overlay, {900, 300});
    QVERIFY(!magnifier(m_overlay));
    const QWidget *lens = magnifier(right());
    QVERIFY(lens);
    // 在鼠标旁边，放大的是右边屏幕的像素。
    const QPoint mouse = QPoint(900, 300) - kRight.topLeft();
    QCOMPARE(lens->pos(), mouse + QPoint(16, 16));
    const auto toSRgb = QColorSpace(QColorSpace::DisplayP3).transformationToColorSpace(QColorSpace::SRgb);
    m_overlay = right();
    QCOMPARE(magnifierText("color"), toSRgb.map(second.image.pixelColor(mouse)).name());
    m_overlay = secondOverlay();
    // 没有屏幕的地方，仍然显示在按下的屏幕上。
    QTest::mouseMove(m_overlay, {700, 650});
    QVERIFY(magnifier(m_overlay));
    QTest::mouseMove(m_overlay, {900, 300});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {900, 300});
    QVERIFY(!magnifier(m_overlay) && !magnifier(right()));
}

// Windows 上缩放不同的屏幕接不上，选区停在开始的屏幕上。
void CrossScreenTest::separateScreensAreNotJoined()
{
    screensCanJoin = false;
    openScreens();
    drag(m_overlay, {600, 100}, {1100, 400});
    QCOMPARE(m_overlay->selection(), QRect(600, 100, 200, 300));
    QVERIFY(!right()->hasSelection());
    const QImage before = picture(right());
    drag(m_overlay, {700, 200}, {900, 200});
    QCOMPARE(m_overlay->selection(), QRect(600, 100, 200, 300));
    QCOMPARE(difference(picture(right()), before), "");
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {600, 200});
    QTest::mouseMove(m_overlay, {900, 200});
    QVERIFY(magnifier(m_overlay) && !magnifier(right()));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {900, 200});
    // 工具栏留在有选区的屏幕上。
    hover(right(), {100, 100});
    QVERIFY(toolbar()->isVisible());
}

// 拖到没有屏幕的地方时，按最近的屏幕算。
void CrossScreenTest::emptySpaceCannotBeSelected()
{
    openScreens();
    // 离右边的屏幕更近，但是没有铺到它，停在左边屏幕的下边。
    drag(m_overlay, {600, 500}, {790, 700});
    QCOMPARE(selection(), QRect(600, 500, 200, 100));
    drag(overlayAt({700, 550}), QPoint(20, 20), {-300, -300});
    QCOMPARE(selection(), QRect(0, 0, 20, 20));

    // 两块屏幕只有一个角挨着。从一块的上边拖到另一块的左边，框住的地方没有屏幕。
    platform::ScreenFrame corner = rightGradient();
    corner.geometry.moveBottomLeft({800, -1});
    openScreens(gradientFrame(), corner);
    drag(m_overlay, {700, 0}, {800, -50});
    QVERIFY(!selected());
}

void CrossScreenTest::annotationsCrossScreens()
{
    QFETCH(int, tool);
    QFETCH(int, variant);
    const ToolSpec &spec = toolSpecs()[tool];
    openScreens();
    select(kAcross);
    const QImage blank = image();
    const auto drawAcross = [&] {
        QVERIFY(openTool(spec));
        variantButtons()[variant]->click();
        const QPoint from(740, 200);
        const QPoint to = isPlacedByClick(spec.tool) ? QPoint(799, 200) : QPoint(900, 320);
        CaptureOverlay *overlay = m_overlay;
        moveTo(from);
        // 文字和序号放在两块屏幕交界的地方，文字从点的地方往右写。
        if (spec.tool == Tool::Text) {
            QTest::mouseClick(overlay, Qt::LeftButton, {}, to - QPoint(20, 0));
            typeText("文字标注文字标注");
            QTest::keyClick(textEditor(), Qt::Key_Escape);
        } else if (spec.tool == Tool::Number) {
            QTest::mouseClick(overlay, Qt::LeftButton, {}, to);
        } else {
            drag(overlay, from, to);
        }
    };
    moveTo({700, 300});
    QVERIFY(repaintsEverythingChangedBy(drawAcross));
    const QImage drawn = image();
    for (const QRect &side : {kLeft, kRight}) {
        const QRect part = kAcross & side;
        QVERIFY(partOf(drawn, kAcross, part) != partOf(blank, kAcross, part));
    }
    closeTool();
    QCOMPARE(shownDifference(), "");

    // 从另一块屏幕上撤销和重做。
    moveTo({900, 500});
    QVERIFY(canUndo());
    QTest::keySequence(right(), QKeySequence::Undo);
    QCOMPARE(difference(image(), blank), "");
    QCOMPARE(shownDifference(), "");
    QTest::keySequence(right(), QKeySequence::Redo);
    QCOMPARE(difference(image(), drawn), "");
    QCOMPARE(shownDifference(), "");
}

// 在一块屏幕上画好的标注，鼠标移到另一块以后仍然选中，可以接着改。
void CrossScreenTest::editingContinuesOnOtherScreen()
{
    openScreens(plainFrame(), rightPlain());
    select(kAcross);
    moveTo({700, 300});
    openShape(Tool::Rectangle, kFilled);
    // 从 x 700 画到 900，左右各有一半。
    dragOver({700, 200}, {900, 300});
    const QRect area(700, 200, 200, 100);
    const auto fills = [this](const QRect &wanted) {
        const QImage result = image();
        const auto pixel = [&](const QPoint &pos) { return result.pixelColor((pos - kAcross.topLeft()) * kScale); };
        const auto outside = wanted.adjusted(-3, -3, 3, 3);
        return pixel(wanted.center()) != Qt::white && pixel(wanted.topLeft() + QPoint(9, 9)) != Qt::white
            && pixel(wanted.bottomRight() - QPoint(9, 9)) != Qt::white && pixel(outside.topLeft()) == Qt::white
            && pixel(outside.bottomRight()) == Qt::white;
    };
    QVERIFY(fills(area));
    // 右下角的手柄在右边的屏幕上。
    hover(right(), QPoint(900, 300) - kRight.topLeft());
    QCOMPARE(right()->cursor().shape(), Qt::SizeFDiagCursor);
    dragOver({900, 300}, {950, 350});
    QVERIFY(fills({700, 200, 250, 150}));
    QCOMPARE(m_view, right());
    colorButtons()[2]->click();
    QCOMPARE(shownDifference().isEmpty(), false); // 选中的标注有骨架。
    dragOver({850, 250}, {820, 230});
    QVERIFY(fills({670, 180, 250, 150}));
    QTest::keyClick(right(), Qt::Key_Backspace);
    QVERIFY(!fills({670, 180, 250, 150}));
    moveTo({700, 300});
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QVERIFY(fills({670, 180, 250, 150}));
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QVERIFY(fills({700, 200, 250, 150}));

    // 有标注时在哪块屏幕上按右键都不丢，在外面拖动也不重新框选。
    closeTool();
    click({900, 200}, Qt::RightButton);
    dragOver({1100, 100}, {1200, 200});
    QCOMPARE(selection(), kAcross);
    // 标注留在原来的内容上。
    dragOver({950, 600}, {980, 620});
    QCOMPARE(selection(), kAcross.translated(30, 20));
    const QPoint inside = (QPoint(800, 250) - selection().topLeft()) * kScale;
    QVERIFY(image().pixelColor(inside) != Qt::white);
}

void CrossScreenTest::textStaysWhereItIsWritten()
{
    openScreens(plainFrame(), rightPlain());
    select(kLevel);
    moveTo({700, 200});
    clickAndType({700, 200}, "写在左边");
    // 写字时鼠标经过另一块屏幕，输入框不会关闭。
    hover(right(), {100, 300});
    QVERIFY(textEditor() && textEditor()->hasFocus());
    QVERIFY(toolbar()->isVisible());
    typeText("的字很长很长会一直写到右边的屏幕上去");
    QCOMPARE(textEditor()->toPlainText(), "写在左边的字很长很长会一直写到右边的屏幕上去");
    // 换了字号，文字也不会换到另一块屏幕上。
    propertyBar()->findChild<QSlider *>()->setValue(30);
    const QImage written = image();
    for (const QRect &side : {kLeft, kRight})
        QVERIFY(!changedPixels(partOf(joined(plainFrame(), rightPlain(), kLevel), kLevel, kLevel & side),
                               partOf(written, kLevel, kLevel & side))
                     .isEmpty());
    // 在另一块屏幕上点一下，写完了。这时还选中着它，点一下只是取消选中。
    click({1000, 350});
    m_view = right();
    QVERIFY(!m_overlay->findChild<QTextEdit *>()->isVisible());
    QVERIFY(!textEditor());
    QCOMPARE(difference(image(), written), "");
    // 再点一下，在右边的屏幕上写。
    click({900, 330});
    QVERIFY(textEditor() && textEditor()->hasFocus());
    typeText("右");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    closeTool();
    QVERIFY(difference(image(), written) != "");
    QCOMPARE(shownDifference(), "");
}

void CrossScreenTest::mosaicUsesColorsOfEachScreen()
{
    // 左边是红色，右边是绿色。
    const QColor red(200, 30, 30);
    const QColor green(30, 160, 40);
    const auto openColors = [&] {
        openScreens(makeFrame({}, [&](int, int) { return red.rgb(); }),
                    rightFrame([&](int, int) { return green.rgb(); }));
        select(kAcross);
        moveTo({700, 300});
        QVERIFY(openTool(toolSpec(Tool::Mosaic)));
        if (propertyBar()->findChild<QToolButton *>("brush")->isChecked())
            QTest::mouseClick(propertyBar()->findChild<QToolButton *>("brush"), Qt::LeftButton);
        variantButtons()[0]->click();
    };
    openColors();
    // 方格各自从自己的屏幕上取色，没有屏幕的地方是黑色。
    dragOver({640, 400}, {960, 690});
    closeTool();
    const QImage result = image();
    const auto pixel = [&](const QPoint &pos) { return (pos - kAcross.topLeft()) * kScale; };
    QVERIFY(isColor(result, pixel({650, 450}), red));
    QVERIFY(isColor(result, pixel({950, 450}), green));
    QVERIFY(isColor(result, pixel({950, 680}), green));
    QVERIFY(isColor(result, pixel({650, 680}), Qt::black));
    QCOMPARE(shownDifference(), "");

    // 渐变的画面上，换到另一块屏幕、移动选区以后颜色不变。
    openScreens();
    select(kLevel);
    moveTo({700, 300});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[0]->click();
    dragOver({620, 150}, {1000, 350});
    closeTool();
    const QImage covered = image();
    moveTo({700, 300});
    QCOMPARE(difference(image(), covered), "");
    QCOMPARE(shownDifference(), "");
    dragOver({620, 110}, {600, 100});
    const QRect inside(660, 200, 300, 100);
    QCOMPARE(selection(), kLevel.translated(-20, -10));
    QCOMPARE(difference(partOf(image(), selection(), inside), partOf(covered, kLevel, inside)), "");
}

// 选区从 1 倍的屏幕拖到 2 倍的屏幕上时，马赛克的纹理换成 2 倍的，原来那块屏幕上的也要重绘。
void CrossScreenTest::noiseMatchesFinestScreen()
{
    openScreens(plainFrame(), rightPlain());
    select({850, 100, 300, 300});
    moveTo({900, 200});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[1]->click();
    dragOver({900, 150}, {1050, 300});
    closeTool();
    const auto local = [](const QPoint &pos) { return pos - kRight.topLeft(); };
    QTest::mousePress(right(), Qt::LeftButton, {}, local({1100, 350}));
    for (const int x : {1080, 1030, 1000, 1070, 1100})
        QVERIFY(repaintsEverythingChangedBy([&] { QTest::mouseMove(right(), local({x, 350})); }));
    QTest::mouseMove(right(), local({1000, 350}));
    QTest::mouseRelease(right(), Qt::LeftButton, {}, local({1000, 350}));
    QCOMPARE(selection(), QRect(750, 100, 300, 300));
    QCOMPARE(shownDifference(), "");
}

// 识别时鼠标可以移到另一块屏幕，结果画在两块屏幕上。
void CrossScreenTest::smartMosaicCoversBothScreens()
{
    const platform::ScreenFrame left = textFrame({{{620, 150}, "13812345678"}});
    platform::ScreenFrame second = rightPlain();
    QFont font(kInterfaceFont);
    font.setPixelSize(20);
    QPainter painter(&second.image);
    painter.setFont(font);
    const QString address = "zhang.wei@example.com";
    const QPoint start(40, 350);
    painter.drawText(start, address);
    painter.end();
    openScreens(left, second);
    select(kLevel);
    const QImage plain = image();
    moveTo({700, 300});
    startSmartMosaic();
    auto *button = propertyBar()->findChild<QToolButton *>("smartMosaic");
    moveTo({1000, 380});
    QCOMPARE(smartMosaicStatus(), "正在识别…");
    QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
    QTRY_COMPARE(smartMosaicStatus(), "盖住了 2 处，漏掉的点一下补上");
    moveTo({700, 300});
    QTRY_COMPARE(smartMosaicStatus(), "盖住了 2 处，漏掉的点一下补上");
    closeTool();
    const QImage covered = image();
    QCOMPARE(shownDifference(), "");
    // 两处都看不到黑色的字，别的地方不变。
    const QRect phone(610, 130, 115, 30);
    const QRect mail =
        QFontMetrics(font).boundingRect(address).translated(kRight.topLeft() + start).adjusted(-15, -10, 15, 10);
    QRect changed;
    for (const QPoint &pos : changedPixels(plain, covered)) {
        const QPoint place = pos / kScale + kLevel.topLeft();
        QVERIFY(phone.contains(place) || mail.contains(place));
        changed |= QRect(place, QSize(1, 1));
    }
    QVERIFY(changed.left() < 640 && changed.right() > 1000);

    // 识别时放弃了选区，结果不能用在之后的选区上。
    for (const bool waits : {true, false}) {
        openScreens(left, second);
        select(kLevel);
        moveTo({700, 300});
        startSmartMosaic();
        button = propertyBar()->findChild<QToolButton *>("smartMosaic");
        moveTo({1000, 380});
        click({1000, 380}, Qt::RightButton);
        if (waits)
            QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
        select(kLevel);
        QTRY_VERIFY_WITH_TIMEOUT(button->isEnabled(), 20000);
        QCOMPARE(difference(image(), plain), "");
    }
}

void CrossScreenTest::textIsReadAcrossScreens()
{
    platform::ScreenFrame second = rightPlain();
    platform::ScreenFrame left = plainFrame();
    // 一行字从左边写到右边。
    QFont font(kInterfaceFont);
    font.setPixelSize(24);
    for (platform::ScreenFrame *frame : {&left, &second}) {
        QPainter painter(&frame->image);
        painter.setFont(font);
        painter.drawText(QPoint(700, 200) - frame->geometry.topLeft(), "跨屏的一行文字");
    }
    openScreens(left, second);
    select(kLevel);
    QCOMPARE(recognizedText(), "跨屏的一行文字");
}

void CrossScreenTest::qrCodesAreFoundOnBothScreens()
{
    platform::ScreenFrame second = rightPlain();
    drawQr(&second.image, QPoint(1000, 250) - kRight.topLeft(), "右边的二维码");
    openScreens(qrFrame({{{700, 200}, "左边的二维码"}}), second);
    select(kLevel);
    const auto markers = [](const CaptureOverlay *overlay) {
        int shown = 0;
        for (const QWidget *marker : overlay->findChildren<QWidget *>("qrMarker"))
            shown += marker->isVisible();
        return shown;
    };
    QTRY_VERIFY(markers(m_overlay) == 1 && markers(right()) == 1);
    const auto cardOn = [](const CaptureOverlay *overlay) {
        return overlay->findChild<QWidget *>("qrCard")->isVisible();
    };
    // 鼠标进来以后再移到圆点上。
    for (const QPoint &pos : {QPoint(850, 250), QPoint(1000, 250)})
        moveTo(pos);
    QVERIFY(cardOn(right()) && !cardOn(m_overlay));
    for (const QPoint &pos : {QPoint(780, 200), QPoint(700, 200)})
        moveTo(pos);
    QVERIFY(cardOn(m_overlay) && !cardOn(right()));
    // 选了工具时两块屏幕上都不显示。
    QVERIFY(openTool(toolSpec(Tool::Rectangle)));
    QVERIFY(!markers(m_overlay) && !markers(right()));
    closeTool();
    QVERIFY(markers(m_overlay) && markers(right()));
    // 选区不再铺到右边，那里的圆点也收起来。
    dragOver({1100, 300}, {780, 300});
    QVERIFY(!markers(right()));
    QTRY_COMPARE(markers(m_overlay), 1);
}

// 指针在两块屏幕的交界处，两边各有一半。
void CrossScreenTest::pointerIsShownOnBothScreens()
{
    platform::ScreenFrame left = gradientFrame();
    platform::ScreenFrame second = rightGradient();
    const platform::ScreenFrame plainLeft = left;
    const platform::ScreenFrame plainRight = second;
    const auto addPointer = [](platform::ScreenFrame *frame, const QRect &pixels) {
        QImage patch = frame->image.copy(pixels);
        patch.fill(Qt::red);
        frame->pointer = {patch, pixels.topLeft()};
    };
    // 像素马赛克的每一格随机取 48 个点，指针要够大，才不会一个点也取不到。
    addPointer(&left, {1560, 400, 40, 120});
    addPointer(&second, {0, 300, 20, 60});
    const auto drawn = [](platform::ScreenFrame frame) {
        frame.image.setDevicePixelRatio(1);
        frame.pointer.image.setDevicePixelRatio(1);
        QPainter(&frame.image).drawImage(frame.pointer.position, frame.pointer.image);
        return frame;
    };
    openScreens(left, second);
    select(kLevel);
    const auto toggle = [this] { QTest::keyClick(selected(), Qt::Key_QuoteLeft); };
    QVERIFY(repaintsEverythingChangedBy(toggle));
    QCOMPARE(difference(image(), joined(drawn(left), drawn(second), kLevel)), "");
    QCOMPARE(shownDifference(), "");
    toggle();
    QCOMPARE(difference(image(), joined(plainLeft, plainRight, kLevel)), "");

    // 右边屏幕上的指针变了，盖在上面的马赛克跟着变，即使标注是在左边画的。
    moveTo({700, 300});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[0]->click();
    drag(m_overlay, {760, 180}, {860, 260});
    closeTool();
    const QRect nearby = QRect(805, 205, 1, 1);
    const QImage covered = partOf(image(), kLevel, nearby);
    toggle();
    const QImage tinted = partOf(image(), kLevel, nearby);
    QVERIFY(tinted.pixelColor(0, 0).red() > covered.pixelColor(0, 0).red());
    toggle();
    QVERIFY(partOf(image(), kLevel, nearby).pixelColor(0, 0).red() < tinted.pixelColor(0, 0).red());
}

void CrossScreenTest::earlierCapturesCanCrossScreens()
{
    openScreens();
    select(kAcross);
    moveTo({700, 300});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    variantButtons()[0]->click();
    dragOver({640, 200}, {960, 500});
    closeTool();
    const QImage result = image();
    QTest::keyClick(right(), Qt::Key_Return);

    // 回到那次截图，两块屏幕都换成当时的画面，还能接着改。
    openScreens(plainFrame(), rightPlain());
    showEarlier();
    QCOMPARE(selection(), kAcross);
    QCOMPARE(difference(image(), result), "");
    QCOMPARE(shownDifference(), "");
    for (const QPoint &pos : {QPoint(700, 300), QPoint(900, 300)}) {
        moveTo(pos);
        QCOMPARE(difference(image(), result), "");
    }
    QTest::keySequence(right(), QKeySequence::Undo);
    QCOMPARE(difference(image(), joined(gradientFrame(), rightGradient(), kAcross)), "");
    showLater();
    QVERIFY(!selected());

    // 按空格恢复上次的选区，标注不跟着来。
    QTest::keyClick(m_overlay, Qt::Key_Space);
    QCOMPARE(selection(), kAcross);
    QCOMPARE(difference(image(), joined(plainFrame(), rightPlain(), kAcross)), "");
    QCOMPARE(shownDifference(), "");
    QTest::keyClick(selected(), Qt::Key_Escape);

    // 铺到的屏幕断开了一块，就不能回到这次截图，也不能恢复它的选区。
    for (const auto &frame : {gradientFrame(), rightGradient()}) {
        open({frame});
        showEarlier();
        QVERIFY(!m_overlay->hasSelection());
        QTest::keyClick(m_overlay, Qt::Key_Space);
        QVERIFY(!m_overlay->hasSelection());
    }

    // 后来才接上的屏幕也能铺到，马赛克用它现在的画面。
    openWithSelection(gradientFrame());
    QTest::keyClick(m_overlay, Qt::Key_Return);
    const QColor green(30, 160, 40);
    openScreens(plainFrame(), rightFrame([&](int, int) { return green.rgb(); }));
    showEarlier();
    dragOver({600, 200}, {900, 200});
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    dragOver({820, 120}, {890, 300});
    QVERIFY(isColor(image(), (QPoint(850, 200) - selection().topLeft()) * kScale, green));
}

// 长截图和录屏只能在一块屏幕里进行。
void CrossScreenTest::longCaptureAndRecordingNeedOneScreen()
{
    const ScrollingPage page;
    openScreens({kLeft, page.screen()});
    select(kLevel);
    QVERIFY(!isButtonEnabled("长截图") && !isButtonEnabled("录屏"));
    QTest::keyClick(selected(), Qt::Key_L);
    QVERIFY(!scrollToolbar());
    QVERIFY(isButtonEnabled("保存…") || isButtonEnabled("保存"));
    // 选区缩小到一块屏幕以后就可以。
    dragOver({1100, 300}, {780, 300});
    QCOMPARE(selection(), QRect(600, 100, 180, 300));
    QVERIFY(isButtonEnabled("长截图") && isButtonEnabled("录屏"));
    // 从另一块屏幕接过来的标注，长截图以后仍然在原来的内容上。
    openShape(Tool::Rectangle, kFilled);
    drag(m_overlay, {640, 200}, {700, 260});
    closeTool();
    const QImage drawn = image();
    clickButton(toolbar(), "长截图");
    page.sendFrame();
    QCOMPARE(difference(stoppedLongCapture(), drawn), "");
}

void CrossScreenTest::pinIsPlacedOnOneScreen()
{
    openScreens();
    select(kLevel);
    moveTo({700, 200});
    const QImage result = image();
    QTest::keyClick(m_overlay, Qt::Key_F);
    QCOMPARE(pins().size(), 1);
    // 放在鼠标所在的屏幕里，大小不变。
    QCOMPARE(pins().first()->geometry(), QRect(300, 100, 500, 300));
    QCOMPARE(difference(copiedPin(pins().first()), result), "");
}

// 按住方向键把鼠标移到另一块屏幕，不会停在交界处。
void CrossScreenTest::keysMoveMouseAcrossScreens()
{
    const SecondScreen screen;
    const QPoint origin(SecondScreen::kLeft, 0);
    open({plainFrame(), plainFrame(origin)});
    drag(m_overlay, {600, 100}, {1000, 300});
    m_overlay->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_overlay));
    QCursor::setPos(790, 200);
    QCoreApplication::processEvents();
    QTest::keyPress(m_overlay->windowHandle(), Qt::Key_D);
    QTRY_VERIFY(QCursor::pos().x() > 830);
    QVERIFY(right()->findChild<CaptureToolbar *>()->isVisible());
    QTest::keyRelease(right()->windowHandle(), Qt::Key_D);
    const int stopped = QCursor::pos().x();
    QTest::qWait(60);
    QCOMPARE(QCursor::pos().x(), stopped);
}

static const bool registered = registerTest<CrossScreenTest>();

#include "CrossScreenTest.moc"
