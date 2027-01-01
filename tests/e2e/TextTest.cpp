#include "support/Fixture.h"

#include "annotation/Style.h"
#include "ui/Colors.h"

#include <QApplication>
#include <QClipboard>
#include <QColorTransform>
#include <QCursor>
#include <QInputMethodEvent>
#include <QMimeData>
#include <QSignalSpy>
#include <QTextCharFormat>
#include <QWheelEvent>

namespace {

const QString kLongText = QStringLiteral("这一段文字很长，一行放不下，到了边上要自动换行 and long words wrap too");

} // namespace

// 文字工具。
class TextTest : public Fixture {
    Q_OBJECT

private slots:
    void textIsTypedAtClick();
    void textInDraggedBoxWraps();
    void textStaysInsideSelection_data();
    void textStaysInsideSelection();
    void draggedBoxIsKeptInsideSelection();
    void textMakesRoomAsItGrows();
    void textCanBeSelectedAndEditedAgain();
    void clickAfterTextOnlyDeselects();
    void blankTextIsDiscarded();
    void textBoxCanBeResized();
    void textKeepsEditingWhileStyleChanges();
    void outlineMenuOpensOnHover();
    void outlineMenuStaysWhileInUse();
    void outlineCanBeChanged();
    void textKeysStayInEditor();
    void composingTextIsShown();
    void textEditingEndsWithSelection();
    void selectionReachesUnseenText();
};

void TextTest::textIsTypedAtClick()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    const QPoint point(250, 200);
    QVERIFY(openTool(toolSpec(Tool::Text)));
    // 默认字号是 20，鼠标在能输入的地方是文字指针。
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), 20);
    hover(m_overlay, point);
    QCOMPARE(m_overlay->cursor().shape(), Qt::IBeamCursor);

    const QImage untouched = shown();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, point);
    QTextEdit *editor = textEditor();
    QVERIFY(editor && editor->hasFocus());
    // 还没输入时看得到框和手柄，截图里没有它们。光标在点击的位置。
    QVERIFY(shown() != untouched);
    QCOMPARE(exported(), blank);
    const QPoint caret = editor->viewport()->mapTo(m_overlay, editor->cursorRect().center());
    QVERIFY2((caret - point).manhattanLength() <= 4, qPrintable(QStringLiteral("%1,%2").arg(caret.x()).arg(caret.y())));

    // 回车换行，不会复制截图。
    typeText("第一行");
    const QRect oneLine = changedArea(blank, exported());
    QTest::keyClick(editor, Qt::Key_Return);
    QTest::keyClicks(editor, "line 2");
    QCOMPARE(finished.count(), 0);
    const QImage typing = exported();
    QVERIFY(changedArea(blank, typing).height() > oneLine.height() * 3 / 2);

    // 第一次按 Esc 只结束输入，画出来的内容不变，文字仍然选中，按 delete 删除。
    QTest::keyClick(editor, Qt::Key_Escape);
    QVERIFY(!textEditor());
    QCOMPARE(finished.count(), 0);
    QCOMPARE(exported(), typing);
    const auto count = [&](const QColor &wanted) {
        const QColor color = ui::fromSRgb(QColorSpace::DisplayP3).map(wanted);
        return std::ranges::count_if(changedPixels(blank, typing),
                                     [&](const QPoint &pixel) { return sameColor(typing.pixelColor(pixel), color); });
    };
    // 红字，四周有白色描边。
    QVERIFY(count(ui::kRed) > 200);
    QVERIFY(count(Qt::white) > 200);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);
    QCOMPARE(exported(), blank);
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

void TextTest::textInDraggedBoxWraps()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Text)));
    const QRect box(250, 120, 200, 200);
    // 拖的时候就看得到框。
    const QImage untouched = shown();
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, box.topLeft());
    QTest::mouseMove(m_overlay, box.topLeft() + QPoint(200, 200));
    QVERIFY(shown() != untouched);
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, box.topLeft() + QPoint(200, 200));
    QVERIFY(textEditor());

    typeText(kLongText);
    const QRect wrapped = changedArea(blank, exported());
    QVERIFY(box.contains(wrapped));
    QVERIFY(wrapped.width() > box.width() * 3 / 4);
    QVERIFY(wrapped.height() > 60);
    // 没有空格的长串也换行。
    typeText(QString(60, 'w'));
    QVERIFY(changedArea(blank, exported()).right() <= box.right());
    // 内容比框高时框往下长，宽度不变。
    typeText(kLongText);
    const QRect taller = changedArea(blank, exported());
    QVERIFY(taller.bottom() > box.bottom());
    QVERIFY(taller.left() >= box.left() && taller.right() <= box.right());
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 拖的过程中滚动滚轮改字号，框还是拖动的范围。
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, box.topLeft());
    QTest::mouseMove(m_overlay, box.center());
    QTest::wheelEvent(m_overlay->windowHandle(), box.center(), {0, QWheelEvent::DefaultDeltasPerStep});
    QTest::mouseMove(m_overlay, box.topLeft() + QPoint(200, 200));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, box.topLeft() + QPoint(200, 200));
    typeText(kLongText);
    const QRect scrolled = changedArea(blank, exported());
    QVERIFY(box.contains(scrolled) && scrolled.left() < box.left() + 20 && scrolled.top() < box.top() + 30);
}

void TextTest::textStaysInsideSelection_data()
{
    QTest::addColumn<QPoint>("point");
    const int right = kSelection.x() + kSelection.width();
    const int bottom = kSelection.y() + kSelection.height();
    QTest::newRow("左边") << QPoint(kSelection.x() + 10, 200);
    QTest::newRow("中间") << kSelection.center();
    QTest::newRow("右边缘") << QPoint(right - 12, 200);
    QTest::newRow("下边缘") << QPoint(200, bottom - 10);
    QTest::newRow("右下角") << QPoint(right - 10, bottom - 10);
    QTest::newRow("上边缘") << QPoint(200, kSelection.y() + 8);
    QTest::newRow("选区外") << QPoint(right + 100, 200);
}

void TextTest::textStaysInsideSelection()
{
    QFETCH(QPoint, point);
    const QImage blank = exported();
    clickAndType(point, {});
    // 一个字一个字输入，输入框始终整个在选区里。
    for (const QChar &character : kLongText) {
        typeText(character);
        const QRect editor(textEditor()->mapTo(m_overlay, QPoint()), textEditor()->size());
        QVERIFY(kSelection.contains(editor));
    }
    const QRect text = changedArea(blank, exported());
    // 贴着边缘时也不会挤成一列，至少能放下 8 个字。
    QVERIFY2(text.width() >= 160, qPrintable(QString::number(text.width())));

    // 把选区拖大，露不出被截掉的部分：文字本来就完整。
    closeTool();
    const QImage before = exported();
    const QPoint corner(kSelection.x() + kSelection.width(), kSelection.y() + kSelection.height());
    drag(m_overlay, corner, corner + QPoint(80, 80));
    QCOMPARE(exported().copy(before.rect()), before);
    QImage plain(exported().size(), exported().format());
    plain.fill(Qt::white);
    plain.setColorSpace(exported().colorSpace());
    QCOMPARE(changedArea(plain, exported()), text);
}

void TextTest::draggedBoxIsKeptInsideSelection()
{
    const QImage blank = exported();
    const int right = kSelection.x() + kSelection.width();
    QVERIFY(openTool(toolSpec(Tool::Text)));
    // 大部分在选区里：左边不动，在选区的边上换行。
    drag(m_overlay, {right - 300, 150}, {right + 100, 200});
    typeText(kLongText);
    QRect text = changedArea(blank, exported());
    QVERIFY(text.left() >= right - 300 && text.left() < right - 280);
    QVERIFY(text.right() < right && text.width() > 240);
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 只有窄窄一条在选区里：整个框往里挪，宽度够输入。
    drag(m_overlay, {right - 20, 150}, {right + 200, 200});
    typeText(kLongText);
    text = changedArea(blank, exported());
    QVERIFY(text.right() < right && text.width() >= 160);
}

void TextTest::textMakesRoomAsItGrows()
{
    const QImage blank = exported();
    const int right = kSelection.x() + kSelection.width();
    clickAndType({right - 120, 200}, "一二");
    const int left = changedArea(blank, exported()).left();
    // 右边放得下时位置不动，放不下以后往左让，删短了又回到点击的地方。
    typeText("三四五六七八");
    QVERIFY(changedArea(blank, exported()).left() < left);
    for (int i = 0; i < 6; ++i)
        QTest::keyClick(textEditor(), Qt::Key_Backspace);
    QCOMPARE(changedArea(blank, exported()).left(), left);
    // 行尾的空格也占位置，光标不会跑到框外面。
    QTest::keyClicks(textEditor(), "          ");
    QVERIFY(textEditor()->viewport()->rect().contains(textEditor()->cursorRect()));
    QCOMPARE(textEditor()->toPlainText(), "一二          ");
    QVERIFY(textEditor()->width() > 80);
}

void TextTest::textCanBeSelectedAndEditedAgain()
{
    const QImage blank = exported();
    clickAndType({200, 150}, "可以修改");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage typed = exported();
    const QPoint onText = changedArea(blank, typed).center();
    closeTool();

    // 没有选工具时点一下选中，拖动移动，都不会进入编辑。
    drag(m_overlay, onText, onText + QPoint(60, 40));
    QVERIFY(!textEditor());
    QCOMPARE(changedArea(blank, exported()), changedArea(blank, typed).translated(60, 40));
    drag(m_overlay, onText + QPoint(60, 40), onText);
    QCOMPARE(exported(), typed);

    // 选中后再点一下进入编辑，手抖一点也算点击，文字不会跟着挪。
    drag(m_overlay, onText, onText + QPoint(2, 1));
    QVERIFY(textEditor());
    QCOMPARE(exported(), typed);
    QTest::keyClick(textEditor(), Qt::Key_End, Qt::ControlModifier);
    typeText("了");
    QVERIFY(changedArea(blank, exported()).width() > changedArea(blank, typed).width());
    // 编辑时按住框的边拖动，整个框移动，接着还能输入。
    const QRect editor(textEditor()->mapTo(m_overlay, QPoint()), textEditor()->size());
    const QPoint edge(editor.left() + editor.width() / 4, editor.top() - 5);
    const QRect before = changedArea(blank, exported());
    drag(m_overlay, edge, edge + QPoint(30, 20));
    QCOMPARE(changedArea(blank, exported()), before.translated(30, 20));
    QVERIFY(textEditor() && textEditor()->hasFocus());
    QCOMPARE(textEditor()->mapTo(m_overlay, QPoint()), editor.topLeft() + QPoint(30, 20));
    // 只是点一下框的边也不影响输入。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, edge + QPoint(30, 20));
    QVERIFY(textEditor() && textEditor()->hasFocus());

    // 没选工具时，在空白处点一下只结束编辑，选区还在。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {40, 500});
    QVERIFY(!textEditor());
    QVERIFY(m_overlay->hasSelection());
    QCOMPARE(changedArea(blank, exported()), before.translated(30, 20));

    // 再次编辑时光标还是文字的颜色，选中的文字透过底色看得清。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, onText + QPoint(30, 20));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, onText + QPoint(30, 20));
    QVERIFY(textEditor());
    const QImage image = exported();
    const QList<QPoint> glyphs = changedPixels(blank, image);
    const auto solid = std::ranges::find_if(glyphs, [&](const QPoint &pixel) {
        const auto color = ui::fromSRgb(QColorSpace::DisplayP3).map(ui::kRed);
        return sameColor(image.pixelColor(pixel), color);
    });
    QVERIFY(solid != glyphs.end());
    const QPoint onGlyph = *solid + kSelection.topLeft() * kScale;
    const QPoint beside = QPoint(onGlyph.x(), textEditor()->mapTo(m_overlay, QPoint(0, 1)).y() * kScale);
    QTest::keySequence(textEditor(), QKeySequence::SelectAll);
    const QImage highlighted = shown();
    QVERIFY(highlighted.pixelColor(beside) != QColor(Qt::white));
    QVERIFY2(highlighted.pixelColor(beside).green() - highlighted.pixelColor(onGlyph).green() > 60,
             qPrintable(highlighted.pixelColor(beside).name() + highlighted.pixelColor(onGlyph).name()));
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {40, 500});

    // 双击直接进入编辑，不会复制截图。
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    doubleClick(m_overlay, onText + QPoint(30, 20));
    QVERIFY(textEditor());
    QCOMPARE(finished.count(), 0);
}

void TextTest::clickAfterTextOnlyDeselects()
{
    const QImage blank = exported();
    clickAndType({200, 150}, "第一段");
    const QImage first = exported();
    // 点空白处结束编辑，不会冒出第二个输入框。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QVERIFY(!textEditor());
    QCOMPARE(exported(), first);
    // 再点一下才放下一段。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QVERIFY(textEditor());
    typeText("第二段");
    const QImage second = exported();
    // 正在编辑时可以直接拖出下一个框。
    drag(m_overlay, {150, 200}, {350, 260});
    QVERIFY(textEditor());
    QCOMPARE(exported(), second);
    typeText("第三段");
    QVERIFY(exported() != second);

    // 点另一段文字，选中它，三段都还在。
    const QImage all = exported();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, changedArea(blank, first).center());
    QVERIFY(!textEditor());
    QCOMPARE(exported(), all);
    // 直接点进第三段时先选中，再点才编辑。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {180, 218});
    QVERIFY(!textEditor());
}

void TextTest::blankTextIsDiscarded()
{
    clickAndType({200, 150}, "  ");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    // 没有内容的框不留下看不见的标注。
    closeTool();
    const QImage untouched = shown();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {205, 150});
    QCOMPARE(shown(), untouched);

    // 换工具时也一样，有内容的留下。
    const QImage blank = exported();
    clickAndType({200, 150}, "留下");
    const QImage typed = exported();
    QVERIFY(typed != blank);
    QVERIFY(openTool(toolSpec(Tool::Line)));
    QVERIFY(!textEditor());
    QCOMPARE(exported(), typed);
}

void TextTest::textBoxCanBeResized()
{
    const QImage blank = exported();
    QVERIFY(openTool(toolSpec(Tool::Text)));
    drag(m_overlay, {200, 120}, {500, 220});
    typeText(kLongText);
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QImage wide = exported();
    const QRect wideArea = changedArea(blank, wide);

    // 四角和四边都有手柄，没有旋转。
    const QList<std::pair<QPoint, Qt::CursorShape>> cursors{
        {{200, 120}, Qt::SizeFDiagCursor}, {{500, 120}, Qt::SizeBDiagCursor}, {{350, 120}, Qt::SizeVerCursor},
        {{500, 170}, Qt::SizeHorCursor},   {{500, 220}, Qt::SizeFDiagCursor}, {{192, 112}, Qt::IBeamCursor},
    };
    for (const auto &[pos, shape] : cursors) {
        hover(m_overlay, pos);
        QCOMPARE(m_overlay->cursor().shape(), shape);
    }

    // 框的高度随内容变，左右两边的手柄在边的正中，先找到它再拖。
    const auto dragSide = [&](int from, int to) {
        QPoint handle(from, 130);
        for (hover(m_overlay, handle); m_overlay->cursor().shape() != Qt::SizeHorCursor; hover(m_overlay, handle))
            QVERIFY(++handle.ry() < kSelection.bottom());
        drag(m_overlay, handle, {to, handle.y()});
    };
    // 拖右边改变换行的宽度，拖回来恢复原样。
    dragSide(500, 360);
    const QRect narrow = changedArea(blank, exported());
    QVERIFY(narrow.right() < 360 && narrow.height() > wideArea.height());
    dragSide(360, 500);
    QCOMPARE(exported(), wide);
    // 拖左边时右边不动，拖过头时停在一个字的宽度。
    dragSide(200, 260);
    QVERIFY(changedArea(blank, exported()).left() >= 260);
    dragSide(260, 200);
    QCOMPARE(exported(), wide);
    dragSide(500, 100);
    QVERIFY(changedArea(blank, exported()).left() >= 200);
    QTest::keyClick(m_overlay, Qt::Key_Backspace);

    // 拖上边把框拉高，文字跟着框的上边走；拉不到比文字还矮。
    drag(m_overlay, {200, 200}, {400, 260});
    typeText("一行");
    QTest::keyClick(textEditor(), Qt::Key_Escape);
    const QRect line = changedArea(blank, exported());
    drag(m_overlay, {300, 200}, {300, 160});
    QCOMPARE(changedArea(blank, exported()), line.translated(0, -40));
    drag(m_overlay, {300, 160}, {300, 400});
    const QRect lowest = changedArea(blank, exported());
    QVERIFY(lowest.bottom() < 260 && lowest.top() > line.top());
    drag(m_overlay, {400, 260}, {450, 300});
    QCOMPARE(changedArea(blank, exported()), lowest);
}

void TextTest::textKeepsEditingWhileStyleChanges()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    clickAndType({200, 200}, "字号");
    const QRect small = changedArea(blank, exported());
    // 拖滑块、滚滚轮、换颜色和样式以后，键盘仍然属于正在输入的文字。
    auto *slider = propertyBar()->findChild<QSlider *>();
    QTest::mouseClick(slider, Qt::LeftButton, {}, slider->rect().center());
    QVERIFY(textEditor()->hasFocus());
    slider->setValue(40);
    const QRect large = changedArea(blank, exported());
    QVERIFY(large.width() > small.width() * 3 / 2 && large.height() > small.height() * 3 / 2);
    QTest::wheelEvent(m_overlay->windowHandle(), textEditor()->mapTo(m_overlay, QPoint(20, 20)),
                      {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(slider->value(), 41);
    QVERIFY(textEditor()->hasFocus());
    QTest::mouseClick(colorButtons()[3], Qt::LeftButton);
    QVERIFY(sameColor(mainColor(exported(), changedPixels(blank, exported())), ui::kBlue)
            || sameColor(mainColor(exported(), changedPixels(blank, exported())), Qt::white));
    const QImage outlined = exported();
    QTest::mouseClick(variantButtons()[1], Qt::LeftButton);
    QVERIFY(changedArea(blank, exported()).width() < changedArea(blank, outlined).width());
    QVERIFY(sameColor(mainColor(exported(), changedPixels(blank, exported())), ui::kBlue));
    const QImage before = exported();
    typeText("继续");
    QVERIFY(exported() != before);

    // 放大到右边放不下时，文字在选区里换行。
    typeText(kLongText);
    slider->setValue(annotation::kMaxFontSize);
    QVERIFY(changedArea(blank, exported()).right() < kSelection.right());
}

void TextTest::outlineMenuOpensOnHover()
{
    QVERIFY(openTool(toolSpec(Tool::Text)));
    // 默认不展开，鼠标停在描边的图标上才展开，停在别的地方不会。
    pointAt(variantButtons()[1]);
    QVERIFY(!outlineMenu());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    // 在二级菜单下面，和二级菜单左边对齐，大小正好放下内容。
    QCOMPARE(outlineMenu()->x(), propertyBar()->x());
    QVERIFY(outlineMenu()->y() > propertyBar()->geometry().bottom());
    QCOMPARE(outlineMenu()->size(), outlineMenu()->sizeHint());

    // 穿过中间的空隙移到三级菜单上，菜单还在，点它的空白处、滚动滚轮都不影响截图。
    const QImage blank = exported();
    pointAt(outlineMenu());
    QTest::qWait(500);
    QVERIFY(outlineMenu());
    const int fontSize = propertyBar()->findChild<QSlider *>()->value();
    QTest::mouseClick(outlineMenu(), Qt::LeftButton, {}, {3, 3});
    QTest::wheelEvent(m_overlay->windowHandle(), outlineMenu()->mapTo(m_overlay, QPoint(3, 3)),
                      {0, QWheelEvent::DefaultDeltasPerStep});
    QCOMPARE(exported(), blank);
    QVERIFY(!textEditor());
    QCOMPARE(propertyBar()->findChild<QSlider *>()->value(), fontSize);
    // 移开以后收起。
    pointAt(toolbar());
    QVERIFY(QTest::qWaitFor([&] { return !outlineMenu(); }));

    // 展开时换工具或收起工具，菜单一起收起。
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    QVERIFY(openTool(toolSpec(Tool::Highlighter)));
    QVERIFY(!outlineMenu());
    QVERIFY(openTool(toolSpec(Tool::Text)));
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    QVERIFY(outlineMenu());
    closeTool();
    QVERIFY(!outlineMenu());

    // 下面放不下时在二级菜单上面展开，左右也不超出屏幕。
    for (const QRect &selection : {QRect(5, 100, 300, 400), QRect(1, 1, 798, 598)}) {
        open({plainFrame()});
        drag(m_overlay, selection.topLeft(), selection.bottomRight());
        QVERIFY(openTool(toolSpec(Tool::Text)));
        pointAt(toolbar());
        pointAt(variantButtons()[0]);
        QVERIFY(outlineMenu());
        QVERIFY(m_overlay->rect().contains(outlineMenu()->geometry()));
        QVERIFY(outlineMenu()->geometry().bottom() < propertyBar()->y());
        QCOMPARE(outlineMenu()->x(), propertyBar()->x());
    }
}

void TextTest::outlineMenuStaysWhileInUse()
{
    QVERIFY(openTool(toolSpec(Tool::Text)));
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    // 拖滑块时鼠标离开了菜单，松开之前不收起。
    auto *slider = outlineMenu()->findChild<QSlider *>();
    QWindow *window = m_overlay->windowHandle();
    pointAt(slider);
    QTest::mousePress(window, Qt::LeftButton, {}, slider->mapTo(m_overlay, slider->rect().center()));
    const QPoint away(700, 560);
    QCursor::setPos(m_overlay->mapToGlobal(away));
    QTest::qWait(800);
    QVERIFY(outlineMenu());
    QTest::mouseRelease(window, Qt::LeftButton, {}, away);
    QVERIFY(QTest::qWaitFor([&] { return !outlineMenu(); }));

    // 选自定义颜色时鼠标在选色面板上，三级菜单也留着，关掉面板后才收起。
    pointAt(variantButtons()[0]);
    pointAt(outlineMenu());
    QWidget *picker = openColorPicker(outlineMenu());
    QVERIFY(picker);
    QCursor::setPos(m_overlay->mapToGlobal(away));
    QTest::qWait(800);
    QVERIFY(outlineMenu());
    picker->close();
    QVERIFY(QTest::qWaitFor([&] { return !outlineMenu(); }));
}

void TextTest::outlineCanBeChanged()
{
    openWithSelection(grayFrame());
    const QImage blank = exported();
    clickAndType({200, 200}, "描边");
    const auto has = [&](const QColor &color) {
        const QImage image = exported();
        const QColor shown = ui::fromSRgb(QColorSpace::DisplayP3).map(color);
        return std::ranges::any_of(changedPixels(blank, image),
                                   [&](const QPoint &pixel) { return sameColor(image.pixelColor(pixel), shown); });
    };
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    auto *slider = outlineMenu()->findChild<QSlider *>();
    const QList<QAbstractButton *> colors = colorButtons(outlineMenu());

    // 默认是 2 像素的白色。
    QCOMPARE(slider->value(), 2);
    QStringList listed;
    for (const QAbstractButton *color : colors)
        listed.append(color->toolTip());
    QCOMPARE(listed, (QStringList{"#ffffff", "#000000", "#e43c3b", "#e77412", "#25a351", "#2a76f1", "自定义颜色"}));
    QVERIFY(has(Qt::white));
    const QRect two = changedArea(blank, exported());
    // 粗细按像素计算，四周各多出这么多，和字号无关。调的时候键盘仍然属于正在输入的文字。
    QTest::mouseClick(slider, Qt::LeftButton, {}, slider->rect().center());
    QVERIFY(textEditor()->hasFocus());
    slider->setValue(5);
    QCOMPARE(changedArea(blank, exported()), two.adjusted(-3, -3, 3, 3));

    // 换描边的颜色，文字的颜色不变；换文字的颜色，描边不变。
    QTest::mouseClick(colors[1], Qt::LeftButton);
    QVERIFY(has(Qt::black) && !has(Qt::white) && has(ui::kRed));
    QTest::mouseClick(colorButtons()[4], Qt::LeftButton);
    QVERIFY(has(Qt::black) && has(Qt::white));
    QTest::mouseClick(colors[0], Qt::LeftButton);
    QVERIFY(has(Qt::white) && !has(Qt::black));
    QTest::mouseClick(colors[1], Qt::LeftButton);

    // 选了无描边时调描边的参数，描边跟着打开。
    QTest::mouseClick(variantButtons()[1], Qt::LeftButton);
    QVERIFY(!has(Qt::black));
    slider->setValue(3);
    QVERIFY(variantButtons()[0]->isChecked());
    QVERIFY(has(Qt::black));

    // 下次截图沿用。
    openWithSelection(grayFrame());
    clickAndType({200, 200}, "描边");
    QVERIFY(has(Qt::black));
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    slider = outlineMenu()->findChild<QSlider *>();
    QCOMPARE(slider->value(), 3);

    // 文字贴着选区的边时，最粗的描边也完整地在选区里。
    openWithSelection(grayFrame());
    clickAndType({kSelection.x() - 50, 200}, "描边");
    pointAt(toolbar());
    pointAt(variantButtons()[0]);
    slider = outlineMenu()->findChild<QSlider *>();
    slider->setValue(slider->maximum());
    const QRect thick = changedArea(blank, exported());
    QVERIFY(thick.left() < kSelection.left() + 10);
    // 和不靠边时一样大，没有被切掉。
    openWithSelection(grayFrame());
    clickAndType({200, 200}, "描边");
    QCOMPARE(thick.size(), changedArea(blank, exported()).size());
}

void TextTest::textKeysStayInEditor()
{
    clickAndType({200, 200}, "abc");
    QTextEdit *editor = textEditor();
    // 编辑时的按键属于输入框。
    QTest::keyClick(editor, Qt::Key_Backspace);
    QCOMPARE(editor->toPlainText(), "ab");
    QTest::keySequence(editor, QKeySequence::Undo);
    QCOMPARE(editor->toPlainText(), "abc");
    // 选了一段文字时 ⌘C 复制这段文字，粘贴只要文字，不带格式。
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keySequence(editor, QKeySequence::SelectAll);
    QTest::keySequence(editor, QKeySequence::Copy);
    QCOMPARE(finished.count(), 0);
    QCOMPARE(QGuiApplication::clipboard()->text(), "abc");
    QTest::keyClick(editor, Qt::Key_Right);
    const QImage image = exported();
    auto *rich = new QMimeData;
    rich->setHtml("<b style='font-size:60px'>X</b>");
    rich->setText("X");
    QGuiApplication::clipboard()->setMimeData(rich);
    QTest::keySequence(editor, QKeySequence::Paste);
    QCOMPARE(editor->toPlainText(), "abcX");
    QTest::keyClick(editor, Qt::Key_Backspace);
    QCOMPARE(exported(), image);
    // 没有选文字时 ⌘C 复制截图，正在输入的文字也在里面。
    QTest::keySequence(editor, QKeySequence::Copy);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image(), image);
}

void TextTest::composingTextIsShown()
{
    const QImage blank = exported();
    clickAndType({200, 200}, {});
    const auto compose = [&](const QString &text) {
        QTextCharFormat format;
        format.setFontUnderline(true);
        QInputMethodEvent event(text,
                                {{QInputMethodEvent::TextFormat, 0, int(text.size()), format},
                                 {QInputMethodEvent::Cursor, int(text.size()), 1, {}}});
        QApplication::sendEvent(QApplication::focusWidget(), &event);
    };
    // 还没上屏的拼音跟着显示，框随它变宽，下面有横线。
    compose("ni");
    const QRect two = changedArea(blank, exported());
    const QImage plain = shown();
    compose("ni hao ya zai zhe li");
    QVERIFY(changedArea(blank, exported()).width() > two.width() * 3);
    QVERIFY(shown() != plain);
    QVERIFY(textEditor()->width() >= changedArea(blank, exported()).width() - 4);
    // 候选框跟着光标走。
    const QRect caret = textEditor()->inputMethodQuery(Qt::ImCursorRectangle).toRect();
    QVERIFY(caret.x() > two.width());
    compose({});
    QCOMPARE(exported(), blank);
    typeText("你好");
    QCOMPARE(textEditor()->toPlainText(), "你好");
}

void TextTest::textEditingEndsWithSelection()
{
    // 在另一块屏幕上框选，不会清除正在编辑的文字。
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, kSelection.topLeft(), kSelection.bottomRight());
    clickAndType({200, 200}, "保留");
    closeTool();
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {210, 200});
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {210, 200});
    QVERIFY(textEditor());
    drag(secondOverlay(), {100, 80}, {400, 300});
    QCOMPARE(textEditor()->toPlainText(), "保留");
    QVERIFY(m_overlay->hasSelection());

    // 正在编辑时关闭截图界面。
    openWithSelection();
    clickAndType({200, 200}, "关闭");
    m_session.reset();
}

// 选了文字工具，在没有选区的屏幕上点一下，文字看不见。之后把选区拖到那块屏幕，不留下它。
void TextTest::selectionReachesUnseenText()
{
    open({plainFrame(), plainFrame({kScreenSize.width(), 0})});
    drag(m_overlay, {500, 100}, {700, 250});
    QVERIFY(openTool(toolSpec(Tool::Text)));
    QTest::mouseClick(secondOverlay(), Qt::LeftButton, {}, {200, 300});
    drag(m_overlay, {700, 175}, {kScreenSize.width() + 150, 175});
    QVERIFY(secondOverlay()->hasSelection());
    QCOMPARE(secondOverlay()->selection(), QRect(500 - kScreenSize.width(), 100, kScreenSize.width() - 350, 150));
    QVERIFY(!textEditor());
}

static const bool registered = registerTest<TextTest>();

#include "TextTest.moc"
