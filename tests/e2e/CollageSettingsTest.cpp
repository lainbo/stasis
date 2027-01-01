#include "support/Fixture.h"
#include "support/VoiceOver.h"

#include "collage/SettingsPanel.h"
#include "ui/Colors.h"
#include "ui/Panel.h"

#include <QApplication>
#include <QClipboard>
#include <QLabel>
#include <QMimeData>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>

// 拼图窗口右边的设置：排列、间距、画布大小、留白和背景颜色，以及在数字框里输入。
class CollageSettingsTest : public Fixture {
    Q_OBJECT

private slots:
    void imagesKeepTheirSize();
    void imagesCanBeAligned();
    void freeArrangementKeepsPlaces();
    void changingArrangementAsksFirst();
    void untouchedArrangementChangesDirectly();
    void voiceOverCanArrangeImages();
    void spacingSeparatesImages();
    void ownGapsKeepUntilUnified();
    void snappingCanBeTurnedOff();
    void canvasCanBeFixed_data();
    void canvasCanBeFixed();
    void freeTallImageKeepsRatio();
    void fixedSizeStartsFromCurrent();
    void emptyCollageHasNoSizeToFix();
    void voiceOverCanChangeOptions();
    void sizeIsAtLeastOnePixel();
    void marginsChangeTogetherOrAlone();
    void backgroundFillsEmptyParts();
    void chosenBackgroundIsRingedInGray();
    void transparentCollageStaysTransparent();
#ifdef Q_OS_MACOS
    void transparentCollageCanBeSavedAsAvif();
#endif
    void pickingColorIsOneStep();
    void typedNumberIsUndoneAtOnce();
    void sameNumberIsNotChange();
    void typingAfterUndoDropsRedo();
    void clearedFieldKeepsNumber();
    void fieldKeepsItsOwnText();
    void imagesCanBePastedWhileTyping();
    void settingsFitSmallestWindow();

private:
    bool showsText(const QString &text) const;
    // 右边“有几处单独调过”这一行，没有显示时为空。
    QString ownGapsText() const;
    // 按住第 index 张和下一张图片之间的缝隙，在画布里拖动 distance，图片是上下拼的。
    void dragGap(const QColor &above, int distance) const;
};

namespace {

const QColor kRed = QColor::fromRgb(200, 40, 40);
const QColor kGreen = QColor::fromRgb(40, 160, 80);
const QColor kYellow = QColor::fromRgb(240, 200, 60);

const QImage kWide = collagePicture({300, 200}, 0);
const QImage kNarrow = collagePicture({200, 120}, 1);

// 在 background 上，把每张图片放在它的位置。
QImage arranged(const QSize &size, const QColor &background, const QList<std::pair<QPoint, QImage>> &images)
{
    QImage canvas(size, QImage::Format_ARGB32);
    canvas.fill(background);
    for (const auto &[corner, image] : images) {
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                canvas.setPixel(corner + QPoint(x, y), image.pixel(x, y));
        }
    }
    return canvas;
}

// 换成 arrangement 之前的确认。
QString rearrangeQuestion(const QString &arrangement)
{
    return QString("改成“%1”？\n所有图片会重新排列，你调好的样子会变。改错了可以按 %2 撤销。")
        .arg(arrangement, nativeKeys("Cmd+Z"));
}

QImage shrunk(const QImage &image, const QSize &size)
{
    return image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

} // namespace

bool CollageSettingsTest::showsText(const QString &text) const
{
    return std::ranges::any_of(collage::collageWindow()->findChildren<QLabel *>(),
                               [&](const QLabel *label) { return label->isVisible() && label->text() == text; });
}

QString CollageSettingsTest::ownGapsText() const
{
    for (const auto *label : collage::collageWindow()->findChildren<QLabel *>()) {
        if (label->isVisible() && label->text().endsWith("单独调过"))
            return label->text();
    }
    return {};
}

void CollageSettingsTest::dragGap(const QColor &above, int distance) const
{
    const QRect image = shownInCollage(above);
    const QPoint from(image.center().x(), image.bottom() + 1);
    drag(collageCanvas(), from, from + QPoint(0, distance));
}

// 图片不缩放。默认窄的靠左、矮的靠上，空处是背景颜色。
void CollageSettingsTest::imagesKeepTheirSize()
{
    openCollage({kWide, kNarrow});
    QVERIFY(collageButton("上下拼")->isChecked());
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow})), "");
    QVERIFY(showsText("拖动图片换顺序，拖动图片之间的缝隙改间距"));

    clickInCollage("左右拼");
    QVERIFY(collageButton("左右拼")->isChecked() && !collageButton("上下拼")->isChecked());
    QCOMPARE(difference(copiedCollage(), arranged({500, 200}, Qt::white, {{{0, 0}, kWide}, {{300, 0}, kNarrow}})), "");
    pressInCollage(QKeySequence::Undo);
    QVERIFY(collageButton("上下拼")->isChecked());
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow})), "");
}

// 上下拼时左右对齐，左右拼时上下对齐，换排列方式以后居中的仍然居中。
void CollageSettingsTest::imagesCanBeAligned()
{
    openCollage({kWide, kNarrow});
    const auto aligned = [this](const QSize &size, const QPoint &narrow) {
        return difference(copiedCollage(), arranged(size, Qt::white, {{{0, 0}, kWide}, {narrow, kNarrow}}));
    };
    QVERIFY(collageButton("左对齐")->isChecked());
    clickInCollage("右对齐");
    QCOMPARE(aligned({300, 320}, {100, 200}), "");
    clickInCollage("居中");
    QVERIFY(collageButton("居中")->isChecked() && !collageButton("右对齐")->isChecked());
    QCOMPARE(aligned({300, 320}, {50, 200}), "");
    pressInCollage(QKeySequence::Undo);
    QVERIFY(collageButton("右对齐")->isChecked());
    QCOMPARE(aligned({300, 320}, {100, 200}), "");
    pressInCollage(QKeySequence::Redo);

    QString shown;
    answerDialogs({answerMessage("改成左右拼", &shown)});
    clickInCollage("左右拼");
    QCOMPARE(shown, rearrangeQuestion("左右拼"));
    QVERIFY(!collageButton("左对齐") && !collageButton("右对齐"));
    QVERIFY(collageButton("居中")->isChecked());
    QCOMPARE(aligned({500, 200}, {300, 40}), "");
    clickInCollage("下对齐");
    QCOMPARE(aligned({500, 200}, {300, 80}), "");
    clickInCollage("上对齐");
    QCOMPARE(aligned({500, 200}, {300, 0}), "");

    // 自由摆时位置由用户决定。
    clickInCollage("下对齐");
    clickInCollage("自由摆");
    QVERIFY(!collageButton("上对齐") && !collageButton("居中") && !collageButton("下对齐"));
    QVERIFY(!showsText("对齐方式"));
    QCOMPARE(aligned({500, 200}, {300, 80}), "");
}

// 换到自由摆时图片留在原处，调过也不用问。没有缝隙可以调。
void CollageSettingsTest::freeArrangementKeepsPlaces()
{
    openCollage({solidPicture({300, 200}, kRed), solidPicture({300, 200}, kGreen), solidPicture({300, 60}, kYellow)});
    dragGap(kRed, 40);
    const QImage before = copiedCollage();
    QVERIFY(before.height() > 480);
    QVERIFY(!ownGapsText().isEmpty());

    clickInCollage("自由摆");
    QVERIFY(collageButton("自由摆")->isChecked());
    QCOMPARE(difference(copiedCollage(), before), "");
    QVERIFY(!collageField("spacing")->isEnabled());
    QCOMPARE(ownGapsText(), "");
    QVERIFY(showsText("拖动图片移动，拖四个角改大小，按住 Shift 可以拉宽或压扁"));
}

// 调过以后换排列方式，先确认。取消时按钮也回到原来的。
void CollageSettingsTest::changingArrangementAsksFirst()
{
    openCollage({kWide, kNarrow});
    typeInCollage("spacing", "15");
    const QImage before = stackedPictures({kWide, kNarrow}, 15);
    const QString question = rearrangeQuestion("左右拼");
    QString shown;
    answerDialogs({answerMessage("取消", &shown)});
    clickInCollage("左右拼");
    QCOMPARE(shown, question);
    QVERIFY(collageButton("上下拼")->isChecked() && !collageButton("左右拼")->isChecked());
    QCOMPARE(difference(copiedCollage(), before), "");

    shown.clear();
    answerDialogs({answerMessage("改成左右拼", &shown)});
    clickInCollage("左右拼");
    QCOMPARE(shown, question);
    QVERIFY(collageButton("左右拼")->isChecked());
    QCOMPARE(copiedCollage().size(), QSize(515, 200));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), before), "");

    // 自由摆的图片换回来时也问。
    clickInCollage("自由摆");
    shown.clear();
    answerDialogs({answerMessage("改成上下拼", &shown)});
    clickInCollage("上下拼");
    QCOMPARE(shown, rearrangeQuestion("上下拼"));
    QCOMPARE(difference(copiedCollage(), before), "");
}

// 点现在的排列方式，或者还没有调过时换，都不问。
void CollageSettingsTest::untouchedArrangementChangesDirectly()
{
    openCollage({kWide, kNarrow});
    clickInCollage("左右拼");
    clickInCollage("上下拼");
    typeInCollage("spacing", "15");
    clickInCollage("上下拼");
    QVERIFY(collageButton("上下拼")->isChecked());
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow}, 15)), "");
    // 点现在的不算一步。
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow})), "");
}

// 旁白切换按钮时不经过鼠标点击，也要马上生效，每次是一步。
void CollageSettingsTest::voiceOverCanArrangeImages()
{
    openCollage({kWide, kNarrow});
    const QImage before = stackedPictures({kWide, kNarrow});
    const QImage aligned = arranged({300, 320}, Qt::white, {{{0, 0}, kWide}, {{100, 200}, kNarrow}});
    toggleByVoiceOver(collageButton("右对齐"));
    QCOMPARE(difference(copiedCollage(), aligned), "");
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), before), "");
    pressInCollage(QKeySequence::Redo);

    // 只问一次，取消以后变回来。
    QString shown;
    answerDialogs({answerMessage("取消", &shown)});
    toggleByVoiceOver(collageButton("左右拼"));
    QCOMPARE(shown, rearrangeQuestion("左右拼"));
    QVERIFY(collageButton("上下拼")->isChecked() && !collageButton("左右拼")->isChecked());
    QCOMPARE(difference(copiedCollage(), aligned), "");
    answerDialogs({answerMessage("改成左右拼", &shown)});
    toggleByVoiceOver(collageButton("左右拼"));
    QCOMPARE(copiedCollage().size(), QSize(500, 200));
    pressInCollage(QKeySequence::Undo);
    QVERIFY(collageButton("上下拼")->isChecked() && collageButton("右对齐")->isChecked());
    QCOMPARE(difference(copiedCollage(), aligned), "");
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), before), "");
}

void CollageSettingsTest::spacingSeparatesImages()
{
    openCollage({kWide, kNarrow, kWide});
    QCOMPARE(collageField("spacing")->text(), "0");
    typeInCollage("spacing", "30");
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow, kWide}, 30)), "");
    // 最大 1000。
    collageField("spacing")->selectAll();
    QTest::keyClicks(collageField("spacing"), "1001");
    QCOMPARE(copiedCollage().height(), 200 + 120 + 200 + 2 * 100);
}

// 单独调过的缝隙不跟着统一的间距变，全部改之前先确认。
void CollageSettingsTest::ownGapsKeepUntilUnified()
{
    openCollage({solidPicture({300, 200}, kRed), solidPicture({300, 200}, kGreen), solidPicture({300, 60}, kYellow)});
    QCOMPARE(ownGapsText(), "");
    dragGap(kRed, 40);
    QCOMPARE(ownGapsText(), "有 1 处单独调过");
    QVERIFY(collageButton("全部改成 0 px"));
    const int own = copiedCollage().height() - 460;
    QVERIFY(own > 0);

    typeInCollage("spacing", "10");
    QCOMPARE(copiedCollage().height(), 460 + own + 10);
    QString shown;
    answerDialogs({answerMessage("取消", &shown)});
    clickInCollage("全部改成 10 px");
    QCOMPARE(shown, "把所有间距都改成 10 px？\n你单独调过的 1 处也会一起改。");
    QCOMPARE(copiedCollage().height(), 460 + own + 10);

    answerDialogs({answerMessage("全部改", &shown)});
    clickInCollage("全部改成 10 px");
    QCOMPARE(copiedCollage().height(), 460 + 2 * 10);
    QCOMPARE(ownGapsText(), "");
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(copiedCollage().height(), 460 + own + 10);
    QCOMPARE(ownGapsText(), "有 1 处单独调过");
}

// 默认自动吸附，缝隙调得很小时吸到 0。关掉以后按鼠标的位置。
void CollageSettingsTest::snappingCanBeTurnedOff()
{
    openCollage({solidPicture({300, 200}, kRed), solidPicture({300, 200}, kGreen)});
    QVERIFY(collageButton("自动吸附")->isChecked());
    dragGap(kRed, 4);
    QCOMPARE(copiedCollage().height(), 400);
    clickInCollage("自动吸附");
    dragGap(kRed, 4);
    QVERIFY(copiedCollage().height() > 400);
}

void CollageSettingsTest::canvasCanBeFixed_data()
{
    QTest::addColumn<QString>("arrangement");
    QTest::addColumn<QString>("alignment");
    QTest::addColumn<QString>("width");
    QTest::addColumn<QString>("height");
    QTest::addColumn<QSize>("canvas");
    // 两张图片的位置和大小。
    QTest::addColumn<QList<QRect>>("places");
    QTest::newRow("固定宽度") << "上下拼" << "左对齐" << "600" << "" << QSize(600, 640)
                              << QList<QRect>{{0, 0, 600, 400}, {0, 400, 400, 240}};
    QTest::newRow("固定高度") << "上下拼" << "左对齐" << "" << "160" << QSize(150, 160)
                              << QList<QRect>{{0, 0, 150, 100}, {0, 100, 100, 60}};
    QTest::newRow("两个都固定") << "上下拼" << "左对齐" << "600" << "700" << QSize(600, 700)
                                << QList<QRect>{{0, 30, 600, 400}, {0, 430, 400, 240}};
    QTest::newRow("很高") << "上下拼" << "左对齐" << "150" << "4000" << QSize(150, 4000)
                          << QList<QRect>{{0, 1920, 150, 100}, {0, 2020, 100, 60}};
    QTest::newRow("很宽") << "左右拼" << "上对齐" << "4000" << "100" << QSize(4000, 100)
                          << QList<QRect>{{1875, 0, 150, 100}, {2025, 0, 100, 60}};
    // 对齐的是图片和图片，整体仍然在正中。
    QTest::newRow("很宽，右对齐") << "上下拼" << "右对齐" << "4000" << "160" << QSize(4000, 160)
                                  << QList<QRect>{{1925, 0, 150, 100}, {1975, 100, 100, 60}};
    QTest::newRow("很高，居中") << "左右拼" << "居中" << "250" << "4000" << QSize(250, 4000)
                                << QList<QRect>{{0, 1950, 150, 100}, {150, 1970, 100, 60}};
}

// 固定了尺寸时，图片按同一个比例缩放到放得下，放在正中，空处是背景颜色。
void CollageSettingsTest::canvasCanBeFixed()
{
    QFETCH(QString, arrangement);
    QFETCH(QString, alignment);
    QFETCH(QString, width);
    QFETCH(QString, height);
    QFETCH(QSize, canvas);
    QFETCH(QList<QRect>, places);
    openCollage({kWide, kNarrow});
    clickInCollage(arrangement);
    clickInCollage(alignment);
    const QImage before = copiedCollage();
    if (!width.isEmpty()) {
        clickInCollage("固定宽度");
        typeInCollage("width", width);
    }
    if (!height.isEmpty()) {
        clickInCollage("固定高度");
        typeInCollage("height", height);
    }
    const QImage expected = arranged(canvas, Qt::white,
                                     {{places[0].topLeft(), shrunk(kWide, places[0].size())},
                                      {places[1].topLeft(), shrunk(kNarrow, places[1].size())}});
    QCOMPARE(difference(copiedCollage(), expected), "");
    QCOMPARE(collage::collageWindow()->findChild<QLabel *>("size")->text(),
             QString("%1 × %2 px").arg(canvas.width()).arg(canvas.height()));

    // 取消固定以后，画布又跟着图片变。
    for (const QString &fixed : {QString("固定宽度"), QString("固定高度")}) {
        if (collageButton(fixed)->isChecked())
            clickInCollage(fixed);
    }
    QCOMPARE(difference(copiedCollage(), before), "");
}

// 自由摆时，高的图片也按比例缩放。
void CollageSettingsTest::freeTallImageKeepsRatio()
{
    const QImage tall = collagePicture({200, 300}, 2);
    openCollage({tall});
    clickInCollage("自由摆");
    clickInCollage("固定宽度");
    typeInCollage("width", "100");
    QCOMPARE(difference(copiedCollage(), shrunk(tall, {100, 150})), "");
}

// 没有固定时数字框里是现在的尺寸，不能改。勾选以后从现在的尺寸开始改。
void CollageSettingsTest::fixedSizeStartsFromCurrent()
{
    openCollage({kWide, kNarrow});
    QVERIFY(!collageField("width")->isEnabled() && !collageField("height")->isEnabled());
    QCOMPARE(collageField("width")->text(), "300");
    QCOMPARE(collageField("height")->text(), "320");
    clickInCollage("固定高度");
    QVERIFY(collageField("height")->isEnabled() && !collageField("width")->isEnabled());
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow})), "");

    // 固定了高度以后，再加入图片也不变高。
    collage::showCollage({kWide});
    QCOMPARE(copiedCollage().height(), 320);
    QCOMPARE(collageField("height")->text(), "320");
    QCOMPARE(collageField("width")->text(), QString::number(copiedCollage().width()));
}

// 没有图片时没有尺寸可以固定。固定以后把图片删光，再加入的图片仍然放进这个尺寸。
void CollageSettingsTest::emptyCollageHasNoSizeToFix()
{
    openCollage();
    const auto canFix = [this] {
        return collageButton("固定宽度")->isEnabled() || collageButton("固定高度")->isEnabled()
            || collageField("width")->isEnabled() || collageField("height")->isEnabled();
    };
    QVERIFY(!canFix());
    QCOMPARE(collageField("width")->text(), "0");
    QCOMPARE(collageField("height")->text(), "0");
    collage::showCollage({kWide});
    clickInCollage("固定宽度");
    typeInCollage("width", "150");
    QTest::mouseClick(collageCanvas(), Qt::LeftButton, {}, collageCanvas()->rect().center());
    pressInCollage(Qt::Key_Delete);
    QVERIFY(!canFix());
    QVERIFY(collageButton("固定宽度")->isChecked());
    collage::showCollage({kWide});
    QCOMPARE(copiedCollage().width(), 150);
    QVERIFY(canFix());
}

// 旁白切换选项时不经过鼠标点击，也要马上生效，每次是一步。
void CollageSettingsTest::voiceOverCanChangeOptions()
{
    openCollage({solidPicture({300, 200}, kRed), solidPicture({300, 200}, kGreen)});
    toggleByVoiceOver(collageButton("自动吸附"));
    dragGap(kRed, 4);
    QVERIFY(copiedCollage().height() > 400);

    // 宽和高的数字框能不能改。
    const auto fixed = [this] {
        return QList<bool>{collageField("width")->isEnabled(), collageField("height")->isEnabled()};
    };
    toggleByVoiceOver(collageButton("固定宽度"));
    QCOMPARE(fixed(), QList<bool>({true, false}));
    toggleByVoiceOver(collageButton("固定高度"));
    QCOMPARE(fixed(), QList<bool>({true, true}));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(fixed(), QList<bool>({true, false}));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(fixed(), QList<bool>({false, false}));
    pressInCollage(QKeySequence::Redo);
    QCOMPARE(fixed(), QList<bool>({true, false}));
    toggleByVoiceOver(collageButton("固定宽度"));
    QCOMPARE(fixed(), QList<bool>({false, false}));
}

void CollageSettingsTest::sizeIsAtLeastOnePixel()
{
    openCollage({solidPicture({300, 200}, kRed)});
    clickInCollage("固定宽度");
    clickInCollage("固定高度");
    typeInCollage("width", "0");
    typeInCollage("height", "0");
    QCOMPARE(collageField("width")->text(), "1");
    QCOMPARE(copiedCollage().size(), QSize(1, 1));
}

// 默认四边一起改。取消勾选以后各改各的，勾选和取消本身不改数值。
void CollageSettingsTest::marginsChangeTogetherOrAlone()
{
    openCollage({kWide});
    QVERIFY(collageButton("四边一起改")->isChecked());
    typeInCollage("left", "12");
    QCOMPARE(difference(copiedCollage(), arranged({324, 224}, Qt::white, {{{12, 12}, kWide}})), "");
    for (const char *name : {"top", "bottom", "left", "right"})
        QCOMPARE(collageField(name)->text(), "12");

    clickInCollage("四边一起改");
    QCOMPARE(copiedCollage().size(), QSize(324, 224));
    typeInCollage("top", "1");
    typeInCollage("bottom", "2");
    typeInCollage("left", "3");
    typeInCollage("right", "4");
    const QImage uneven = arranged({307, 203}, Qt::white, {{{3, 1}, kWide}});
    QCOMPARE(difference(copiedCollage(), uneven), "");
    clickInCollage("四边一起改");
    QCOMPARE(difference(copiedCollage(), uneven), "");
    typeInCollage("bottom", "20");
    QCOMPARE(difference(copiedCollage(), arranged({340, 240}, Qt::white, {{{20, 20}, kWide}})), "");
}

void CollageSettingsTest::backgroundFillsEmptyParts()
{
    openCollage({kWide, kNarrow});
    const QPoint empty(250, 250);
    QTest::mouseClick(colorButtons(collage::collageWindow())[2], Qt::LeftButton);
    QCOMPARE(copiedCollage().pixelColor(empty), QColor(Qt::black));
    // 自定义的颜色按 sRGB 理解，在广色域屏幕上和图片放在一起也是这个颜色。
    auto *input = openColorPicker(collage::collageWindow())->findChild<QLineEdit *>();
    input->setText("#00b42a");
    QTest::keyClick(input, Qt::Key_Return);
    QVERIFY(sameColor(mainColor(copiedCollage(), {empty}), QColor::fromRgb(0x00b42a)));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(copiedCollage().pixelColor(empty), QColor(Qt::black));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(copiedCollage().pixelColor(empty), QColor(Qt::white));
}

// 截图工具栏的样式不影响拼图窗口，选中的背景颜色外面都是灰色的圈。
void CollageSettingsTest::chosenBackgroundIsRingedInGray()
{
    openCollage({kWide, kNarrow});
    for (QAbstractButton *swatch : colorButtons(collage::collageWindow()).first(3)) {
        QTest::mouseClick(swatch, Qt::LeftButton);
        const QImage image = swatch->grab().toImage();
        const QColor ring = image.pixelColor(1, image.height() / 2);
        QVERIFY2(sameColor(ring, ui::mixed(image.pixelColor(0, 0), ui::panelColors().text, 0.588)),
                 qPrintable(swatch->toolTip() + "的圈是 " + ring.name()));
    }
}

void CollageSettingsTest::transparentCollageStaysTransparent()
{
    openCollage({kWide, kNarrow});
    QCOMPARE(colorButtons(collage::collageWindow())[0]->toolTip(), "透明");
    QTest::mouseClick(colorButtons(collage::collageWindow())[0], Qt::LeftButton);
    QCOMPARE(difference(copiedCollage(), arranged({300, 320}, Qt::transparent, {{{0, 0}, kWide}, {{0, 200}, kNarrow}})),
             "");
}

#ifdef Q_OS_MACOS
// 透明的程度完全不变，颜色稍有损失。
void CollageSettingsTest::transparentCollageCanBeSavedAsAvif()
{
    QImage half({200, 100}, QImage::Format_ARGB32);
    half.fill(QColor(40, 160, 80, 100));
    half.setColorSpace(QColorSpace::DisplayP3);
    openCollage({kWide, half});
    QTest::mouseClick(colorButtons(collage::collageWindow())[0], Qt::LeftButton);
    QSettings().setValue("output/savesDirectly", true);
    QSettings().setValue("output/imageFormat", "avif");
    pressInCollage(QKeySequence::Save);
    QThreadPool::globalInstance()->waitForDone();
    const QImage saved = readAvif(QDir(m_imageDir).entryInfoList(QDir::Files).first().filePath());
    const QImage image = copiedCollage();
    QCOMPARE(saved.convertToFormat(QImage::Format_Alpha8), image.convertToFormat(QImage::Format_Alpha8));
    QCOMPARE_LT(averageDifference(saved, image), 1);
}
#endif

// 在选色面板里拖动，经过的颜色马上看得到，关上面板以后是撤销的一步。
void CollageSettingsTest::pickingColorIsOneStep()
{
    openCollage({kWide, kNarrow});
    const auto background = [this] { return copiedCollage().pixelColor(250, 250); };
    QWidget *picker = openColorPicker(collage::collageWindow());
    auto *input = picker->findChild<QLineEdit *>();
    QList<QWidget *> gradients = input->parentWidget()->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    gradients.removeIf([input](const QWidget *widget) { return !widget->isVisible() || widget == input; });
    QWidget *field = gradients.first();
    drag(field, field->rect().center(), field->rect().topRight());
    drag(field, field->rect().topRight(), field->rect().center() + QPoint(20, 0));
    picker->close();
    const QColor picked = background();
    QVERIFY(picked != QColor(Qt::white));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(background(), QColor(Qt::white));
    pressInCollage(QKeySequence::Redo);
    QCOMPARE(background(), picked);
}

// 连续输入一个数字是一步。撤销的是拼图，光标仍然在输入框里。
void CollageSettingsTest::typedNumberIsUndoneAtOnce()
{
    openCollage({kWide, kNarrow});
    const QImage before = stackedPictures({kWide, kNarrow});
    typeInCollage("spacing", "120");
    ui::NumberField *field = collageField("spacing");
    QVERIFY(field->hasFocus());
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow}, 120)), "");
    pressInCollage(QKeySequence::Undo);
    QVERIFY(field->hasFocus());
    QCOMPARE(field->text(), "0");
    QCOMPARE(difference(copiedCollage(), before), "");
    pressInCollage(QKeySequence::Redo);
    QCOMPARE(field->text(), "120");
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow}, 120)), "");

    // 换一个输入框是另一步。
    typeInCollage("left", "5");
    typeInCollage("spacing", "7");
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(copiedCollage().size(), QSize(310, 450));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(copiedCollage().size(), QSize(300, 440));
}

// 改了又改回原来的数字，和没有改过一样。
void CollageSettingsTest::sameNumberIsNotChange()
{
    openCollage({kWide, kNarrow});
    typeInCollage("spacing", "5");
    QTest::keyClick(collageField("spacing"), Qt::Key_Backspace);
    QTest::keyClicks(collageField("spacing"), "0");
    // 换排列方式时不用确认，撤销的也是换排列方式这一步。
    clickInCollage("左右拼");
    QVERIFY(collageButton("左右拼")->isChecked());
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow})), "");
    pressInCollage(QKeySequence::Undo);
    QVERIFY(copiedCollage().isNull());
}

// 撤销以后又输入了数字，就不能再重做，输入的数字还在。
void CollageSettingsTest::typingAfterUndoDropsRedo()
{
    openCollage({kWide, kNarrow});
    typeInCollage("spacing", "7");
    pressInCollage(QKeySequence::Undo);
    QTest::keySequence(collageField("spacing"), QKeySequence::SelectAll);
    QTest::keyClicks(collageField("spacing"), "5");
    pressInCollage(QKeySequence::Redo);
    QCOMPARE(collageField("spacing")->text(), "5");
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow}, 5)), "");
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow})), "");
}

// 删空以后离开，还是删之前输入的数值。
void CollageSettingsTest::clearedFieldKeepsNumber()
{
    openCollage({kWide, kNarrow});
    typeInCollage("spacing", "25");
    ui::NumberField *field = collageField("spacing");
    // 在输入框里 Backspace 删的是数字，选中的图片还在。
    QTest::keyClick(field, Qt::Key_Backspace);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow}, 2)), "");
    QTest::keyClick(field, Qt::Key_Backspace);
    QCOMPARE(field->text(), "");
    typeInCollage("top", "3");
    QCOMPARE(field->text(), "2");
    QCOMPARE(copiedCollage().size(), QSize(306, 328));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow}, 2)), "");

    // 按回车结束输入，之后 Delete 删除图片。
    typeInCollage("spacing", "9");
    QTest::keyClick(field, Qt::Key_Return);
    QVERIFY(!field->hasFocus());
    pressInCollage(Qt::Key_Delete);
    QCOMPARE(difference(copiedCollage(), kWide), "");
}

// 选中了数字时，复制的是数字，粘贴数字也是给输入框的。
void CollageSettingsTest::fieldKeepsItsOwnText()
{
    openCollage({kWide, kNarrow});
    typeInCollage("spacing", "25");
    ui::NumberField *field = collageField("spacing");
    field->selectAll();
    pressInCollage(QKeySequence::Copy);
    QCOMPARE(QGuiApplication::clipboard()->text(), "25");
    typeInCollage("left", "0");
    collageField("left")->selectAll();
    pressInCollage(QKeySequence::Paste);
    QCOMPARE(collageField("left")->text(), "25");
    QCOMPARE(difference(copiedCollage(), arranged({350, 395}, Qt::white, {{{25, 25}, kWide}, {{25, 250}, kNarrow}})),
             "");
}

// 光标在输入框里时，粘贴图片和从访达复制的文件，仍然加进拼图。
void CollageSettingsTest::imagesCanBePastedWhileTyping()
{
    openCollage({kWide});
    typeInCollage("spacing", "5");
    QGuiApplication::clipboard()->setImage(kNarrow);
    pressInCollage(QKeySequence::Paste);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow}, 5)), "");

    QTemporaryDir directory;
    const QString path = directory.filePath("图片.png");
    QVERIFY(kNarrow.save(path));
    auto *file = new QMimeData;
    file->setUrls({QUrl::fromLocalFile(path)});
    file->setText("图片.png");
    QGuiApplication::clipboard()->setMimeData(file);
    QVERIFY(collageField("spacing")->hasFocus());
    pressInCollage(QKeySequence::Paste);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kWide, kNarrow, kNarrow}, 5)), "");
}

// 窗口最小时，设置可以滚动，每一项都是完整的，不会互相盖住。
void CollageSettingsTest::settingsFitSmallestWindow()
{
    openCollage({solidPicture({300, 200}, kRed), solidPicture({300, 200}, kGreen)});
    dragGap(kRed, 40);
    QCOMPARE(ownGapsText(), "有 1 处单独调过");
    collage::collageWindow()->resize(collage::collageWindow()->minimumSize());
    QCoreApplication::processEvents();
    const auto *panel = collage::collageWindow()->findChild<collage::SettingsPanel *>();
    const auto *area = collage::collageWindow()->findChild<QScrollArea *>();
    QVERIFY(area->verticalScrollBar()->isVisible());
    QVERIFY(!area->horizontalScrollBar()->isVisible());
    QVERIFY(onScreen(panel).right() <= onScreen(area->viewport()).right());
    QVERIFY(onScreen(collageButton("复制图片")).bottom() < collage::collageWindow()->geometry().bottom());

    QList<const QWidget *> parts;
    for (const auto *widget : panel->findChildren<QWidget *>()) {
        if (widget->isVisible() && !widget->isWindow()
            && (qobject_cast<const QLabel *>(widget) || qobject_cast<const QAbstractButton *>(widget)
                || qobject_cast<const QLineEdit *>(widget)))
            parts.append(widget);
    }
    QVERIFY(parts.size() > 20);
    for (const QWidget *part : parts) {
        QVERIFY2(onScreen(panel).contains(onScreen(part)), part->metaObject()->className());
        if (const auto *label = qobject_cast<const QLabel *>(part); label && label->wordWrap())
            QVERIFY2(label->height() >= label->heightForWidth(label->width()), qPrintable(label->text()));
        for (const QWidget *other : parts)
            QVERIFY(part == other || !onScreen(part).intersects(onScreen(other)));
    }

    const QWidget *last = colorButtons(collage::collageWindow()).last();
    QVERIFY(!onScreen(area->viewport()).contains(onScreen(last)));
    area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum());
    QVERIFY(onScreen(area->viewport()).contains(onScreen(last)));
}

static const bool registered = registerTest<CollageSettingsTest>();

#include "CollageSettingsTest.moc"
