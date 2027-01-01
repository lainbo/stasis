#include "support/Fixture.h"

#include <QAction>
#include <QMenu>
#include <QSettings>

namespace {

// 序号的样式在二级菜单里的位置。
constexpr int kFilledNumber = 0;

constexpr int kOutlinedNumber = 2;

constexpr int kPlainNumber = 3;

} // namespace

// 序号工具。
class NumberTest : public Fixture {
    Q_OBJECT

private slots:
    void numbersCountUp();
    void numbersCanStartAnywhere();
    void numberInputKeepsKeysToItself();
    void numberingCanBeChosen_data();
    void numberingCanBeChosen();
    void numberingChangesSelectedAndLaterNumbers();
    void deletedNumberIsFilledIn();
    void undoGivesNumberBack();
    void numbersIgnoreOtherScreens();
    void numbersStayReadable();

private:
    // 二级菜单里选数字类型的按钮。
    QToolButton *numberingButton() const { return propertyBar()->findChild<QToolButton *>("numbering"); }
    // 从数字类型的菜单里选 text。
    void chooseNumbering(const QString &text);
    // 重新截图，把每个数字放在指定的位置，返回导出的图片。
    QImage numbersPlacedAt(const QList<std::pair<QString, QPoint>> &numbers);
};

void NumberTest::chooseNumbering(const QString &text)
{
    QTest::mouseClick(numberingButton(), Qt::LeftButton);
    QMenu *menu = numberingButton()->menu();
    QVERIFY(QTest::qWaitFor([&] { return menu->isVisible(); }));
    const QList<QAction *> actions = menu->actions();
    const auto action = std::ranges::find(actions, text, &QAction::text);
    QVERIFY2(action != actions.end(), qPrintable(text));
    menu->setActiveAction(*action);
    QTest::keyClick(menu, Qt::Key_Return);
    m_view->activateWindow();
    QCOMPARE(numberingButton()->text(), text);
}

QImage NumberTest::numbersPlacedAt(const QList<std::pair<QString, QPoint>> &numbers)
{
    openWithSelection();
    if (!openTool(toolSpec(Tool::Number)))
        return {};
    for (const auto &[number, pos] : numbers) {
        typeNextNumber(number);
        clickView(pos);
    }
    return exported();
}

// 点一下放一个，数字自动加 1。
void NumberTest::numbersCountUp()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(40);
    QCOMPARE(nextNumberInput()->text(), "1");
    for (int i = 0; i < 4; ++i) {
        const QPoint pos(160 + i * 100, 200);
        const QImage before = exported();
        // 按下时就显示，松开之前跟着鼠标移动。
        QTest::mousePress(m_overlay, Qt::LeftButton, {}, pos - QPoint(0, 60));
        QVERIFY(exported() != before);
        QTest::mouseMove(m_overlay, pos);
        QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, pos);
        QCOMPARE(nextNumberInput()->text(), QString::number(i + 2));
        // 数字的正中在点的地方。
        const QPoint center = changedArea(before, exported()).center();
        QVERIFY((center - pos).manhattanLength() <= 2);
    }
    QVERIFY(exported() != blank);
    // 点已有的序号是选中它，不会放新的。
    clickView({260, 200});
    QCOMPARE(nextNumberInput()->text(), "5");
    QCOMPARE(recognizedText(), "1 2 3 4");
}

// 中途可以改成别的数字，之后从它开始加。只对这次截图有效，下次又从 1 开始。
void NumberTest::numbersCanStartAnywhere()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(40);
    // 单独的 0 很像字母 O，识别成哪个随颜色变，用默认的红色时会认成 O，所以用蓝色。
    QTest::mouseClick(colorButtons()[3], Qt::LeftButton);
    typeNextNumber("0");
    clickView({140, 200});
    clickView({220, 200});
    clickView({300, 200});
    QCOMPARE(nextNumberInput()->text(), "3");
    // 刚放下的序号还选中着，改的只是下一个。
    const QImage placed = exported();
    typeNextNumber("10");
    QCOMPARE(difference(exported(), placed), "");
    clickView({400, 200});
    clickView({520, 200});
    QCOMPARE(nextNumberInput()->text(), "12");
    // 收起工具再打开，接着往下数。
    closeTool();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "12");
    QCOMPARE(recognizedText(), "0 1 2 10 11");

    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");
    // 样式和大小仍然沿用上次的。
    QVERIFY(variantButtons()[kPlainNumber]->isChecked());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 40);
}

void NumberTest::numberInputKeepsKeysToItself()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({200, 200});
    const QImage placed = exported();
    QTest::mouseClick(nextNumberInput(), Qt::LeftButton);
    QTest::keyClicks(nextNumberInput(), "25");
    // delete 删的是数字，删空时下一个保持不变。
    QTest::keyClick(nextNumberInput(), Qt::Key_Backspace);
    QTest::keyClick(nextNumberInput(), Qt::Key_Backspace);
    QCOMPARE(difference(exported(), placed), "");
    // 不按回车，直接点截图也生效。
    clickView({300, 200});
    QVERIFY(!nextNumberInput()->hasFocus());
    QCOMPARE(nextNumberInput()->text(), "3");
    QCOMPARE(difference(exported(), numbersPlacedAt({{"1", {200, 200}}, {"2", {300, 200}}})), "");
}

void NumberTest::numberingCanBeChosen_data()
{
    QTest::addColumn<QString>("numbering");
    QTest::addColumn<QStringList>("starts");
    QTest::addColumn<QString>("expected");
    QTest::newRow("阿拉伯数字") << "1.2.3" << QStringList{"9", "10", "128"} << "9 10 128";
    QTest::newRow("罗马数字") << "I.II.III" << QStringList{"4", "28", "49"} << "IV XXVIII XLIX";
    // 26 个字母用完以后接着是两个字母的。罗马数字和字母没有 0，仍然写成 0。
    QTest::newRow("小写字母") << "a.b.c" << QStringList{"2", "52", "28"} << "b az ab";
    QTest::newRow("大写字母") << "A.B.C" << QStringList{"0", "2", "28"} << "0 B AB";
    QTest::newRow("汉字，两位以内") << "一.二.三" << QStringList{"0", "10", "12", "20"} << "零 十 十二 二十";
    QTest::newRow("汉字，三位") << "一.二.三" << QStringList{"101", "110", "234"} << "一百零一 一百一十 二百三十四";
}

void NumberTest::numberingCanBeChosen()
{
    QFETCH(QString, numbering);
    QFETCH(QStringList, starts);
    QFETCH(QString, expected);
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(numberingButton()->text(), "1.2.3");
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(32);
    chooseNumbering(numbering);
    for (int i = 0; i < starts.size(); ++i) {
        typeNextNumber(starts[i]);
        clickView({180 + i * 340 / int(starts.size() - 1), 200});
    }
    // 识别结果里，同一行的几个数字之间有没有空格取决于离得多远。
    QCOMPARE(recognizedText().remove(' '), expected.remove(' '));

    // 类型和其他样式一样，下次截图沿用。
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(numberingButton()->text(), numbering);
    // 设置里的类型不存在时用默认的。
    QSettings settings;
    settings.setValue("annotation/number/numbering", 99);
    settings.sync();
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(numberingButton()->text(), "1.2.3");
}

// 和颜色、粗细一样，改的是选中的序号和之后放的，已经放好的其他序号不变。
void NumberTest::numberingChangesSelectedAndLaterNumbers()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    variantButtons()[kPlainNumber]->click();
    propertyBar()->findChild<QSlider *>()->setValue(40);
    clickView({160, 200});
    clickView({300, 200});
    QVERIFY(repaintsEverythingChangedBy([&] { chooseNumbering("A.B.C"); }));
    clickView({440, 200});
    // 点选已有的序号，二级菜单换成它的类型。
    clickView({160, 200});
    QCOMPARE(numberingButton()->text(), "1.2.3");
    QCOMPARE(recognizedText(), "1 B C");
}

// 删掉中间的序号，后面连着的往前补。中途改过开始数字时，前后各算各的。
void NumberTest::deletedNumberIsFilledIn()
{
    const auto place = [](int i) { return QPoint(150 + i * 60, 200); };
    const auto remove = [&](int i) {
        clickView(place(i));
        QVERIFY(repaintsEverythingChangedBy([&] { QTest::keyClick(m_overlay, Qt::Key_Backspace); }));
    };
    const auto undo = [this] { QTest::keySequence(m_overlay, QKeySequence::Undo); };
    const auto redo = [this] { QTest::keySequence(m_overlay, QKeySequence::Redo); };
    QVERIFY(openTool(toolSpec(Tool::Number)));
    for (int i = 0; i < 4; ++i)
        clickView(place(i));
    const QImage four = exported();
    remove(1);
    const QImage three = exported();
    QCOMPARE(nextNumberInput()->text(), "4");
    // 补号和删除是一步，撤销后全部回到原来的数字。
    QVERIFY(repaintsEverythingChangedBy(undo));
    QCOMPARE(difference(exported(), four), "");
    QCOMPARE(nextNumberInput()->text(), "5");
    redo();
    QCOMPARE(difference(exported(), three), "");
    QCOMPARE(nextNumberInput()->text(), "4");
    // 已经准备好的开始数字不受删除影响。
    typeNextNumber("10");
    remove(3);
    QCOMPARE(nextNumberInput()->text(), "10");
    undo();
    clickView(place(4));
    clickView(place(5));
    clickView(place(6));
    remove(0);
    const QImage grouped = exported();
    QCOMPARE(nextNumberInput()->text(), "13");
    remove(4);
    const QImage tail = exported();
    QCOMPARE(nextNumberInput()->text(), "12");
    // 最后一组删光以后，仍然从它开始的数字接着放。
    remove(5);
    remove(6);
    QCOMPARE(nextNumberInput()->text(), "10");

    // 又从 1 数了一组时，删掉第一组里的，第二组不变。
    openWithSelection();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    for (int i = 0; i < 6; ++i) {
        if (i == 3)
            typeNextNumber("1");
        clickView(place(i));
    }
    remove(1);
    const QImage restarted = exported();
    QCOMPARE(nextNumberInput()->text(), "4");
    QCOMPARE(difference(restarted,
                        numbersPlacedAt(
                            {{"1", place(0)}, {"2", place(2)}, {"1", place(3)}, {"2", place(4)}, {"3", place(5)}})),
             "");

    QCOMPARE(difference(three, numbersPlacedAt({{"1", place(0)}, {"2", place(2)}, {"3", place(3)}})), "");
    QCOMPARE(difference(grouped,
                        numbersPlacedAt(
                            {{"1", place(2)}, {"2", place(3)}, {"10", place(4)}, {"11", place(5)}, {"12", place(6)}})),
             "");
    QCOMPARE(difference(tail, numbersPlacedAt({{"1", place(2)}, {"2", place(3)}, {"10", place(5)}, {"11", place(6)}})),
             "");
}

// 撤销以后，下一个数字也退回去，包括刚改过的开始数字。
void NumberTest::undoGivesNumberBack()
{
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({200, 200});
    clickView({260, 200});
    typeNextNumber("10");
    clickView({320, 200});
    const QImage placed = exported();
    QCOMPARE(nextNumberInput()->text(), "11");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "10");
    clickView({320, 200});
    QCOMPARE(difference(exported(), placed), "");
    clickButton(toolbar(), "撤销");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "2");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "1");
    for (int i = 0; i < 3; ++i)
        clickButton(toolbar(), "重做");
    QCOMPARE(nextNumberInput()->text(), "11");
    QCOMPARE(difference(exported(), placed), "");

    // 删光以后重新框选，从看到的数字开始，之前的步骤都忘掉。
    for (int i = 0; i < 2; ++i)
        clickButton(toolbar(), "撤销");
    clickView({200, 200});
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(nextNumberInput()->text(), "1");
    typeNextNumber("7");
    QTest::mouseClick(m_overlay, Qt::RightButton, {}, {250, 200});
    QVERIFY(!m_overlay->hasSelection());
    drag(m_overlay, kSelection.topLeft(), kSelection.bottomRight());
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "7");
    clickView({200, 200});
    QCOMPARE(nextNumberInput()->text(), "8");
    clickButton(toolbar(), "撤销");
    QCOMPARE(nextNumberInput()->text(), "7");
}

// 误点没有选区的屏幕，不占用数字。
void NumberTest::numbersIgnoreOtherScreens()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
    QVERIFY(openTool(toolSpec(Tool::Number)));
    clickView({200, 200});
    QTest::mouseClick(secondOverlay(), Qt::LeftButton, {}, {300, 300});
    QCOMPARE(nextNumberInput()->text(), "2");
    clickView({300, 200});
    QCOMPARE(nextNumberInput()->text(), "3");
    // 删光以后改到那块屏幕上框选，仍然从 1 开始。
    for (int i = 0; i < 2; ++i) {
        clickView({200 + i * 100, 200});
        QTest::keyClick(m_overlay, Qt::Key_Backspace);
    }
    QTest::mouseClick(secondOverlay(), Qt::LeftButton, {}, {400, 400});
    closeTool();
    drag(secondOverlay(), {100, 80}, {600, 380});
    m_view = secondOverlay();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    QCOMPARE(nextNumberInput()->text(), "1");
    QTest::mouseClick(m_view, Qt::LeftButton, {}, {200, 200});
    QCOMPARE(nextNumberInput()->text(), "2");
}

// 数字多时底色变宽，浅色的底配深色的字。
void NumberTest::numbersStayReadable()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Number)));
    propertyBar()->findChild<QSlider *>()->setValue(18);
    for (int variant = 0; variant < variantButtons().size(); ++variant) {
        variantButtons()[variant]->click();
        const auto placed = [&](const QString &number) {
            typeNextNumber(number);
            clickView({300, 200});
            const QImage image = exported();
            QTest::keyClick(m_overlay, Qt::Key_Backspace);
            return image;
        };
        const QSize one = changedArea(blank, placed("1")).size();
        const QSize three = changedArea(blank, placed("888")).size();
        QVERIFY(three.width() > three.height() + 5);
        if (variant != kPlainNumber) {
            QCOMPARE(one.width(), one.height());
            // 空心圆形的线条占了里面的地方，两位数时就要变宽。
            if (variant != kOutlinedNumber)
                QCOMPARE(changedArea(blank, placed("88")).size(), one);
            QCOMPARE(three.height(), one.height());
        }
    }
    variantButtons()[kFilledNumber]->click();
    typeNextNumber("8");
    clickView({300, 200});
    const auto countOf = [&](const QColor &color) {
        const QImage image = exported();
        return std::ranges::count_if(changedPixels(blank, image),
                                     [&](const QPoint &pixel) { return image.pixelColor(pixel) == color; });
    };
    // 空心圆形里，几个数字都不碰到边线：从边线出发，沿着有颜色的像素走不到数字上。
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    variantButtons()[kOutlinedNumber]->click();
    typeNextNumber("888");
    clickView({300, 200});
    const QImage outlined = exported();
    QSet<QPoint> inked;
    for (const QPoint &pixel : changedPixels(blank, outlined)) {
        if (outlined.pixelColor(pixel) != Qt::white)
            inked.insert(pixel);
    }
    QList<QPoint> border{*std::ranges::min_element(inked, {}, &QPoint::x)};
    inked.remove(border.first());
    while (!border.isEmpty()) {
        const QPoint pixel = border.takeLast();
        for (const QPoint &step : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
            if (inked.remove(pixel + step))
                border.append(pixel + step);
        }
    }
    QVERIFY(!inked.isEmpty());
    const auto [left, right] = std::ranges::minmax(inked, {}, &QPoint::x);
    QVERIFY(right.x() - left.x() > 28 * kScale);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    variantButtons()[kFilledNumber]->click();
    clickView({300, 200});

    // 依次是红、白、黑色的底。
    QVERIFY(countOf(Qt::white) > 50);
    QTest::mouseClick(colorButtons()[4], Qt::LeftButton);
    QVERIFY(countOf(Qt::white) > countOf(Qt::black));
    QVERIFY(countOf(Qt::black) > 50);
    QTest::mouseClick(colorButtons()[5], Qt::LeftButton);
    QVERIFY(countOf(Qt::black) > countOf(Qt::white));
    QVERIFY(countOf(Qt::white) > 50);
}

static const bool registered = registerTest<NumberTest>();

#include "NumberTest.moc"
