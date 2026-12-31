#include "support/SizeFixture.h"

#include "capture/PanelLayout.h"
#include "platform/Windowing.h"

#include <QClipboard>
#include <QSignalSpy>

// 选好选区以后，在尺寸的位置输入宽和高。数字都是截出来的图有多少像素。
class SelectionSizeTest : public SizeFixture {
    Q_OBJECT

private slots:
    void typedSizeIsExact_data();
    void typedSizeIsExact();
    void brightAreaMatchesImage_data() { typedSizeIsExact_data(); }
    void brightAreaMatchesImage();
    void wholeScreenIsCounted();
    void selectionMovesBackToFit();
    void impossibleSizeIsRefused_data();
    void impossibleSizeIsRefused();
    void inputEndsLikeUsersExpect();
    void clickElsewhereOnlyEndsInput();
    void sizeInputEndsTextEditing_data();
    void sizeInputEndsTextEditing();
    void keysBelongToInput();
    void draggingContinuesFromTypedSize();
    void sizeStaysClearOfPanels();
    void smallSelectionIsNotCovered_data();
    void smallSelectionIsNotCovered();
    void sizeIsOnlyEditableWhenSettled();
    void mouseOnSizeLeavesSelectionAlone();
    void textIsOnOneLine_data() { typedSizeIsExact_data(); }
    void textIsOnOneLine();
    void everythingChangedIsRepainted();
};

void SelectionSizeTest::typedSizeIsExact_data()
{
    QTest::addColumn<qreal>("scale");
    QTest::newRow("1 倍") << 1.0;
    QTest::newRow("1.25 倍") << 1.25;
    QTest::newRow("1.5 倍") << 1.5;
    QTest::newRow("1.75 倍") << 1.75;
    QTest::newRow("2 倍") << 2.0;
}

void SelectionSizeTest::typedSizeIsExact()
{
    QFETCH(qreal, scale);
    const platform::ScreenFrame frame = frameAt(scale);
    // 1.5 倍时左上角在一个像素的中间。
    const QRect selection(101, 81, 300, 200);
    const QSize size(601, 433);
    const QPoint start(qRound(selection.x() * scale), qRound(selection.y() * scale));
    const QImage expected = frame.image.copy(QRect(start, size));

    openAt(frame, selection);
    typeSize(size);
    QCOMPARE(difference(exported(), expected), "");
    QGuiApplication::clipboard()->clear();
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(difference(QGuiApplication::clipboard()->image(), expected), "");

    openAt(frame, selection);
    typeSize(size);
    const QTemporaryDir directory;
    const QString path = directory.filePath("截图.png");
    saveWith([&](QFileDialog *dialog) {
        dialog->selectFile(path);
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(difference(QImage(path).convertToFormat(expected.format()), expected), "");

    openAt(frame, selection);
    typeSize(size);
    clickButton(toolbar(), "固定在屏幕");
    QCOMPARE(pins().size(), 1);
    PinnedImage *pin = pins().first();
    QCOMPARE(pin->pos(), selection.topLeft());
    QCOMPARE(difference(copiedPin(pin), expected), "");
    // 标注以后再复制，像素还是那么多。
    annotatePin(pin);
    openShape(Tool::Rectangle, kFilled);
    drag(pin, {50, 50}, {90, 90});
    closeTool();
    QTest::keyClick(pin, Qt::Key_Escape);
    QCOMPARE(copiedPin(pin).size(), size);
}

void SelectionSizeTest::brightAreaMatchesImage()
{
    QFETCH(qreal, scale);
    openAt(frameAt(scale), {101, 81, 300, 200});
    for (const QPoint &moved : {QPoint(), QPoint(7, 5), QPoint(500, 400)}) {
        typeSize({601, 433});
        drag(m_overlay, QPoint(200, 150), QPoint(200, 150) + moved);
        // 移动以后大小不变。
        QCOMPARE(shownSize(), text({601, 433}));
        const QImage image = exported();
        QCOMPARE(image.size(), QSize(601, 433));
        const QImage screen = shownAt(scale);
        const QPointF corner = m_overlay->exactSelection().topLeft() * scale;
        const QPoint start(qFloor(corner.x() + 0.5001), qFloor(corner.y() + 0.5001));
        // 避开四条边中间和四个角上的方块。
        const int row = image.height() / 4;
        const int column = image.width() / 4;
        for (int x = 0; x < image.width(); ++x)
            QCOMPARE(screen.pixelColor(start + QPoint(x, row)), image.pixelColor(x, row));
        for (int y = 0; y < image.height(); ++y)
            QCOMPARE(screen.pixelColor(start + QPoint(column, y)), image.pixelColor(column, y));
        for (const QPoint &outside :
             {QPoint(-1, row), QPoint(image.width(), row), QPoint(column, -1), QPoint(column, image.height())}) {
            if (screen.rect().contains(start + outside))
                QCOMPARE(screen.pixelColor(start + outside), kAccent);
        }
        drag(m_overlay, QPoint(400, 300), QPoint(400, 300) - moved);
    }
}

void SelectionSizeTest::wholeScreenIsCounted()
{
    platform::ScreenFrame frame = frameAt(1.5, {0, 0, 802, 602});
    frame.image = frame.image.copy(0, 0, 1202, 902);
    openAt(frame, {0, 0, 802, 602});
    QCOMPARE(shownSize(), text({1202, 902}));
    QCOMPARE(difference(exported(), frame.image), "");
    startTyping(widthField(), "1203");
    QTest::keyClick(widthField(), Qt::Key_Return);
    QCOMPARE(hint(), "可以填 1 到 1202");
    QTest::keyClick(widthField(), Qt::Key_Escape);
    typeSize({1201, 901});
    QCOMPARE(difference(exported(), frame.image.copy(0, 0, 1201, 901)), "");

    // 点选铺满屏幕的窗口，和直接截下整块屏幕时也一样。
    open({frame}, {{frame.geometry, 0}});
    hover(m_overlay, {400, 300});
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(shownSize(), text({1202, 902}));
    open({frame}, {}, [](CaptureSession *session) { session->startFullScreen(); });
    QCOMPARE(shownSize(), text({1202, 902}));
}

void SelectionSizeTest::selectionMovesBackToFit()
{
    const platform::ScreenFrame frame = gradientFrame();
    openAt(frame, {500, 350, 200, 150});
    typeSize({599, 499});
    QCOMPARE(difference(exported(), frame.image.copy(1000, 700, 599, 499)), "");
    typeSize({801, 499});
    QCOMPARE(difference(exported(), frame.image.copy(799, 700, 801, 499)), "");
    typeSize({801, 601});
    QCOMPARE(difference(exported(), frame.image.copy(799, 599, 801, 601)), "");
    // 正好和屏幕一样大。
    typeSize({1600, 1200});
    QCOMPARE(difference(exported(), frame.image), "");
}

void SelectionSizeTest::impossibleSizeIsRefused_data()
{
    QTest::addColumn<bool>("isWidth");
    QTest::addColumn<QString>("number");
    QTest::newRow("宽超过屏幕") << true << "1601";
    QTest::newRow("高超过屏幕") << false << "1201";
    QTest::newRow("宽是 0") << true << "0";
    QTest::newRow("高是 0") << false << "0";
    QTest::newRow("很大的数字") << true << "999999999";
}

void SelectionSizeTest::impossibleSizeIsRefused()
{
    QFETCH(bool, isWidth);
    QFETCH(QString, number);
    const QString limit = isWidth ? "可以填 1 到 1600" : "可以填 1 到 1200";
    const QImage before = exported();
    QLineEdit *field = isWidth ? widthField() : heightField();
    QLineEdit *other = isWidth ? heightField() : widthField();
    const QString old = field->text();
    startTyping(field, number);
    // 还没输完，不会提前提示。
    QCOMPARE(hint(), "");
    for (const Qt::Key key : {Qt::Key_Return, Qt::Key_Tab}) {
        QTest::keyClick(field, key);
        QCOMPARE(field->text(), number);
        QVERIFY(isRed(field) && !isRed(other));
        QVERIFY(field->hasFocus());
        QCOMPARE(hint(), limit);
        QVERIFY(m_overlay->rect().contains(sizeBar()->geometry()));
        QCOMPARE(difference(exported(), before), "");
    }
    // 接着改时不再标红。
    QTest::keyClick(field, Qt::Key_Backspace);
    QVERIFY(!isRed(field));
    QCOMPARE(hint(), "");
    typeKeys(number.last(1));

    // 点别处也不会丢掉输入的数字，放弃以后显示实际的尺寸。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 200});
    QVERIFY(!field->hasFocus());
    QCOMPARE(field->text(), number);
    QVERIFY(isRed(field));
    QCOMPARE(hint(), limit);
    QTest::mouseClick(field, Qt::LeftButton);
    QTest::keyClick(field, Qt::Key_Escape);
    QCOMPARE(field->text(), old);
    QVERIFY(!isRed(field));
    QCOMPARE(hint(), "");
    QCOMPARE(difference(exported(), before), "");
    QVERIFY(m_overlay->isEnabled());

    // 另外调整选区以后，显示调整后的尺寸。
    startTyping(field, number);
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {300, 200});
    drag(m_overlay, endOf(kSelection), endOf(kSelection) + QPoint(10, 10));
    QCOMPARE(shownSize(), text({1020, 620}));
    QVERIFY(!isRed(field));
    QCOMPARE(hint(), "");
}

void SelectionSizeTest::inputEndsLikeUsersExpect()
{
    // 只在输完以后才生效。
    startTyping(widthField(), "777");
    QCOMPARE(exported().size(), QSize(1000, 600));
    // Tab 换到另一个框，原来的数字也选中了。
    QTest::keyClick(widthField(), Qt::Key_Tab);
    QCOMPARE(exported().size(), QSize(777, 600));
    QVERIFY(heightField()->hasFocus());
    QCOMPARE(heightField()->selectedText(), "600");
    typeKeys("555");
    QTest::keyClick(heightField(), Qt::Key_Tab);
    QCOMPARE(exported().size(), QSize(777, 555));
    QVERIFY(widthField()->hasFocus());
    QTest::keyClick(widthField(), Qt::Key_Return);
    QCOMPARE(exported().size(), QSize(777, 555));

    // Esc 放弃。
    startTyping(widthField(), "333");
    QTest::keyClick(widthField(), Qt::Key_Escape);
    QCOMPARE(shownSize(), text({777, 555}));
    QCOMPARE(exported().size(), QSize(777, 555));
    // 删空了也是放弃。
    QTest::mouseClick(widthField(), Qt::LeftButton);
    QTest::keyClick(widthField(), Qt::Key_Backspace);
    QCOMPARE(widthField()->text(), "");
    QTest::keyClick(widthField(), Qt::Key_Return);
    QCOMPARE(shownSize(), text({777, 555}));
    // 前面多写的 0 不算。
    startTyping(widthField(), "0321");
    QTest::keyClick(widthField(), Qt::Key_Return);
    QCOMPARE(shownSize(), text({321, 555}));
    // 从一个框点到另一个框。
    startTyping(widthField(), "433");
    startTyping(heightField(), "433");
    QCOMPARE(exported().size(), QSize(433, 555));
    // 点工具栏时先生效。
    openTool(toolSpec(Tool::Rectangle));
    QCOMPARE(exported().size(), QSize(433, 433));
    // 换到别的程序，回来以后接着输入。
    startTyping(widthField(), "50");
    QWidget other;
    platform::prepareOverlayWindow(&other);
    other.show();
    other.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&other));
    QCOMPARE(exported().size(), QSize(433, 433));
    m_overlay->activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(m_overlay));
    typeKeys("1");
    QTest::keyClick(widthField(), Qt::Key_Return);
    QCOMPARE(exported().size(), QSize(501, 433));
}

void SelectionSizeTest::clickElsewhereOnlyEndsInput()
{
    int width = 701;
    for (const Qt::MouseButton button : {Qt::LeftButton, Qt::RightButton, Qt::MiddleButton}) {
        for (const QPoint &pos : {QPoint(700, 550), QPoint(200, 150)}) {
            const QSize size(width += 2, 600);
            startTyping(widthField(), QString::number(size.width()));
            QTest::mouseClick(m_overlay, button, {}, pos);
            QVERIFY(!widthField()->hasFocus());
            QCOMPARE(shownSize(), text(size));
            QCOMPARE(exported().size(), size);
            QCOMPARE(m_overlay->selection().topLeft(), kSelection.topLeft());
        }
    }
    QVERIFY(pins().isEmpty());
    // 之后点画面和平时一样。
    QTest::mouseClick(m_overlay, Qt::LeftButton, {}, {700, 200});
    QCOMPARE(m_overlay->selection().right(), 700);
}

void SelectionSizeTest::sizeInputEndsTextEditing_data()
{
    using Finish = std::function<void(QLineEdit *)>;
    QTest::addColumn<Finish>("finish");
    QTest::addColumn<Qt::Key>("key");
    const auto press = [](Qt::Key key) { return Finish([key](QLineEdit *field) { QTest::keyClick(field, key); }); };
    const Finish clickImage = [](QLineEdit *field) {
        QTest::mouseClick(field->window(), Qt::LeftButton, {}, {400, 300});
    };
    QTest::newRow("Esc") << press(Qt::Key_Escape) << Qt::Key_Backspace;
    QTest::newRow("回车") << press(Qt::Key_Return) << Qt::Key_Backspace;
    QTest::newRow("点画面") << clickImage << Qt::Key_Delete;
}

// 写字时点一下尺寸，没有改数值也算写完了。文字还选中着，之后的按键属于截图窗口。
void SelectionSizeTest::sizeInputEndsTextEditing()
{
    QFETCH(std::function<void(QLineEdit *)>, finish);
    QFETCH(Qt::Key, key);
    const QImage blank = exported();
    clickAndType({200, 200}, "文字");
    QTest::mouseClick(widthField(), Qt::LeftButton);
    QVERIFY(widthField()->hasFocus());
    QVERIFY(!textEditor());
    finish(widthField());
    QVERIFY(!widthField()->hasFocus());
    const QImage written = exported();
    QVERIFY(written != blank);

    QTest::keyClick(m_overlay->windowHandle(), key);
    QCOMPARE(difference(exported(), blank), "");
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), written), "");
}

void SelectionSizeTest::keysBelongToInput()
{
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::mouseClick(widthField(), Qt::LeftButton);
    // 数字 1 到 9、字母、空格和 < > 都是截图的快捷键。
    typeKeys("1a2s3r l4,d.w5t6c");
    QCOMPARE(widthField()->text(), "123456");
    for (const Qt::Key key : {Qt::Key_Left, Qt::Key_Up, Qt::Key_Down, Qt::Key_F1})
        QTest::keyClick(widthField(), key);
    for (const auto standard : {QKeySequence::Copy, QKeySequence::Save, QKeySequence::Redo})
        QTest::keySequence(widthField(), standard);
    QCOMPARE(openedTool(), "");
    QVERIFY(m_overlay->isVisible() && !scrollToolbar() && !recordingBar());
    QCOMPARE(m_overlay->selection(), kSelection);
    QTest::keyClick(widthField(), Qt::Key_Escape);
    QCOMPARE(finished.count(), 0);
    type(widthField(), "123");
    QCOMPARE(finished.count(), 0);
    // 输完以后按键又属于截图。
    QTest::keyClick(m_overlay, Qt::Key_Return);
    QCOMPARE(finished.count(), 1);
    QCOMPARE(QGuiApplication::clipboard()->image().size(), QSize(123, 600));
}

void SelectionSizeTest::draggingContinuesFromTypedSize()
{
    const platform::ScreenFrame frame = gradientFrame();
    openAt(frame, kSelection);
    typeSize({801, 401});
    // 右边在 500.5，下边在 280.5。
    drag(m_overlay, {500, 150}, {510, 150});
    QCOMPARE(shownSize(), text({821, 401}));
    drag(m_overlay, {200, 280}, {200, 281});
    QCOMPARE(shownSize(), text({821, 403}));
    drag(m_overlay, {100, 150}, {105, 150});
    QCOMPARE(difference(exported(), frame.image.copy(210, 160, 811, 403)), "");
    // 整个移动时大小不变，碰到屏幕边缘也一样。
    drag(m_overlay, {200, 150}, {210, 160});
    QCOMPARE(difference(exported(), frame.image.copy(230, 180, 811, 403)), "");
    drag(m_overlay, {200, 150}, {799, 599});
    QCOMPARE(difference(exported(), frame.image.copy(789, 797, 811, 403)), "");
    // 用按键移动鼠标时也是。
    pressMouse(m_overlay, {700, 500});
    tapKey(m_overlay, Qt::Key_Left);
    releaseMouse(m_overlay);
    QCOMPARE(exported().size(), QSize(811, 403));
}

void SelectionSizeTest::sizeStaysClearOfPanels()
{
    const auto check = [this](const QString &where) {
        QVERIFY2(sizeBar(), qPrintable(where));
        const QRect size = sizeBar()->geometry();
        QVERIFY2(m_overlay->rect().contains(size), qPrintable(where));
        QVERIFY2(!size.intersects(toolbar()->geometry()), qPrintable(where));
        if (propertyBar()->isVisible())
            QVERIFY2(!size.intersects(propertyBar()->geometry()), qPrintable(where));
    };
    for (const QRect &selection :
         {kSelection, QRect(500, 400, 80, 180), QRect(300, 450, 400, 150), QRect(0, 0, 800, 600), QRect(0, 0, 800, 20),
          QRect(100, 0, 600, 30), QRect(760, 300, 30, 30), QRect(0, 30, 800, 570), QRect(600, 60, 60, 530)}) {
        openAt(plainFrame(), selection);
        const QString where =
            QString("%1,%2 %3×%4").arg(selection.x()).arg(selection.y()).arg(selection.width()).arg(selection.height());
        check(where);
        QVERIFY(openTool(toolSpec(Tool::Text)));
        check(where + "，打开了工具");
        // 填错时变宽。
        startTyping(widthField(), "999999999");
        QTest::keyClick(widthField(), Qt::Key_Return);
        QVERIFY(!hint().isEmpty());
        check(where + "，有提示");
    }
    // 平时在选区左上角的上方，和拖动时的标签在同一个地方。
    openAt(plainFrame(), kSelection);
    QCOMPARE(sizeBar()->geometry().bottomLeft(), kSelection.topLeft() + QPoint(0, -7));
    // 按住工具栏的空白，拖到尺寸上面。
    auto *handle = toolbar()->findChild<QWidget *>("dragHandle");
    QVERIFY(handle);
    dragBy(handle, sizeBar()->geometry().center() - handle->mapTo(m_overlay, handle->rect().center()));
    check("拖过工具栏");
}

void SelectionSizeTest::smallSelectionIsNotCovered_data()
{
    QTest::addColumn<QRect>("selection");
    QTest::newRow("左上角") << QRect(1, 1, 60, 60);
    QTest::newRow("右上角") << QRect(700, 20, 90, 60);
    QTest::newRow("左下角") << QRect(1, 539, 60, 60);
    QTest::newRow("右下角") << QRect(735, 535, 60, 60);
    QTest::newRow("上边的一条") << QRect(100, 1, 600, 30);
    QTest::newRow("左边的一条") << QRect(1, 1, 60, 590);
}

// 选区贴着屏幕的边，上方放不下尺寸时，里面的内容和四条边仍然都能操作。
void SelectionSizeTest::smallSelectionIsNotCovered()
{
    QFETCH(QRect, selection);
    openAt(plainFrame(), selection);
    QVERIFY(m_overlay->rect().contains(sizeBar()->geometry()));
    QVERIFY(!sizeBar()->geometry().intersects(selection));
    const QPoint middle = selection.center();
    drag(m_overlay, {selection.right() + 1, middle.y()}, {selection.right() - 9, middle.y()});
    drag(m_overlay, {middle.x(), selection.bottom() + 1}, {middle.x(), selection.bottom() - 9});
    drag(m_overlay, {selection.x(), middle.y()}, {selection.x() + 10, middle.y()});
    drag(m_overlay, {middle.x(), selection.y()}, {middle.x(), selection.y() + 10});
    QCOMPARE(m_overlay->selection(), selection.adjusted(10, 10, -10, -10));
}

void SelectionSizeTest::sizeIsOnlyEditableWhenSettled()
{
    open({gradientFrame()}, kWindows);
    hover(m_overlay, kFrontWindow.center());
    QVERIFY(!sizeBar());
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {100, 100});
    QTest::mouseMove(m_overlay, {300, 300});
    QVERIFY(!sizeBar());
    QTest::mouseMove(m_overlay, {400, 300});
    const QRect label(100, 100 - 30, 60, 24);
    const QImage dragged = shown();
    QVERIFY(dragged.copy(QRect(label.topLeft() * kScale, label.size() * kScale))
            != gradientFrame().image.copy(QRect(label.topLeft() * kScale, label.size() * kScale)));
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {400, 300});
    QCOMPARE(shownSize(), text({600, 400}));
    QTest::mousePress(m_overlay, Qt::LeftButton, {}, {400, 200});
    QVERIFY(!sizeBar());
    QTest::mouseMove(m_overlay, {410, 200});
    QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {410, 200});
    QCOMPARE(shownSize(), text({620, 400}));

    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 300});
    QCOMPARE(stoppedLongCapture().size(), QSize(1000, 900));
    QVERIFY(!sizeBar());
}

void SelectionSizeTest::mouseOnSizeLeavesSelectionAlone()
{
    const QRect bar = sizeBar()->geometry();
    QCOMPARE(sizeBar()->cursor().shape(), Qt::ArrowCursor);
    QCOMPARE(widthField()->cursor().shape(), Qt::IBeamCursor);
    for (int x = bar.left(); x <= bar.right(); x += 3) {
        QWidget *target = m_overlay->childAt(x, bar.center().y());
        QVERIFY(target);
        if (target == ratioButton())
            continue;
        const QPoint pos = target->mapFrom(m_overlay, QPoint(x, bar.center().y()));
        QTest::mousePress(target, Qt::LeftButton, {}, pos);
        QTest::mouseMove(target, pos + QPoint(40, 30));
        QTest::mouseRelease(target, Qt::LeftButton, {}, pos + QPoint(40, 30));
        QCOMPARE(m_overlay->selection(), kSelection);
    }
    QTest::keyClick(widthField(), Qt::Key_Escape);
}

// 宽、高、乘号、比例和提示是分开的控件，看起来像一行字。
void SelectionSizeTest::textIsOnOneLine()
{
    QFETCH(qreal, scale);
    openAt(frameAt(scale), kSelection);
    // 用 paint 画在尺寸栏那么大的画面上，返回有字的第一行和最后一行，单位是像素。
    const auto rowsOf = [&](const std::function<void(QImage *)> &paint) {
        QImage image((QSizeF(sizeBar()->size()) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
        image.setDevicePixelRatio(scale);
        image.fill(Qt::black);
        paint(&image);
        std::pair rows(image.height(), -1);
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (qGray(image.pixel(x, y)) > 110)
                    rows = {std::min(rows.first, y), y};
            }
        }
        return rows;
    };
    // 和直接写在同一条线上的字相比，每个控件的字偏了多少。正在输入的有光标，不算。
    const auto offsets = [&] {
        QMap<QString, std::pair<int, int>> found;
        for (QWidget *part : sizeBar()->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
            if (!part->isVisible() || part->hasFocus())
                continue;
            const QString text = part->property("text").toString();
            const auto shown = rowsOf([&](QImage *image) { part->render(image, part->pos(), {}, {}); });
            const auto expected = rowsOf([&](QImage *image) {
                QPainter painter(image);
                painter.setFont(part->font());
                painter.setPen(Qt::white);
                painter.drawText(QPoint(1, sizeBar()->height() - 7), text);
            });
            found.insert(text, {shown.first - expected.first, shown.second - expected.second});
        }
        return found;
    };
    const auto verifyOneLine = [&](const QStringList &texts) {
        const auto found = offsets();
        QCOMPARE(found.keys(), texts);
        for (const auto &[text, offset] : found.asKeyValueRange()) {
            const QString message = QString("“%1”偏了 %2 和 %3 像素，“%4”偏了 %5 和 %6 像素")
                                        .arg(text)
                                        .arg(offset.first)
                                        .arg(offset.second)
                                        .arg(texts.first())
                                        .arg(found.first().first)
                                        .arg(found.first().second);
            QVERIFY2(offset == found.first(), qPrintable(message));
        }
    };

    typeSize({401, 203});
    verifyOneLine({"203", "401", "×", "自由"});
    type(widthField(), "9999");
    verifyOneLine({"203", "×", hint(), "自由"});
}

void SelectionSizeTest::everythingChangedIsRepainted()
{
    openAt(gradientFrame(), kSelection);
    QVERIFY(repaintsEverythingChangedBy([&] { typeSize({801, 401}); }));
    QVERIFY(repaintsEverythingChangedBy([&] { type(widthField(), "9999"); }));
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::keyClick(widthField(), Qt::Key_Escape); }));
    QVERIFY(repaintsEverythingChangedBy([&] { chooseRatio("3:2"); }));
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mousePress(m_overlay, Qt::LeftButton, {}, {200, 150}); }));
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mouseMove(m_overlay, {210, 160}); }));
    QVERIFY(repaintsEverythingChangedBy([&] { QTest::mouseRelease(m_overlay, Qt::LeftButton, {}, {210, 160}); }));
}

static const bool registered = registerTest<SelectionSizeTest>();
#include "SelectionSizeTest.moc"
