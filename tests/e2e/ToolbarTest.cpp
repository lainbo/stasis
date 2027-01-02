#include "support/Fixture.h"

#include <QClipboard>
#include <QLabel>
#include <QLayout>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>

// 自定义截图的工具栏：在设置里增加、移除和排列按钮，加分隔线，恢复默认。
class ToolbarTest : public Fixture {
    Q_OBJECT

private slots:
    void delayedCaptureIsHiddenByDefault();
    void buttonsCanBeRemovedAndAdded();
    void buttonsCanBeDragged();
    void separatorsCanBeAdded();
    void defaultsCanBeRestored();
    void buttonsWrapWithWindow();
    void copyAndLeaveStay();
    void hiddenButtonsKeepShortcuts();
    void longCaptureFollowsToolbar();
    void longCaptureCanAlwaysBeStopped();
    void pinnedImageKeepsAllTools();
    void unknownButtonsAreIgnored();

private:
    // bar 里从左到右的按钮，分隔线写成 |。
    static QString buttonsOf(const CaptureToolbar *bar);
    // 设置里工具栏那一块的按钮，按看到的顺序，分隔线写成 |。
    QString arranged() const { return namesIn("toolbarButtons"); }
    // 还没有放进工具栏的。
    QString available() const { return namesIn("availableButtons"); }
    QString namesIn(const QString &area) const;
    QList<QAbstractButton *> cellsIn(const QString &area) const;
    // area 里名字是 name 的第一个，没有时为空。
    QAbstractButton *cell(const QString &area, const QString &name) const;
    void click(const QString &area, const QString &name) const;
    // 把 from 拖到工具栏里的 to 的左边或右边。
    void dragTo(QAbstractButton *from, const QString &to, bool after = false) const;
    // area 现在显示的样子。
    QImage shownArea(const QString &area) const { return m_settings->findChild<QWidget *>(area)->grab().toImage(); }

    const QString kDefault = "箭头、直线 矩形、圆形、聚光灯 文字 序号 画笔 荧光笔 马赛克 | 撤销 重做 | 长截图 录屏 | "
                             "退出截图 贴到屏幕上 复制识别到的文字 保存 复制";
    const QString kButtons = "toolbarButtons";
    const QString kAvailable = "availableButtons";
};

QString ToolbarTest::buttonsOf(const CaptureToolbar *bar)
{
    QStringList names;
    for (int i = 0; i < bar->layout()->count(); ++i) {
        const QWidget *item = bar->layout()->itemAt(i)->widget();
        if (item->objectName() == "dragHandle")
            continue;
        const auto *button = qobject_cast<const QToolButton *>(item);
        names.append(button ? button->defaultAction()->text() : "|");
    }
    return names.join(' ');
}

QList<QAbstractButton *> ToolbarTest::cellsIn(const QString &area) const
{
    QList<QAbstractButton *> cells = m_settings->findChild<QWidget *>(area)->findChildren<QAbstractButton *>();
    cells.removeIf([](const QAbstractButton *cell) { return !cell->isVisible(); });
    std::ranges::sort(cells, {}, [](const QAbstractButton *cell) { return std::pair(cell->y(), cell->x()); });
    return cells;
}

QString ToolbarTest::namesIn(const QString &area) const
{
    QStringList names;
    for (const QAbstractButton *cell : cellsIn(area))
        names.append(cell->text() == "分隔线" ? "|" : cell->text());
    return names.join(' ');
}

QAbstractButton *ToolbarTest::cell(const QString &area, const QString &name) const
{
    const auto cells = cellsIn(area);
    const auto found = std::ranges::find(cells, name, &QAbstractButton::text);
    return found != cells.end() ? *found : nullptr;
}

void ToolbarTest::click(const QString &area, const QString &name) const
{
    QAbstractButton *button = cell(area, name);
    QVERIFY2(button, qPrintable("没有显示：" + name));
    QTest::mouseClick(button, Qt::LeftButton);
}

void ToolbarTest::dragTo(QAbstractButton *from, const QString &to, bool after) const
{
    const QAbstractButton *target = cell(kButtons, to);
    const QPoint side(after ? target->width() - 2 : 2, target->height() / 2);
    drag(from, from->rect().center(), from->mapFromGlobal(target->mapToGlobal(side)));
}

// 默认和以前一样，只是没有延时截图。它的快捷键仍然可用。
void ToolbarTest::delayedCaptureIsHiddenByDefault()
{
    QCOMPARE(buttonsOf(toolbar()),
             "箭头 矩形 文字 序号 画笔 荧光笔 马赛克 | 撤销 重做 | 长截图 录屏 | "
             "退出截图 贴到屏幕上 复制识别到的文字 保存 复制");
    QTest::keyClick(m_overlay, Qt::Key_T);
    QVERIFY(m_overlay->findChild<CaptureToolbar *>("delayMenu")->isVisible());

    openSettingsPage("工具栏");
    QCOMPARE(arranged(), kDefault);
    QCOMPARE(available(), "| 延时截图");
}

void ToolbarTest::buttonsCanBeRemovedAndAdded()
{
    openSettingsPage("工具栏");
    // 只显示图标的按钮，鼠标停在上面时说明是什么。
    QCOMPARE(cell(kButtons, "马赛克")->toolTip(), "马赛克");
    // 同时出现底色，看得出可以点。
    const QImage idle = cell(kButtons, "马赛克")->grab().toImage();
    pointAt(cell(kButtons, "马赛克"));
    QVERIFY(difference(cell(kButtons, "马赛克")->grab().toImage(), idle) != "");
    click(kButtons, "荧光笔");
    click(kButtons, "箭头、直线");
    click(kAvailable, "延时截图");
    const QString changed = "矩形、圆形、聚光灯 文字 序号 画笔 马赛克 | 撤销 重做 | 长截图 录屏 | "
                            "退出截图 贴到屏幕上 复制识别到的文字 保存 复制 延时截图";
    QCOMPARE(arranged(), changed);
    QCOMPARE(available(), "| 箭头、直线 荧光笔");

    openWithSelection();
    QCOMPARE(buttonsOf(toolbar()),
             "矩形 文字 序号 画笔 马赛克 | 撤销 重做 | 长截图 录屏 | "
             "退出截图 贴到屏幕上 复制识别到的文字 保存 复制 延时截图");
    clickButton(toolbar(), "延时截图");
    QVERIFY(m_overlay->findChild<CaptureToolbar *>("delayMenu")->isVisible());
    clickButton(toolbar(), "延时截图");
    QVERIFY(!m_overlay->findChild<CaptureToolbar *>("delayMenu")->isVisible());

    // 重新打开设置以后还是改过的样子，可以加回来。
    openSettingsPage("工具栏");
    QCOMPARE(arranged(), changed);
    click(kAvailable, "荧光笔");
    QCOMPARE(arranged(), changed + " 荧光笔");
    QCOMPARE(available(), "| 箭头、直线");
}

void ToolbarTest::buttonsCanBeDragged()
{
    openSettingsPage("工具栏");
    // 往前、往后，跨过换行的地方。
    dragTo(cell(kButtons, "复制"), "箭头、直线");
    dragTo(cell(kButtons, "文字"), "录屏", true);
    QCOMPARE(arranged(),
             "复制 箭头、直线 矩形、圆形、聚光灯 序号 画笔 荧光笔 马赛克 | 撤销 重做 | 长截图 录屏 文字 | "
             "退出截图 贴到屏幕上 复制识别到的文字 保存");
    // 从下面直接拖到想放的位置。
    dragTo(cell(kAvailable, "延时截图"), "录屏");
    const QString changed = "复制 箭头、直线 矩形、圆形、聚光灯 序号 画笔 荧光笔 马赛克 | 撤销 重做 | "
                            "长截图 延时截图 录屏 文字 | 退出截图 贴到屏幕上 复制识别到的文字 保存";
    QCOMPARE(arranged(), changed);
    QCOMPARE(available(), "|");

    // 一行的最后面和它左边的按钮挨着，不会跳到下一行。
    const QList<QAbstractButton *> cells = cellsIn(kButtons);
    const auto next =
        std::ranges::find_if(cells, [&](const QAbstractButton *each) { return each->y() > cells[0]->y(); });
    QVERIFY(next != cells.end());
    const QString lastInRow = (*std::prev(next))->text();
    dragTo(cell(kButtons, "复制"), lastInRow, true);
    const QStringList names = arranged().split(' ');
    QCOMPARE(names.indexOf("复制"), names.indexOf(lastInRow) + 1);
    dragTo(cell(kButtons, "复制"), "箭头、直线");
    QCOMPARE(arranged(), changed);

    // 放回原处，不变。
    dragTo(cell(kButtons, "画笔"), "荧光笔");
    dragTo(cell(kButtons, "画笔"), "序号", true);
    QCOMPARE(arranged(), changed);

    // 右键拖不动。
    QAbstractButton *number = cell(kButtons, "序号");
    const QPoint toRight = number->rect().center() + QPoint(100, 0);
    QTest::mousePress(number, Qt::RightButton, {}, number->rect().center());
    QTest::mouseEvent(QTest::MouseMove, number, Qt::RightButton, {}, toRight);
    QVERIFY(!m_settings->findChild<QLabel *>("draggedButton")->isVisible());
    QTest::mouseRelease(number, Qt::RightButton, {}, toRight);
    QCOMPARE(arranged(), changed);

    // 点的时候手抖了一两个像素，仍然算点击。
    drag(cell(kAvailable, "分隔线"), {10, 10}, {12, 10});
    QCOMPARE(arranged(), changed + " |");
    drag(cellsIn(kButtons).last(), {5, 10}, {7, 10});
    QCOMPARE(arranged(), changed);

    // 拖的时候图标跟着鼠标，工具栏里标出会放在哪里，松开以后都消失。
    QAbstractButton *pen = cell(kButtons, "画笔");
    const auto *follower = m_settings->findChild<QLabel *>("draggedButton");
    QVERIFY(!follower->isVisible());
    const QImage before = shownArea(kButtons);
    QTest::mousePress(pen, Qt::LeftButton, {}, pen->rect().center());
    const QPoint target = cell(kButtons, "撤销")->mapToGlobal(QPoint(2, 10));
    QTest::mouseMove(pen, pen->mapFromGlobal(target));
    QVERIFY(follower->isVisible());
    QVERIFY(onScreen(follower).contains(target));
    const QImage over = shownArea(kButtons);
    const QPoint line = m_settings->findChild<QWidget *>(kButtons)->mapFromGlobal(target) - QPoint(4, 0);
    QVERIFY(over.pixelColor(line * over.devicePixelRatio()) != before.pixelColor(line * over.devicePixelRatio()));
    // 中途点了右键也不算松开。
    QTest::mouseEvent(QTest::MouseRelease, pen, Qt::RightButton, {}, pen->mapFromGlobal(target));
    QVERIFY(follower->isVisible());

    // 拖到工具栏外面就是移除。没有放进去的拖到别处，什么也不变。
    const QPoint outside = pen->mapFromGlobal(m_settings->mapToGlobal(m_settings->rect().bottomRight() - QPoint(5, 5)));
    QTest::mouseMove(pen, outside);
    QVERIFY(shownArea(kButtons).pixelColor(line * over.devicePixelRatio())
            == before.pixelColor(line * over.devicePixelRatio()));
    QTest::mouseRelease(pen, Qt::LeftButton, {}, outside);
    QVERIFY(!follower->isVisible());
    QCOMPARE(arranged(), QString(changed).remove("画笔 "));
    QCOMPARE(available(), "| 画笔");
    QAbstractButton *spare = cell(kAvailable, "画笔");
    drag(spare, spare->rect().center(), spare->rect().center() + QPoint(30, 0));
    QCOMPARE(arranged(), QString(changed).remove("画笔 "));

    openWithSelection();
    QCOMPARE(buttonsOf(toolbar()),
             "复制 箭头 矩形 序号 荧光笔 马赛克 | 撤销 重做 | 长截图 延时截图 录屏 文字 | "
             "退出截图 贴到屏幕上 复制识别到的文字 保存");
}

void ToolbarTest::separatorsCanBeAdded()
{
    openSettingsPage("工具栏");
    // 分隔线可以加很多条，下面总是还有一条。
    click(kAvailable, "分隔线");
    click(kAvailable, "分隔线");
    QCOMPARE(arranged(), kDefault + " | |");
    QCOMPARE(available(), "| 延时截图");
    dragTo(cellsIn(kButtons).last(), "复制");
    dragTo(cell(kAvailable, "分隔线"), "文字");
    // 点一下移除的是点的那一条。
    QTest::mouseClick(cellsIn(kButtons).last(), Qt::LeftButton);
    QTest::mouseClick(cellsIn(kButtons)[8], Qt::LeftButton);
    QCOMPARE(arranged(),
             "箭头、直线 矩形、圆形、聚光灯 | 文字 序号 画笔 荧光笔 马赛克 撤销 重做 | 长截图 录屏 | "
             "退出截图 贴到屏幕上 复制识别到的文字 保存 | 复制");
    openWithSelection();
    QCOMPARE(buttonsOf(toolbar()),
             "箭头 矩形 | 文字 序号 画笔 荧光笔 马赛克 撤销 重做 | 长截图 录屏 | "
             "退出截图 贴到屏幕上 复制识别到的文字 保存 | 复制");
}

// 点一下就恢复，不再问一次。
void ToolbarTest::defaultsCanBeRestored()
{
    openSettingsPage("工具栏");
    auto *restore = m_settings->findChild<QPushButton *>("restoreToolbar");
    QVERIFY(!restore->isEnabled());
    click(kButtons, "保存");
    click(kAvailable, "延时截图");
    click(kAvailable, "分隔线");
    QVERIFY(restore->isEnabled());
    clickPushButton(m_settings.get(), "恢复默认");
    QCOMPARE(arranged(), kDefault);
    QCOMPARE(available(), "| 延时截图");
    QVERIFY(!restore->isEnabled());
    openWithSelection();
    QVERIFY(buttonIn(toolbar(), "保存"));
    QVERIFY(!buttonIn(toolbar(), "延时截图"));
}

// 拖动窗口的边缘时，一行放得下的按钮变多或变少，下面的内容同时移动，中途画出来的画面也不重叠、不多出空白。
void ToolbarTest::buttonsWrapWithWindow()
{
    openSettingsPage("工具栏");
    struct PaintWatcher : QObject {
        const QWidget *upper = nullptr;
        const QWidget *lower = nullptr;
        QSet<int> heights;
        QSet<int> gaps;
        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::Paint) {
                heights.insert(upper->height());
                gaps.insert(lower->y() - upper->geometry().bottom());
            }
            return false;
        }
    } watcher;
    auto *upper = m_settings->findChild<QWidget *>(kButtons);
    watcher.upper = upper;
    watcher.lower = m_settings->findChild<QWidget *>(kAvailable);
    upper->installEventFilter(&watcher);
    const QString before = arranged();
    const auto rows = [this] {
        QSet<int> tops;
        for (const QAbstractButton *each : cellsIn(kButtons))
            tops.insert(each->y());
        return tops.size();
    };
    QCOMPARE(rows(), 2);
    const int height = m_settings->height();
    for (int width = 620; width <= 900; width += 10) {
        m_settings->windowHandle()->resize(width, height);
        QCoreApplication::processEvents();
    }
    QCOMPARE(rows(), 1);
    for (int width = 900; width >= 620; width -= 10) {
        m_settings->windowHandle()->resize(width, height);
        QCoreApplication::processEvents();
    }
    QCOMPARE(rows(), 2);
    QCOMPARE(arranged(), before);
    QCOMPARE(watcher.heights.size(), 2);
    QCOMPARE(watcher.gaps.size(), 1);
}

// 复制和退出不能移除，只能换位置。其他的都可以移除。
void ToolbarTest::copyAndLeaveStay()
{
    openSettingsPage("工具栏");
    const auto *problem = m_settings->findChild<QWidget *>(kButtons)->parentWidget()->findChild<QLabel *>("problem");
    const auto removable = [this]() -> QAbstractButton * {
        const auto cells = cellsIn(kButtons);
        const auto found = std::ranges::find_if(
            cells, [](const QAbstractButton *cell) { return cell->text() != "复制" && cell->text() != "退出截图"; });
        return found != cells.end() ? *found : nullptr;
    };
    for (qsizetype left = cellsIn(kButtons).size() - 1; removable(); --left) {
        QTest::mouseClick(removable(), Qt::LeftButton);
        QCOMPARE(cellsIn(kButtons).size(), left);
        QVERIFY(!problem->isVisible());
    }
    QCOMPARE(arranged(), "退出截图 复制");

    // 点一下，或者拖到外面，都还在原处，并且说明原因。
    for (const QString &name : {"复制", "退出截图"}) {
        click(kButtons, name);
        QCOMPARE(arranged(), "退出截图 复制");
        QVERIFY(problem->isVisible());
        QCOMPARE(problem->text(), "“复制”和“退出截图”要留在工具栏里");
        QVERIFY(problem->width() >= problem->sizeHint().width());
        // 做了别的改动就收起。
        click(kAvailable, "分隔线");
        QVERIFY(!problem->isVisible());
        QAbstractButton *button = cell(kButtons, name);
        drag(button, button->rect().center(), button->rect().center() + QPoint(0, 100));
        QCOMPARE(arranged(), "退出截图 复制 |");
        QVERIFY(problem->isVisible());
        click(kButtons, "分隔线");
    }
    dragTo(cell(kButtons, "复制"), "退出截图");
    QCOMPARE(arranged(), "复制 退出截图");
    openWithSelection();
    QCOMPARE(buttonsOf(toolbar()), "复制 退出截图");
    clickButton(toolbar(), "复制");
    QVERIFY(!QGuiApplication::clipboard()->image().isNull());
}

// 移除的只是按钮。
void ToolbarTest::hiddenButtonsKeepShortcuts()
{
    QSettings().setValue("toolbar/buttons", QStringList{"leave", "copy"});
    openWithSelection();
    QCOMPARE(buttonsOf(toolbar()), "退出截图 复制");
    const QImage blank = exported();
    QTest::keyClick(m_overlay, Qt::Key_1);
    QVERIFY(propertyBar()->isVisible());
    // 二级菜单比工具栏宽，仍然在它下面，右边对齐。
    QCOMPARE(propertyBar()->geometry().right(), toolbar()->geometry().right());
    QVERIFY(propertyBar()->y() > toolbar()->geometry().bottom());
    QVERIFY(m_overlay->rect().contains(propertyBar()->geometry()));
    drag(m_overlay, {200, 150}, {300, 250});
    QVERIFY(difference(exported(), blank) != "");
    QTest::keySequence(m_overlay, QKeySequence::Undo);
    QCOMPARE(difference(exported(), blank), "");
    QTest::keySequence(m_overlay, QKeySequence::Redo);
    QVERIFY(difference(exported(), blank) != "");
    const QImage drawn = exported();
    QTemporaryDir directory;
    saveWith([&](QFileDialog *dialog) {
        dialog->selectFile(directory.filePath("截图.png"));
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(difference(QImage(directory.filePath("截图.png")), drawn), "");

    openWithSelection();
    QTest::keyClick(m_overlay, Qt::Key_F);
    QCOMPARE(pins().size(), 1);
}

// 滚动时没有撤销和重做，它们空出来的地方不留多余的分隔线。
void ToolbarTest::longCaptureFollowsToolbar()
{
    ScrollingPage page;
    startLongCapture(page);
    QCOMPARE(buttonsOf(scrollToolbar()),
             "箭头 矩形 文字 序号 画笔 荧光笔 马赛克 | 长截图 纵向 横向 录屏 | "
             "退出截图 贴到屏幕上 复制识别到的文字 保存 复制");
    QSettings().setValue(
        "toolbar/buttons",
        QStringList{"undo", "separator", "copy", "longCapture", "separator", "leave", "separator", "redo"});
    startLongCapture(page);
    QCOMPARE(buttonsOf(scrollToolbar()), "复制 长截图 纵向 横向 | 退出截图");
}

// 工具栏里没有长截图的按钮时，用快捷键开始，滚动时仍然有停下来和换方向的按钮。没有显示的工具也能用快捷键。
void ToolbarTest::longCaptureCanAlwaysBeStopped()
{
    QSettings().setValue("toolbar/buttons", QStringList{"copy", "leave"});
    ScrollingPage page({5000, 5000});
    const auto start = [&] {
        open({{QRect({}, kScreenSize), page.screen()}});
        drag(m_overlay, kSelection.topLeft(), kSelection.topLeft() + QPoint(kSelection.width(), kSelection.height()));
        QTest::keyClick(m_overlay, Qt::Key_L);
        QVERIFY(QTest::qWaitForWindowActive(scrollToolbar()));
        page.sendFrame();
    };
    start();
    QCOMPARE(buttonsOf(scrollToolbar()), "长截图 纵向 横向 | 复制 退出截图");
    clickButton(scrollToolbar(), "横向");
    page.sendFrame();
    page.scrollTo({300, 0});
    QCOMPARE(stoppedLongCapture().size(), QSize(1300, 600));

    page.scroll = {};
    start();
    QTest::keyClick(scrollToolbar(), Qt::Key_1);
    QVERIFY(!scrollToolbar());
    QVERIFY(propertyBar()->isVisible());

    start();
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keyClick(scrollToolbar(), Qt::Key_Escape);
    QCOMPARE(finished.count(), 1);
}

// 自定义的是截图的工具栏，标注贴图时仍然是全部工具。
void ToolbarTest::pinnedImageKeepsAllTools()
{
    QSettings().setValue("toolbar/buttons", QStringList{"pin", "leave", "copy"});
    annotatePin(pinSelection(plainFrame()));
    QCOMPARE(buttonsOf(toolbar()), "箭头 矩形 文字 序号 画笔 荧光笔 马赛克 | 撤销 重做 | 完成标注");
}

// 换回旧版本时，设置里可能有它还没有的按钮。
void ToolbarTest::unknownButtonsAreIgnored()
{
    QSettings().setValue("toolbar/buttons", QStringList{"copy", "fromTheFuture", "leave"});
    openWithSelection();
    QCOMPARE(buttonsOf(toolbar()), "复制 退出截图");
    openSettingsPage("工具栏");
    QCOMPARE(arranged(), "复制 退出截图");
    // 只是打开设置看看，换回新版本以后它还在。
    QCOMPARE(QSettings().value("toolbar/buttons").toStringList(), (QStringList{"copy", "fromTheFuture", "leave"}));
}

static const bool registered = registerTest<ToolbarTest>();

#include "ToolbarTest.moc"
