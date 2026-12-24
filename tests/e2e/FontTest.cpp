#include "support/Fixture.h"

#include <QFontDatabase>
#include <QSettings>
#include <QWheelEvent>

// 文字工具的字体框。
class FontTest : public Fixture {
    Q_OBJECT

private slots:
    void fontCanBeChosen();
    void fontSearchIsFuzzy_data();
    void fontSearchIsFuzzy();
    void fontsHaveChineseNames();
    void fontListClosesWithoutChange();
    void fontListFitsOnScreen();
};

void FontTest::fontCanBeChosen()
{
    const QImage blank = exported();
    clickAndType({200, 200}, "Font");
    const QImage standard = exported();
    QWindow *window = m_overlay->windowHandle();
    QCOMPARE(fontBox()->text(), "系统默认");
    QVERIFY(!fontList());

    // 点开后列出全部字体，标出现在用的，直接输入就开始筛选。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QVERIFY(fontList());
    const int all = fontList()->count();
    // 第一行是系统默认。私有字体是系统界面自己用的，不列出来。
    QCOMPARE(all, 1 + std::ranges::count_if(QFontDatabase::families(), std::not_fn(&QFontDatabase::isPrivateFamily)));
    QCOMPARE(fontList()->currentRow(), 0);
    const QString family("Courier New");
    typeKeys("courier n");
    QVERIFY(fontList()->count() < all);
    QCOMPARE(fontList()->currentItem()->text(), family);
    QCOMPARE(exported(), standard);
    QTest::keyClick(window, Qt::Key_Return);
    QVERIFY(!fontList());
    QCOMPARE(fontBox()->text(), family);
    const QImage courier = exported();
    QVERIFY(courier != standard && courier != blank);
    // 筛选时打的字没有进到标注里，选完字体接着输入。滚轮调的是字号，不会换字体。
    QCOMPARE(textEditor()->toPlainText(), "Font");
    QVERIFY(textEditor()->hasFocus());
    const int size = propertyBar()->findChild<QSlider *>()->value();
    QTest::wheelEvent(window, fontBox()->mapTo(m_overlay, fontBox()->rect().center()),
                      {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(fontBox()->text(), family);
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), size + 1);
    propertyBar()->findChild<QSlider *>()->setValue(size);

    // 也可以用方向键移动，或者用鼠标点。再点开时标出的是现在的字体。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QCOMPARE(fontList()->currentItem()->text(), family);
    QVERIFY(fontList()->viewport()->rect().contains(fontList()->visualItemRect(fontList()->currentItem())));
    const int row = fontList()->currentRow();
    QTest::keyClick(window, Qt::Key_Down);
    QCOMPARE(fontList()->currentRow(), row + 1);
    QTest::keyClick(window, Qt::Key_Up);
    QTest::keyClick(window, Qt::Key_Up);
    QCOMPARE(fontList()->currentRow(), row - 1);
    const QString other = fontList()->currentItem()->text();
    QTest::keyClick(window, Qt::Key_Return);
    QCOMPARE(fontBox()->text(), other);
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    typeKeys(family);
    QTest::mouseClick(fontList()->viewport(), Qt::LeftButton, {},
                      fontList()->visualItemRect(fontList()->item(0)).center());
    QVERIFY(!fontList());
    QCOMPARE(fontBox()->text(), family);
    QCOMPARE(exported(), courier);

    // 下次截图沿用。
    openWithSelection();
    clickAndType({200, 200}, "Font");
    QCOMPARE(fontBox()->text(), family);
    QCOMPARE(changedArea(blank, exported()).size(), changedArea(blank, courier).size());
    // 可以换回系统默认。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Backspace);
    QCOMPARE(fontList()->count(), all);
    QCOMPARE(fontList()->currentRow(), 0);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Return);
    QCOMPARE(fontBox()->text(), "系统默认");
    // 框是按原来字体的高度摆放的，位置可以差一点。
    const auto cropped = [&](const QImage &image) {
        const QRect area = changedArea(blank, image).translated(-kSelection.topLeft());
        return image.copy(QRect(area.topLeft() * kScale, area.size() * kScale));
    };
    QCOMPARE(cropped(exported()), cropped(standard));
    // 设置里的字体没有安装时用默认的。
    QSettings settings;
    settings.setValue("annotation/text/fontFamily", "No Such Font");
    settings.sync();
    openWithSelection();
    clickAndType({200, 200}, "Font");
    QCOMPARE(exported(), standard);
}

void FontTest::fontSearchIsFuzzy_data()
{
    QTest::addColumn<QString>("query");
    QTest::addColumn<QString>("best");
    const qsizetype space = kTwoWordFont.indexOf(' ');
    QTest::newRow("开头，不分大小写") << kLatinFont.first(4).toUpper() << kLatinFont;
    QTest::newRow("开头的排在前面") << "times" << "Times New Roman";
    QTest::newRow("单词的开头") << "roman" << "Times New Roman";
    QTest::newRow("单词的中间") << kTwoWordFont.sliced(1, space + 1).toLower() << kTwoWordFont;
    QTest::newRow("漏掉空格") << "timesnewroman" << "Times New Roman";
    QTest::newRow("只打几个字母") << (kTwoWordFont.first(3) + kTwoWordFont.sliced(space + 1, 3)).toLower()
                                  << kTwoWordFont;
    QTest::newRow("多打空格") << "cour  new" << "Courier New";
}

void FontTest::fontSearchIsFuzzy()
{
    QFETCH(QString, query);
    QFETCH(QString, best);
    QVERIFY(openTool(toolSpec(Tool::Text)));
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    typeKeys(query);
    QCOMPARE(fontList()->currentRow(), 0);
    QCOMPARE(fontList()->currentItem()->text(), best);
}

void FontTest::fontsHaveChineseNames()
{
    const QImage blank = exported();
    clickAndType({200, 200}, "字体");
    const QImage standard = exported();
    // 一种字体只占一行。有中文名的显示中文名，右边是英文名；其他的只显示英文名。
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    const auto rows = [&](const QString &name) { return fontList()->findItems(name, Qt::MatchExactly); };
    const auto hasTextOnRight = [&](const QString &name) {
        fontList()->scrollToItem(rows(name).first());
        const QRect row = fontList()->visualItemRect(rows(name).first());
        const QImage image = fontList()->viewport()->grab(row.adjusted(row.width() * 3 / 5, 0, -6, 0)).toImage();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixel(x, y) != image.pixel(0, 0))
                    return true;
            }
        }
        return false;
    };
    QCOMPARE(rows(kSongName).size(), 1);
    QVERIFY(rows(kSongFont).isEmpty());
    QVERIFY(hasTextOnRight(kSongName));
    for (const QString &name : {QString("Courier New"), kLatinFont}) {
        QCOMPARE(rows(name).size(), 1);
        QVERIFY(!hasTextOnRight(name));
    }

    // 中文名和英文名都能搜到同一行，中文用输入法输入。
    typeKeys(kSongFont.section(' ', 0, 0).toLower());
    QCOMPARE(fontList()->item(0)->text(), kSongName);
    QCOMPARE(fontList()->item(1)->text(), kOtherSongName);
    fontBox()->selectAll();
    typeText(kOtherSongName.first(1) + kOtherSongName.last(1));
    QCOMPARE(fontList()->count(), 1);
    fontBox()->selectAll();
    typeText("宋体");
    QCOMPARE(fontList()->count(), 2);
    QCOMPARE(fontList()->currentItem()->text(), kSongName);
    QTest::keyClick(m_overlay->windowHandle(), Qt::Key_Return);
    QCOMPARE(fontBox()->text(), kSongName);
    const QImage songti = exported();
    QVERIFY(songti != standard && songti != blank);

    // 下次截图沿用，再点开时标出的是它。
    openWithSelection();
    clickAndType({200, 200}, "字体");
    QCOMPARE(fontBox()->text(), kSongName);
    QCOMPARE(changedArea(blank, exported()).size(), changedArea(blank, songti).size());
    QTest::mouseClick(fontBox(), Qt::LeftButton);
    QCOMPARE(fontList()->currentItem()->text(), kSongName);
}

void FontTest::fontListClosesWithoutChange()
{
    clickAndType({200, 200}, "Font");
    const QImage before = exported();
    QWindow *window = m_overlay->windowHandle();
    const auto openAndType = [&](const QString &query) {
        QTest::mouseClick(fontBox(), Qt::LeftButton);
        typeKeys(query);
    };
    const auto unchanged = [&] {
        return !fontList() && fontBox()->text() == "系统默认" && textEditor() && textEditor()->hasFocus()
            && exported() == before;
    };
    // 没有匹配的字体时给出提示，回车和点这行提示都不起作用。
    openAndType("zzqqzz");
    QCOMPARE(fontList()->count(), 1);
    QCOMPARE(fontList()->item(0)->text(), "没有匹配的字体");
    QTest::keyClick(window, Qt::Key_Return);
    QTest::mouseClick(fontList()->viewport(), Qt::LeftButton, {},
                      fontList()->visualItemRect(fontList()->item(0)).center());
    QVERIFY(fontList());
    // Esc 只收起列表，不结束编辑，也不退出截图。
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(unchanged());

    // 展开列表时三级菜单立即收起，之后鼠标经过描边的图标也不展开，两个菜单不会叠在一起。
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    openAndType("cour");
    QVERIFY(!outlineMenu());
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(!outlineMenu());
    // 在列表里滚动到头以后，也不会改字号。
    const int size = propertyBar()->findChild<QSlider *>()->value();
    for (int i = 0; i < 3; ++i) {
        QTest::wheelEvent(window, fontList()->mapTo(m_overlay, fontList()->rect().center()),
                          {0, QWheelEvent::DefaultDeltasPerStep});
    }
    QVERIFY(fontList());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), size);
    // 点二级菜单的空白处、点正在编辑的文字，都收起列表，接着输入。
    QTest::mouseClick(propertyBar(), Qt::LeftButton, {}, {1, 1});
    QVERIFY(unchanged());
    openAndType("cour");
    QTest::mouseClick(textEditor()->viewport(), Qt::LeftButton, {}, {5, 5});
    QVERIFY(unchanged());
    // 点右边的箭头展开，再点一次收起。
    auto *arrow = fontBox()->findChild<QToolButton *>();
    QTest::mouseClick(arrow, Qt::LeftButton);
    QVERIFY(fontList());
    QTest::mouseClick(arrow, Qt::LeftButton);
    QVERIFY(unchanged());
    // 用滚轮改字号时也收起。
    openAndType("cour");
    QTest::wheelEvent(window, {200, 300}, {0, QWheelEvent::DefaultDeltasPerStep});
    QVERIFY(!fontList());
    QVERIFY(textEditor()->hasFocus());

    // 没有在编辑文字时，收起后按键回到截图窗口。换工具时列表一起收起。
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(!textEditor());
    openAndType("cour");
    QTest::keyClick(window, Qt::Key_Escape);
    QVERIFY(!fontList() && !m_overlay->focusWidget());
    openAndType("cour");
    QVERIFY(openTool(toolSpec(Tool::Highlighter)));
    QVERIFY(!fontList() && !m_overlay->focusWidget());
}

void FontTest::fontListFitsOnScreen()
{
    // 下面放得下时在二级菜单下面展开，放不下时在上面。左边都和字体框对齐。
    for (const auto &[selection, below] :
         {std::pair(QRect(100, 50, 600, 150), true), std::pair(QRect(100, 100, 600, 400), false)}) {
        open({plainFrame()});
        drag(m_overlay, selection.topLeft(), selection.bottomRight());
        QVERIFY(openTool(toolSpec(Tool::Text)));
        QTest::mouseClick(fontBox(), Qt::LeftButton);
        const auto check = [&, below = below] {
            const QRect list = fontList()->geometry();
            QCOMPARE(list.x(), fontBox()->mapTo(m_overlay, QPoint()).x());
            QVERIFY(m_overlay->rect().contains(list));
            const int gap = below ? list.top() - propertyBar()->geometry().bottom()
                                  : propertyBar()->geometry().top() - list.bottom();
            QCOMPARE(gap, 5);
        };
        check();
        const int height = fontList()->height();
        QVERIFY(height < 260);
        // 露出来的都是完整的行。
        QCOMPARE(fontList()->visualItemRect(fontList()->item(7)).bottom(), fontList()->viewport()->rect().bottom());
        // 匹配的字体少时列表跟着变矮，仍然贴着二级菜单。
        typeKeys("timesnewroman");
        QVERIFY(fontList()->height() < height);
        check();
    }
}

static const bool registered = registerTest<FontTest>();

#include "FontTest.moc"
