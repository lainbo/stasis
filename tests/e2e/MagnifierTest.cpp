#include "support/Fixture.h"

#include "ui/Colors.h"

#include <QClipboard>
#include <QColorTransform>
#include <QLabel>
#include <QSettings>
#include <QSignalSpy>

// 放大镜和取色。
class MagnifierTest : public Fixture {
    Q_OBJECT

private slots:
    void magnifierShowsPixelsUnderMouse_data();
    void magnifierShowsPixelsUnderMouse();
    void magnifierStaysOnScreen_data();
    void magnifierStaysOnScreen();
    void magnifierIsShownOnlyWhileSelecting();
    void colorCanBeCopied();
    void coordinatesCanBeRelative();
    void magnifierCanBeTurnedOff();
};

void MagnifierTest::magnifierShowsPixelsUnderMouse_data()
{
    QTest::addColumn<QPoint>("mouse");
    QTest::newRow("中间") << QPoint(301, 203);
    QTest::newRow("左上角") << QPoint(0, 0);
    QTest::newRow("右下角") << QPoint(kScreenSize.width() - 1, kScreenSize.height() - 1);
}

void MagnifierTest::magnifierShowsPixelsUnderMouse()
{
    QFETCH(QPoint, mouse);
    const auto frame = gradientFrame();
    open({frame});
    // 从别处移过来，经过的地方不留下残影。
    hover(m_overlay, {400, 100});
    QVERIFY(repaintsEverythingChangedBy([&] {
        hover(m_overlay, mouse);
        skipMotion();
    }));
    QVERIFY(magnifier(m_overlay));

    // 15×9 个像素放大成方格，鼠标指着的在正中间，屏幕以外是黑色。方格的边上有网格线，所以比较方格的中心。
    constexpr int cell = 11;
    constexpr int border = 2;
    constexpr QPoint middle(7, 4);
    const QImage screen = shown();
    const QPoint topLeft = magnifier(m_overlay)->pos() + QPoint(border, border);
    const QPoint pixel = mouse * kScale;
    for (int row = 0; row < 9; ++row) {
        for (int column = 0; column < 15; ++column) {
            const QPoint source = pixel + QPoint(column, row) - middle;
            const QColor expected = frame.image.valid(source) ? frame.image.pixelColor(source) : Qt::black;
            const QPoint center = topLeft + QPoint(column, row) * cell + QPoint(cell / 2, cell / 2);
            const QColor actual = screen.pixelColor(center * kScale);
            const bool onCross = column == middle.x() || row == middle.y();
            // 十字的横竖两条盖着蓝色，正中间的方格露出原来的颜色。
            if (onCross && QPoint(column, row) != middle)
                QVERIFY2(actual != expected && actual.blue() > actual.red(), qPrintable(actual.name()));
            else
                QCOMPARE(actual, expected);
        }
    }

    QCOMPARE(magnifierText("coordinates"), QString("(%1, %2)").arg(pixel.x()).arg(pixel.y()));
    // 画面是 Display P3，颜色值按 sRGB 显示，和网页、设计稿里的一致。
    const auto toSRgb = QColorSpace(QColorSpace::DisplayP3).transformationToColorSpace(QColorSpace::SRgb);
    QCOMPARE(magnifierText("color"), toSRgb.map(frame.image.pixelColor(pixel)).name());

    // 字数变多时马上能看到全部，色块跟着移动。
    const auto textFits = [this] {
        return std::ranges::all_of(magnifier(m_overlay)->findChildren<QLabel *>(),
                                   [](const QLabel *label) { return label->width() >= label->sizeHint().width(); });
    };
    hover(m_overlay, {0, 0});
    hover(m_overlay, mouse);
    QVERIFY(textFits());
    QVERIFY(repaintsEverythingChangedBy([&] {
        QTest::keyClick(m_overlay, Qt::Key_Shift);
        QVERIFY(textFits());
    }));
}

void MagnifierTest::magnifierStaysOnScreen_data()
{
    QTest::addColumn<QPoint>("mouse");
    QTest::addColumn<bool>("onRight");
    QTest::addColumn<bool>("below");
    QTest::newRow("放得下") << QPoint(300, 200) << true << true;
    QTest::newRow("右边放不下") << QPoint(790, 200) << false << true;
    QTest::newRow("下边放不下") << QPoint(300, 590) << true << false;
    QTest::newRow("两边都放不下") << QPoint(790, 590) << false << false;
}

void MagnifierTest::magnifierStaysOnScreen()
{
    QFETCH(QPoint, mouse);
    QFETCH(bool, onRight);
    QFETCH(bool, below);
    open({plainFrame()});
    hover(m_overlay, mouse);
    QVERIFY(magnifier(m_overlay));
    const QRect lens = magnifier(m_overlay)->geometry();
    QVERIFY(m_overlay->rect().contains(lens));
    // 不挡住鼠标指着的地方。
    QVERIFY(!lens.contains(mouse));
    QCOMPARE(lens.left() > mouse.x(), onRight);
    QCOMPARE(lens.top() > mouse.y(), below);
}

void MagnifierTest::magnifierIsShownOnlyWhileSelecting()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    CaptureOverlay *second = secondOverlay();
    const auto move = [](CaptureOverlay *overlay, const QPoint &pos) { QTest::mouseMove(overlay, pos); };
    // 只在鼠标所在的屏幕上显示。
    hover(second, {300, 200});
    QVERIFY(magnifier(second) && !magnifier(m_overlay));
    hover(m_overlay, {100, 80});
    QVERIFY(magnifier(m_overlay) && !magnifier(second));

    // 框选时一直显示，跟着鼠标走，松开后消失。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {100, 80});
    QVERIFY(magnifier(m_overlay));
    move(m_overlay, {400, 300});
    QCOMPARE(magnifierText("coordinates"), "(800, 600)");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QVERIFY(m_overlay->hasSelection());
    QVERIFY(!magnifier(m_overlay));
    hover(m_overlay, {250, 200});
    QVERIFY(!magnifier(m_overlay));
    hover(second, {300, 200});
    QVERIFY(!magnifier(second));
    // 这时放大镜的按键不起作用。
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(finished.count(), 0);

    // 拖动选区的角时要对准像素，再次显示。移动整个选区时不需要。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(magnifierText("coordinates"), "(800, 600)");
    move(m_overlay, {420, 310});
    QCOMPARE(magnifierText("coordinates"), "(840, 620)");
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {420, 310});
    QVERIFY(!magnifier(m_overlay));
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {250, 200});
    move(m_overlay, {260, 210});
    QVERIFY(!magnifier(m_overlay));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {260, 210});
}

void MagnifierTest::colorCanBeCopied()
{
    // 这个颜色在 Display P3 里的值和 sRGB 里的不同。
    const QColor color(0x53, 0x0a, 0x5b);
    const QRgb pixel = ui::fromSRgb(QColorSpace::DisplayP3).map(color).rgb();
    QVERIFY(pixel != color.rgb());
    const auto frame = makeFrame({}, [&](int, int) { return pixel; });
    const auto copied = [&](const std::function<void()> &press) {
        QGuiApplication::clipboard()->clear();
        open({frame});
        hover(m_overlay, {300, 200});
        QSignalSpy finished(m_session.get(), &CaptureSession::finished);
        press();
        // 和复制截图一样，复制后截图界面关闭。
        const QString text = QGuiApplication::clipboard()->text();
        return finished.count() == (text.isEmpty() ? 0 : 1) && m_overlay->isVisible() == text.isEmpty()
            ? text
            : "复制和关闭没有同时发生";
    };
    const auto parsed = [](const QString &text) { return ui::parseColor(text).value_or(QColor()); };

    const QString hex = copied([&] { QTest::keyClick(m_overlay, Qt::Key_C); });
    QVERIFY2(hex.startsWith('#') && sameColor(parsed(hex), color), qPrintable(hex));
    // 按 Shift 换成 RGB，下次截图沿用。
    const QString rgb = copied([&] {
        QCOMPARE(magnifierText("color"), hex);
        QTest::keyClick(m_overlay, Qt::Key_Shift);
        QTest::keyClick(m_overlay, Qt::Key_C);
    });
    QVERIFY2(rgb.startsWith("rgb(") && parsed(rgb) == parsed(hex), qPrintable(rgb));
    QCOMPARE(copied([&] { QTest::keyClick(m_overlay, Qt::Key_C); }), rgb);
    QCOMPARE(copied([&] {
                 QTest::keyClick(m_overlay, Qt::Key_Shift);
                 QTest::keyClick(m_overlay, Qt::Key_C);
             }),
             hex);
    // ⌘C 是复制截图，还没有选区时什么也不做。
    QCOMPARE(copied([&] { QTest::keyClick(m_overlay, Qt::Key_C, Qt::ControlModifier); }), "");
}

void MagnifierTest::coordinatesCanBeRelative()
{
    const auto openOnSecond = [this] {
        open({plainFrame({kScreenSize.width(), 0}), plainFrame()});
        hover(m_overlay, {30, 20});
    };
    // Windows 上第二块屏幕左上角的位置就是像素，macOS 上要按缩放换算。
#ifdef Q_OS_WIN
    const QString global = "(860, 40)";
#else
    const QString global = "(1660, 40)";
#endif
    openOnSecond();
    // 默认从主屏幕的左上角算起，按 P 后从鼠标所在屏幕的左上角算起。
    QCOMPARE(magnifierText("coordinates"), global);
    QCOMPARE(magnifierText("originHint"), "P: 坐标改从当前屏幕算起");
    // 接收按键的可能是另一块屏幕的窗口。
    QTest::keyClick(secondOverlay(), Qt::Key_P);
    QCOMPARE(magnifierText("coordinates"), "(60, 40)");
    QCOMPARE(magnifierText("originHint"), "P: 坐标改从主屏幕算起");
    // 下次截图沿用。
    openOnSecond();
    QCOMPARE(magnifierText("coordinates"), "(60, 40)");
    QTest::keyClick(m_overlay, Qt::Key_P);
    QCOMPARE(magnifierText("coordinates"), global);
}

void MagnifierTest::magnifierCanBeTurnedOff()
{
    QSettings().setValue("magnifier/enabled", false);
    open({plainFrame()});
    hover(m_overlay, {300, 200});
    QVERIFY(!magnifier(m_overlay));
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(m_overlay, Qt::Key_C);
    QCOMPARE(finished.count(), 0);
    // 其他操作照常。
    drag(m_overlay, {100, 80}, {400, 300});
    QCOMPARE(exported().size(), QSize(300, 220) * kScale);
}

static const bool registered = registerTest<MagnifierTest>();

#include "MagnifierTest.moc"
