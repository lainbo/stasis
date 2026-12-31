#include "support/Fixture.h"

#include "collage/Document.h"
#include "collage/ImageList.h"
#include "ui/Colors.h"

#include <QApplication>
#include <QLabel>
#include <QScrollBar>

// 拼图窗口左边的图片列表：选中、换顺序、删除，以及把有重复内容的两张合成一张。
class CollageListTest : public Fixture {
    Q_OBJECT

private slots:
    void rowsAreReordered();
    void slightMovementKeepsOrder();
    void draggingScrollsList();
    void draggingStopsWithUndo();
    void onlyLeftButtonDrags();
    void hoveredImageIsRemoved();
    void pointedButtonStandsOut();
    void selectedImageIsRemoved();
    void selectedRowIsShown();
    void canvasAndListSelectTogether();
    void canvasAndListReorderTogether();
    void overlappingImagesAreJoined_data();
    void overlappingImagesAreJoined();
    void transparentImagesAreJoined();
    void overlapsAreSuggestedInOrder();
    void dismissedImagesCanStillBeJoined();
    void similarRowsAreJoinedInAnyOrder_data();
    void similarRowsAreJoinedInAnyOrder();
    void unrelatedImagesAreNotJoined_data();
    void unrelatedImagesAreNotJoined();
    void joinButtonsHideWhileDragging();
    void doubleClickedRowIsDragged();
    void rowNearEdgeStaysPut();

private:
    // 列表里第 row 行的正中，从 0 开始，没有算滚动的距离。
    QPoint rowCenter(int row) const { return {collageList()->width() / 2, 48 + 96 * row}; }
    // 列表里有底色的是第几行，没有时是 -1。
    int selectedRow() const;
    // 每一行的预览图正中的颜色。
    QList<QColor> rowColors() const;
    // 按住第 from 行，拖到第 to 行的位置，不松开。
    void holdRow(int from, int to) const;
    void dragRow(int from, int to) const;
    // 按着左键移到 pos。
    void moveTo(const QPoint &pos) const
    {
        QTest::mouseEvent(QTest::MouseMove, collageList(), Qt::LeftButton, {}, pos);
    }
    QScrollBar *scrollBar() const
    {
        return collage::collageWindow()->findChild<collage::ImageList *>()->verticalScrollBar();
    }
    // 列表的行里写着 text 的按钮，没有时为空。× 按钮上没有文字。
    QAbstractButton *rowButton(const QString &text) const;
    // 画布上方的提示，没有显示时为空。
    QString suggestion() const;
};

namespace {

const QList<QImage> kPictures{collagePicture({300, 200}, 0), collagePicture({300, 120}, 1),
                              collagePicture({300, 160}, 2)};

const QColor kRed = QColor::fromRgb(200, 40, 40);
const QColor kGreen = QColor::fromRgb(40, 160, 80);
const QColor kYellow = QColor::fromRgb(240, 200, 60);

// 一个网页，和截图用一样的色彩空间，截出来的每一段颜色不变。
ScrollingPage webPage(const QSize &size)
{
    ScrollingPage page(size);
    page.page.setColorSpace(QColorSpace::DisplayP3);
    return page;
}

// 待办清单，每行只有文字的长短不同。lengths 里每个数字是一行文字的长短。
QImage todoList(const QString &lengths)
{
    QImage page = webPage({600, 40 * int(lengths.size())}).page;
    page.fill(Qt::white);
    QPainter painter(&page);
    for (int row = 0; row < lengths.size(); ++row) {
        painter.fillRect(0, row * 40, 600, 1, QColor::fromRgb(220, 220, 220));
        painter.fillRect(20, row * 40 + 12, 16, 16, QColor::fromRgb(60, 120, 220));
        painter.fillRect(60, row * 40 + 14, 80 + lengths[row].digitValue() * 37, 12, QColor::fromRgb(40, 40, 40));
    }
    return page;
}

} // namespace

int CollageListTest::selectedRow() const
{
    // 列表最下面是空白的，没有底色。
    const QImage list = collageList()->grab().toImage();
    const QRgb plain = list.pixel(3, list.height() - 3);
    for (int row = 0; 96 * row < list.height() - 96; ++row) {
        if (list.pixel(3, rowCenter(row).y() - 30) != plain)
            return row;
    }
    return -1;
}

QList<QColor> CollageListTest::rowColors() const
{
    const QImage list = collageList()->grab().toImage();
    QList<QColor> colors;
    for (int row = 0; row < collage::collageWindow()->findChild<collage::Document *>()->collage().items().size(); ++row)
        colors.append(list.pixelColor(rowCenter(row)));
    return colors;
}

void CollageListTest::holdRow(int from, int to) const
{
    QTest::mousePress(collageList(), Qt::LeftButton, {}, rowCenter(from));
    for (const int percent : {50, 100}) {
        const QPoint pos = rowCenter(from) + (rowCenter(to) - rowCenter(from)) * percent / 100;
        moveTo(pos);
    }
}

void CollageListTest::dragRow(int from, int to) const
{
    holdRow(from, to);
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(to));
}

QAbstractButton *CollageListTest::rowButton(const QString &text) const
{
    for (auto *button : collageList()->findChildren<QAbstractButton *>()) {
        if (button->text() == text && button->isVisible())
            return button;
    }
    return nullptr;
}

QString CollageListTest::suggestion() const
{
    auto *panel = collage::collageWindow()->findChild<QWidget *>("suggestion");
    return panel->isVisible() ? panel->findChild<QLabel *>()->text() : QString();
}

// 拖动时其他行马上让位，松手以后是撤销的一步。
void CollageListTest::rowsAreReordered()
{
    openCollage(kPictures);
    const QImage before = stackedPictures(kPictures);
    holdRow(0, 2);
    const QImage moved = stackedPictures({kPictures[1], kPictures[2], kPictures[0]});
    QCOMPARE(difference(copiedCollage(), moved), "");
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(2));
    QCOMPARE(difference(copiedCollage(), moved), "");

    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), before), "");
    pressInCollage(QKeySequence::Redo);
    QCOMPARE(difference(copiedCollage(), moved), "");
    dragRow(2, 1);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kPictures[1], kPictures[0], kPictures[2]})), "");

    // 拖出去又拖回原处，没有多出一步。
    holdRow(0, 2);
    moveTo(rowCenter(0));
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(0));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), moved), "");
}

// 点一下时手抖了几个像素，只是选中。
void CollageListTest::slightMovementKeepsOrder()
{
    openCollage(kPictures);
    const QImage before = collageList()->grab().toImage();
    QTest::mousePress(collageList(), Qt::LeftButton, {}, rowCenter(0));
    moveTo(rowCenter(0) + QPoint(0, 3));
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(0) + QPoint(0, 3));
    QCOMPARE(difference(copiedCollage(), stackedPictures(kPictures)), "");
    QVERIFY(collageList()->grab().toImage() != before);
    pressInCollage(Qt::Key_Delete);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kPictures[1], kPictures[2]})), "");
}

// 拖到列表上下边缘附近时，鼠标不动也一直滚动，可以拖到看不见的位置。
void CollageListTest::draggingScrollsList()
{
    QList<QImage> pictures;
    for (int i = 0; i < 12; ++i)
        pictures.append(collagePicture({40, 20 + i}, i % 6));
    openCollage(pictures);
    const QScrollBar *bar = collage::collageWindow()->findChild<collage::ImageList *>()->verticalScrollBar();
    QCOMPARE(bar->value(), bar->maximum());
    const auto holdAt = [this](const QPoint &pos) { moveTo(pos); };
    // 从最后一行拖到最上面。
    const QPoint last(collageList()->width() / 2, collageList()->height() - 40);
    QTest::mousePress(collageList(), Qt::LeftButton, {}, last);
    holdAt({last.x(), 2});
    QTRY_COMPARE(bar->value(), 0);
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, {last.x(), 2});
    QList<QImage> moved = pictures;
    moved.move(11, 0);
    QCOMPARE(difference(copiedCollage(), stackedPictures(moved)), "");

    QTest::mousePress(collageList(), Qt::LeftButton, {}, rowCenter(0));
    holdAt({last.x(), collageList()->height() - 2});
    QTRY_COMPARE(bar->value(), bar->maximum());
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, {last.x(), collageList()->height() - 2});
    QCOMPARE(difference(copiedCollage(), stackedPictures(pictures)), "");
}

// 拖到一半按 ⌘Z，回到拖动以前，鼠标再移动也不会接着拖。
void CollageListTest::draggingStopsWithUndo()
{
    openCollage(kPictures);
    holdRow(0, 2);
    pressInCollage(QKeySequence::Undo);
    moveTo(rowCenter(1));
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(1));
    QCOMPARE(difference(copiedCollage(), stackedPictures(kPictures)), "");
}

void CollageListTest::onlyLeftButtonDrags()
{
    openCollage(kPictures);
    QTest::mousePress(collageList(), Qt::RightButton, {}, rowCenter(0));
    QTest::mouseEvent(QTest::MouseMove, collageList(), Qt::RightButton, {}, rowCenter(2));
    QTest::mouseRelease(collageList(), Qt::RightButton, {}, rowCenter(2));
    QCOMPARE(difference(copiedCollage(), stackedPictures(kPictures)), "");
}

// 鼠标移到一行上才出现 ×。删掉别的图片时，选中的还是原来那张。
void CollageListTest::hoveredImageIsRemoved()
{
    openCollage(kPictures);
    QCursor::setPos(collageField("spacing")->mapToGlobal(QPoint(5, 5)));
    QCoreApplication::processEvents();
    QVERIFY(!rowButton({}));
    QCursor::setPos(collageList()->mapToGlobal(rowCenter(1)));
    QTRY_VERIFY(rowButton({}));
    QCOMPARE(rowButton({})->y() / 96, 1);
    QCOMPARE(rowButton({})->toolTip(), nativeKeys("删除\tDelete"));
    QCursor::setPos(collageList()->mapToGlobal(rowCenter(4)));
    QTRY_VERIFY(!rowButton({}));

    QCursor::setPos(collageList()->mapToGlobal(rowCenter(0)));
    QTRY_VERIFY(rowButton({}));
    QTest::mouseClick(rowButton({}), Qt::LeftButton);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kPictures[1], kPictures[2]})), "");
    pressInCollage(Qt::Key_Delete);
    QCOMPARE(difference(copiedCollage(), kPictures[1]), "");
    pressInCollage(QKeySequence::Undo);

    // 删掉后面的，选中的也不变。
    QTest::mouseClick(collageList(), Qt::LeftButton, {}, rowCenter(0));
    hover(collageList(), rowCenter(1));
    QTest::mouseClick(rowButton({}), Qt::LeftButton);
    QCOMPARE(difference(copiedCollage(), kPictures[1]), "");
    pressInCollage(Qt::Key_Delete);
    QVERIFY(copiedCollage().isNull());
    pointAt(collageField("spacing"));
}

// 鼠标移到 × 上时，它的边框更明显。
void CollageListTest::pointedButtonStandsOut()
{
    openCollage(kPictures);
    QCursor::setPos(collageList()->mapToGlobal(rowCenter(1)));
    QTRY_VERIFY(rowButton({}));
    QAbstractButton *button = rowButton({});
    const auto borderDarkness = [button] {
        return 255 - button->grab().toImage().pixelColor(button->width() / 2, 0).lightness();
    };
    const int before = borderDarkness();
    pointAt(button);
    QTRY_VERIFY(borderDarkness() > before + 40);
    pointAt(collageField("spacing"));
}

void CollageListTest::selectedImageIsRemoved()
{
    openCollage(kPictures);
    // 刚加入的最后一张是选中的。
    pressInCollage(Qt::Key_Backspace);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kPictures[0], kPictures[1]})), "");
    QTest::mouseClick(collageList(), Qt::LeftButton, {}, rowCenter(0));
    pressInCollage(Qt::Key_Delete);
    QCOMPARE(difference(copiedCollage(), kPictures[1]), "");

    // 点空白处，没有选中的图片。
    QTest::mouseClick(collageList(), Qt::LeftButton, {}, rowCenter(3));
    pressInCollage(Qt::Key_Delete);
    QCOMPARE(difference(copiedCollage(), kPictures[1]), "");
}

// 在画布里选中图片时，列表滚动到看得见它。
void CollageListTest::selectedRowIsShown()
{
    openCollage(QList<QImage>(12, kPictures[0]));
    auto *document = collage::collageWindow()->findChild<collage::Document *>();
    const QScrollBar *bar = collage::collageWindow()->findChild<collage::ImageList *>()->verticalScrollBar();
    QCOMPARE(bar->value(), bar->maximum());
    document->select(2);
    QCOMPARE(bar->value(), 2 * 96);
    document->select(3);
    QCOMPARE(bar->value(), 2 * 96);
    document->select(9);
    QCOMPARE(bar->value(), 10 * 96 - collageList()->height());

    // 窗口变高以后，列表能多显示几行。
    const int before = bar->maximum();
    collage::collageWindow()->resize(collage::collageWindow()->size() + QSize(0, 100));
    QTRY_COMPARE(bar->maximum(), before - 100);
}

// 画布和列表里选中的总是同一张。
void CollageListTest::canvasAndListSelectTogether()
{
    openCollage({solidPicture({300, 200}, kRed), solidPicture({300, 200}, kGreen), solidPicture({300, 200}, kYellow)});
    QCOMPARE(selectedRow(), 2);
    QTest::mouseClick(collageCanvas(), Qt::LeftButton, {}, shownInCollage(kRed).center());
    QCOMPARE(selectedRow(), 0);

    // 在列表里选中以后，画布里这张图片的四周有外框。
    const QPoint beside(shownInCollage(kGreen).left() - 1, shownInCollage(kGreen).center().y());
    const auto colorBeside = [&] { return collageCanvas()->grab().toImage().pixelColor(beside); };
    QVERIFY(colorBeside() != accentColor());
    QTest::mouseClick(collageList(), Qt::LeftButton, {}, rowCenter(1));
    QCOMPARE(selectedRow(), 1);
    QCOMPARE(colorBeside(), accentColor());

    // 点画布的空白处，两边都没有选中的。
    QTest::mouseClick(collageCanvas(), Qt::LeftButton, {}, {3, 3});
    QCOMPARE(selectedRow(), -1);
    QVERIFY(colorBeside() != accentColor());
}

// 在画布里拖动图片换顺序，列表跟着变，反过来也一样。
void CollageListTest::canvasAndListReorderTogether()
{
    openCollage({solidPicture({300, 200}, kRed), solidPicture({300, 200}, kGreen), solidPicture({300, 200}, kYellow)});
    QCOMPARE(rowColors(), (QList{kRed, kGreen, kYellow}));
    drag(collageCanvas(), shownInCollage(kRed).center(), shownInCollage(kYellow).center() + QPoint(0, 20));
    QCOMPARE(rowColors(), (QList{kGreen, kYellow, kRed}));
    QCOMPARE(selectedRow(), 2);
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(rowColors(), (QList{kRed, kGreen, kYellow}));
    // 选中的仍然是拖动过的那张。
    QCOMPARE(selectedRow(), 0);

    dragRow(2, 0);
    QCOMPARE(rowColors(), (QList{kYellow, kRed, kGreen}));
    QVERIFY(shownInCollage(kYellow).bottom() < shownInCollage(kRed).top());
    QVERIFY(shownInCollage(kRed).bottom() < shownInCollage(kGreen).top());
}

void CollageListTest::overlappingImagesAreJoined_data()
{
    QTest::addColumn<QList<QRect>>("parts");
    QTest::addColumn<QRect>("whole");
    QTest::newRow("上下") << QList<QRect>{{0, 0, 600, 700}, {0, 500, 600, 800}} << QRect(0, 0, 600, 1300);
    QTest::newRow("上下放反") << QList<QRect>{{0, 500, 600, 800}, {0, 0, 600, 700}} << QRect(0, 0, 600, 1300);
    QTest::newRow("左右") << QList<QRect>{{0, 0, 700, 600}, {400, 0, 900, 600}} << QRect(0, 0, 1300, 600);
    QTest::newRow("左右放反") << QList<QRect>{{400, 0, 900, 600}, {0, 0, 700, 600}} << QRect(0, 0, 1300, 600);
}

// 同一个页面滚动前后的两张截图合成一张，和原来的页面一模一样。
void CollageListTest::overlappingImagesAreJoined()
{
    QFETCH(QList<QRect>, parts);
    QFETCH(QRect, whole);
    const ScrollingPage page = webPage({1360, 1400});
    const QImage extra = collagePicture({300, 200}, 1);
    openCollage({extra});
    QCOMPARE(suggestion(), "");
    collage::showCollage({page.content(parts[0]), page.content(parts[1])});
    QCOMPARE(suggestion(), "第 2 张和第 3 张有一段内容相同，可以合成一张");
    const QImage before = copiedCollage();

    clickPushButton(collage::collageWindow()->findChild<QWidget *>("suggestion"), "合成一张");
    QCOMPARE(difference(copiedCollage(), stackedPictures({extra, page.page.copy(whole)})), "");
    QCOMPARE(suggestion(), "");
    QVERIFY(!rowButton("合成一张"));
    // 合成的一张是选中的。
    pressInCollage(Qt::Key_Delete);
    QCOMPARE(difference(copiedCollage(), extra), "");

    pressInCollage(QKeySequence::Undo);
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(difference(copiedCollage(), before), "");
    QCOMPARE(suggestion(), "第 2 张和第 3 张有一段内容相同，可以合成一张");
}

// 图片里透明的部分，合成以后还是透明的，看到的是背景颜色。
void CollageListTest::transparentImagesAreJoined()
{
    QImage page = webPage({600, 1300}).page.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < page.height(); ++y) {
        for (int x = 250; x < 300; ++x)
            page.setPixelColor(x, y, Qt::transparent);
    }
    openCollage({page.copy(0, 0, 600, 700), page.copy(0, 500, 600, 800)});
    QCOMPARE(suggestion(), "第 1 张和第 2 张有一段内容相同，可以合成一张");
    QTest::mouseClick(rowButton("合成一张"), Qt::LeftButton);
    QImage expected(page.size(), QImage::Format_RGB32);
    expected.fill(Qt::white);
    QPainter(&expected).drawImage(0, 0, page);
    QCOMPARE(difference(copiedCollage(), expected), "");
}

// 有几对能合成时先提示最前面的，合成以后再提示下一对。提示出现时画布的大小不变。
void CollageListTest::overlapsAreSuggestedInOrder()
{
    const ScrollingPage page = webPage({600, 3000});
    openCollage({kPictures[0]});
    const auto canvasSize = [this] {
        for (auto *area : collage::collageWindow()->findChildren<QAbstractScrollArea *>()) {
            if (area != collageList()->parentWidget())
                return area->geometry();
        }
        return QRect();
    };
    const QRect before = canvasSize();
    collage::showCollage({page.content({0, 0, 600, 700}), page.content({0, 500, 600, 700}), kPictures[1],
                          page.content({0, 1500, 600, 700}), page.content({0, 2000, 600, 700})});
    QCOMPARE(suggestion(), "第 2 张和第 3 张有一段内容相同，可以合成一张");
    QCOMPARE(canvasSize(), before);
    clickInCollage("合成一张");
    QCOMPARE(suggestion(), "第 4 张和第 5 张有一段内容相同，可以合成一张");
    clickPushButton(collage::collageWindow()->findChild<QWidget *>("suggestion"), "合成一张");
    QCOMPARE(suggestion(), "");
    QCOMPARE(difference(copiedCollage(),
                        stackedPictures({kPictures[0], page.page.copy(0, 0, 600, 1200), kPictures[1],
                                         page.page.copy(0, 1500, 600, 1200)})),
             "");
}

// 点“先不用”以后不再提示，左边两张图之间的按钮还在，换了顺序也能合成。
void CollageListTest::dismissedImagesCanStillBeJoined()
{
    const ScrollingPage page = webPage({600, 1300});
    openCollage({page.content({0, 0, 600, 700}), page.content({0, 500, 600, 800}), kPictures[0]});
    QCOMPARE(collageButton("先不用")->toolTip(), "以后可以点左边两张图之间的“合成一张”");
    clickInCollage("先不用");
    QCOMPARE(suggestion(), "");
    QVERIFY(rowButton("合成一张"));
    QCOMPARE(rowButton("合成一张")->geometry().center().y() / 10, 9);

    // 分开以后没有按钮，挨在一起时又有了，顺序反过来也一样，都不再提示。
    dragRow(2, 1);
    QVERIFY(!rowButton("合成一张"));
    dragRow(0, 2);
    QCOMPARE(suggestion(), "");
    QVERIFY(rowButton("合成一张"));
    QCOMPARE(rowButton("合成一张")->geometry().center().y() / 10, 19);
    QTest::mouseClick(rowButton("合成一张"), Qt::LeftButton);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kPictures[0], page.page})), "");
    QVERIFY(!rowButton("合成一张"));
    pressInCollage(QKeySequence::Undo);
    QCOMPARE(suggestion(), "");
    QVERIFY(rowButton("合成一张"));
}

void CollageListTest::similarRowsAreJoinedInAnyOrder_data()
{
    QTest::addColumn<QString>("lengths");
    QTest::addColumn<QList<QRect>>("parts");
    const QRect top(0, 0, 600, 400);
    const QRect bottom(0, 100, 600, 500);
    QTest::newRow("先放上面的") << "223032311012311" << QList{top, bottom};
    QTest::newRow("先放下面的") << "223032311012311" << QList{bottom, top};
    // 错开 4 行也全都对得上，这时上面的一张像是在下面的一张里面。
    QTest::newRow("每 4 行重复一次，先放上面的") << "022002200220022" << QList{top, bottom};
    QTest::newRow("每 4 行重复一次，先放下面的") << "022002200220022" << QList{bottom, top};
}

// 待办清单这样每行都差不多的页面，截成两张以后不管先放哪一张，都能合成，换了顺序也一样。
void CollageListTest::similarRowsAreJoinedInAnyOrder()
{
    QFETCH(QString, lengths);
    QFETCH(QList<QRect>, parts);
    const QImage page = todoList(lengths);
    openCollage({page.copy(parts[0]), page.copy(parts[1])});
    QCOMPARE(suggestion(), "第 1 张和第 2 张有一段内容相同，可以合成一张");
    dragRow(0, 1);
    QCOMPARE(suggestion(), "第 1 张和第 2 张有一段内容相同，可以合成一张");
    QTest::mouseClick(rowButton("合成一张"), Qt::LeftButton);
    QCOMPARE(difference(copiedCollage(), page), "");
}

void CollageListTest::unrelatedImagesAreNotJoined_data()
{
    QTest::addColumn<QList<QImage>>("images");
    const ScrollingPage page = webPage({900, 1300});
    QTest::newRow("一张在另一张里面") << QList<QImage>{page.page.copy(0, 0, 900, 1000),
                                                       page.page.copy(0, 300, 900, 400)};
    const QImage list = todoList("223032311012311");
    QTest::newRow("每行都差不多，一张在另一张里面") << QList<QImage>{list, list.copy(0, 150, 600, 300)};
    QTest::newRow("同一张") << QList<QImage>{page.page, page.page};
    QTest::newRow("宽和高都不同") << QList<QImage>{page.page.copy(0, 0, 900, 700), page.page.copy(0, 500, 880, 800)};
    QTest::newRow("没有相同的内容") << QList<QImage>{collagePicture({300, 200}, 1), collagePicture({300, 200}, 2)};
    QImage blank(300, 200, QImage::Format_RGB32);
    blank.fill(Qt::white);
    QTest::newRow("空白") << QList<QImage>{blank, blank.copy(0, 0, 300, 100)};
}

void CollageListTest::unrelatedImagesAreNotJoined()
{
    QFETCH(QList<QImage>, images);
    openCollage(images);
    QCOMPARE(suggestion(), "");
    QVERIFY(!rowButton("合成一张"));
}

// 拖动时按钮先收起，提示不变，松手以后跟着新的顺序更新。
void CollageListTest::joinButtonsHideWhileDragging()
{
    const ScrollingPage page = webPage({600, 1300});
    openCollage({page.content({0, 0, 600, 700}), kPictures[0], page.content({0, 500, 600, 800})});
    QCOMPARE(suggestion(), "");
    holdRow(1, 0);
    QCOMPARE(suggestion(), "");
    QVERIFY(!rowButton("合成一张"));
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(0));
    QCOMPARE(suggestion(), "第 2 张和第 3 张有一段内容相同，可以合成一张");
    QVERIFY(rowButton("合成一张"));

    holdRow(0, 1);
    QCOMPARE(suggestion(), "第 2 张和第 3 张有一段内容相同，可以合成一张");
    QVERIFY(!rowButton("合成一张"));
    moveTo(rowCenter(0));
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(0));
    QVERIFY(rowButton("合成一张"));

    // 输入数字时顺序没有变，两个都还在。
    typeInCollage("spacing", "7");
    QVERIFY(rowButton("合成一张"));
    QTest::mouseClick(rowButton("合成一张"), Qt::LeftButton);
    QCOMPARE(difference(copiedCollage(), stackedPictures({kPictures[0], page.page}, 7)), "");
}

// 点两下再接着拖，也能换顺序。
void CollageListTest::doubleClickedRowIsDragged()
{
    openCollage(kPictures);
    doubleClick(collageList(), rowCenter(0));
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(0));
    QMouseEvent press(QEvent::MouseButtonDblClick, rowCenter(0), collageList()->mapToGlobal(rowCenter(0)),
                      Qt::LeftButton, Qt::LeftButton, {});
    QApplication::sendEvent(collageList(), &press);
    moveTo(rowCenter(1));
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, rowCenter(1));
    QCOMPARE(difference(copiedCollage(), stackedPictures({kPictures[1], kPictures[0], kPictures[2]})), "");
}

// 从边缘附近的一行开始拖，没有朝着边缘去时，列表不滚动。
void CollageListTest::rowNearEdgeStaysPut()
{
    openCollage(QList<QImage>(12, kPictures[0]));
    scrollBar()->setValue(2 * 96);
    const QPoint near(collageList()->width() / 2, 10);
    QTest::mousePress(collageList(), Qt::LeftButton, {}, near);
    moveTo(near + QPoint(0, 15));
    QTest::qWait(100);
    QCOMPARE(scrollBar()->value(), 2 * 96);
    moveTo(near - QPoint(0, 9));
    QTRY_VERIFY(scrollBar()->value() < 2 * 96);
    QTest::mouseRelease(collageList(), Qt::LeftButton, {}, near);
    const int stopped = scrollBar()->value();
    QTest::qWait(100);
    QCOMPARE(scrollBar()->value(), stopped);
}

static const bool registered = registerTest<CollageListTest>();

#include "CollageListTest.moc"
