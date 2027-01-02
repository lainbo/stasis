#include "support/Fixture.h"
#include "support/VoiceOver.h"

#include "app/Application.h"
#include "capture/HistoryStrip.h"
#include "capture/ScreenshotArchive.h"
#include "ui/Language.h"
#include "ui/Panel.h"

#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QWheelEvent>

// 历史横条：从菜单或快捷键打开，找回以前截好的图。
class HistoryStripTest : public Fixture {
    Q_OBJECT

private slots:
    void finishedCapturesAreKept_data();
    void finishedCapturesAreKept();
    void canceledCaptureIsNotKept();
    void screenshotsSurviveRestart();
    void captureDoesNotWaitForWriting();
    void openingReadsOnlyThumbnails();
    void longScreenshotShowsItsStart();
    void expiredScreenshotsAreDeleted();
    void limitsCanBeChanged();
    void historyCanBeTurnedOff();
    void voiceOverCanTurnHistoryOff();
    void historyCanBeCleared();
    void failedWriteLeavesNothing();
    void deletedFilesDisappear();
    void emptyStripExplains();
    void stripIsAtTopOfMouseScreen();
    void wheelScrollsSideways();
    void keyboardStaysInOtherProgram();
    void stripCloses_data();
    void stripCloses();
    void pinnedStripStays();
    void newScreenshotComesFirst();
    void captureClosesUnpinnedStrip();
    void buttonsAppearUnderMouse();
    void screenshotCanBePinned();
    void screenshotCanBeSaved_data();
    void screenshotCanBeSaved();
    void screenshotCanBeDeleted();
    void hoverFollowsNarrowedStrip();
    void stripIsReadable_data();
    void stripIsReadable();
    void glassInsetKeepsContentAligned();
    void openStripFollowsLanguage();

private:
    // 打开横条，已经开着时收起，和菜单、快捷键一样。等打开动画结束，便于检查位置和内容。
    void toggle() const
    {
        HistoryStrip::toggle(*m_archive);
        finishFades(historyStrip());
    }
    // 等后台写完。
    static void waitForWriting();
    // 框选并复制，等它存好，返回复制的图片。
    QImage takeCapture(const platform::ScreenFrame &frame, const QRect &selection = kSelection);
    // 依次截下几种颜色。
    void takeColors(const QList<QColor> &colors);
    // 横条里的图片，从左到右。
    QList<QAbstractButton *> cards() const;
    void clickCard(int index) const { QTest::mouseClick(cards().at(index), Qt::LeftButton, {}, {20, 20}); }
    // 横条里名字是 name 的按钮。
    QAbstractButton *stripButton(const QString &name) const
    {
        return historyStrip()->findChild<QAbstractButton *>(name);
    }
    void click(const QString &name) const { QTest::mouseClick(stripButton(name), Qt::LeftButton); }
    // 把鼠标移到横条里的 widget 上。离屏模式下 pointAt() 会把移动发给已经收起的截图窗口。
    static void hover(const QWidget *widget);
    // 把鼠标移到第 index 张上，点出现的按钮 name。
    void clickOnCard(int index, const QString &name) const;
    // 第 index 张的正中显示的颜色。
    QColor shownColor(int index) const;
    // 剪贴板里的图片。
    static QImage copied();
    // 存着的图片，从新到旧。
    QStringList files(const QString &folder = {}) const;
    // 把第 index 张改成 days 天以前截的。从旧的开始改，次序才不会变。
    void makeOlder(int index, int days) const;
    QString emptyText() const;
    QSpinBox *spinBox(const QString &name) const { return m_settings->findChild<QSpinBox *>(name); }
};

namespace {

const QString kKeepOption = "把复制、保存和贴到屏幕上的截图存进历史截图";
constexpr qint64 kDay = 24 * 60 * 60 * 1000;

platform::ScreenFrame solidFrame(const QColor &color)
{
    return makeFrame({}, [color](int, int) { return color.rgb(); });
}

} // namespace

void HistoryStripTest::waitForWriting()
{
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
}

QImage HistoryStripTest::takeCapture(const platform::ScreenFrame &frame, const QRect &selection)
{
    // 按截下的时间排列，不会在同一毫秒里截两张。
    QTest::qWait(2);
    open({frame});
    drag(m_overlay, selection.topLeft(), selection.topLeft() + QPoint(selection.width(), selection.height()));
    const QImage image = exported();
    QTest::keySequence(m_overlay, QKeySequence::Copy);
    waitForWriting();
    return image;
}

void HistoryStripTest::takeColors(const QList<QColor> &colors)
{
    for (const QColor &color : colors)
        takeCapture(solidFrame(color));
}

QList<QAbstractButton *> HistoryStripTest::cards() const
{
    QList<QAbstractButton *> found = historyStrip()->findChildren<QAbstractButton *>("historyCard");
    std::ranges::sort(found, {}, &QWidget::x);
    return found;
}

void HistoryStripTest::hover(const QWidget *widget)
{
    const QWidget *strip = historyStrip();
    const QPoint center = widget->mapTo(strip, widget->rect().center());
    // 先移到别处，鼠标可能本来就在那里。移进一张图时按钮才出现，再移动一点才移到按钮上。
    for (const QPoint &pos : {QPoint(1, 1), center - QPoint(1, 0), center})
        QTest::mouseMove(strip->windowHandle(), pos);
    QCoreApplication::processEvents();
}

void HistoryStripTest::clickOnCard(int index, const QString &name) const
{
    QAbstractButton *card = cards().at(index);
    hover(card);
    auto *button = card->findChild<QAbstractButton *>(name);
    QVERIFY2(button && button->isVisible(), qPrintable("没有显示按钮：" + name));
    QTest::mouseClick(button, Qt::LeftButton);
}

QColor HistoryStripTest::shownColor(int index) const
{
    const QImage card = cards().at(index)->grab().toImage();
    return card.pixelColor(card.width() / 2, card.height() / 3);
}

QImage HistoryStripTest::copied()
{
    QImage image = QGuiApplication::clipboard()->image();
    image.convertTo(QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(kScale);
    return image;
}

QStringList HistoryStripTest::files(const QString &folder) const
{
    return QDir(QDir(m_archiveDir).filePath(folder)).entryList(QDir::Files, QDir::Name | QDir::Reversed);
}

void HistoryStripTest::makeOlder(int index, int days) const
{
    const QString name = files().at(index);
    const QString renamed = QString("%1.png").arg(name.chopped(4).toLongLong() - days * kDay);
    for (const QString &folder : {"", "thumbnails"}) {
        const QDir directory(QDir(m_archiveDir).filePath(folder));
        QVERIFY(QFile::rename(directory.filePath(name), directory.filePath(renamed)));
    }
}

QString HistoryStripTest::emptyText() const
{
    const auto *label = historyStrip()->findChild<QLabel *>("empty");
    return label->isVisible() ? label->text() : QString();
}

void HistoryStripTest::finishedCapturesAreKept_data()
{
    QTest::addColumn<QString>("way");
    for (const QString &way : {"复制", "保存", "贴到屏幕上"})
        QTest::newRow(qPrintable(way)) << way;
}

// 存的是画好标注的成品图，点一下就复制，和当时导出的一模一样。
void HistoryStripTest::finishedCapturesAreKept()
{
    QFETCH(QString, way);
    openWithSelection(gradientFrame());
    QVERIFY(openTool(toolSpec(Tool::Mosaic)));
    drag(m_overlay, {150, 120}, {260, 180});
    QVERIFY(openTool(toolSpec(Tool::Arrow)));
    drag(m_overlay, {200, 200}, {420, 260});
    const QImage expected = exported();
    if (way == "保存") {
        QSettings().setValue("output/savesDirectly", true);
        QTest::keySequence(m_overlay, QKeySequence::Save);
    } else {
        clickButton(toolbar(), way);
    }
    waitForWriting();
    QGuiApplication::clipboard()->clear();

    toggle();
    QCOMPARE(cards().size(), 1);
    QCOMPARE(cards().first()->text(), "1000 × 600 · " + QTime::currentTime().toString("HH:mm"));
    clickCard(0);
    QCOMPARE(difference(copied(), expected), "");
    QVERIFY(!historyStrip());

    // 长截图也算。
    QTest::qWait(2);
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 900});
    if (way == "保存")
        QTest::keySequence(scrollToolbar(), QKeySequence::Save);
    else
        clickButton(scrollToolbar(), way);
    waitForWriting();
    toggle();
    QCOMPARE(cards().size(), 2);
    QVERIFY(cards().first()->text().startsWith("1000 × 1500 · "));
    clickCard(0);
    QCOMPARE(difference(copied(), page.content(page.visible(kSelection, {}).adjusted(0, 0, 0, 900))), "");
}

void HistoryStripTest::canceledCaptureIsNotKept()
{
    QTest::keyClick(m_overlay, Qt::Key_Escape);
    waitForWriting();
    toggle();
    QVERIFY(cards().isEmpty());
}

// 退出再打开还在，新的在左边。原来按 , 打开的截图不受影响，仍然是退出就没有了。
void HistoryStripTest::screenshotsSurviveRestart()
{
    takeColors({Qt::red, Qt::green});
    const QImage blue = takeCapture(solidFrame(Qt::blue), QRect(100, 80, 200, 300));
    m_session.reset();
    m_archive = std::make_unique<ScreenshotArchive>(m_archiveDir);
    m_history = {};

    toggle();
    QCOMPARE(cards().size(), 3);
    QVERIFY(cards().first()->text().startsWith("400 × 600 · "));
    QVERIFY(sameColor(shownColor(0), Qt::blue));
    QVERIFY(sameColor(shownColor(1), Qt::green));
    QVERIFY(sameColor(shownColor(2), Qt::red));
    clickCard(0);
    QCOMPARE(difference(copied(), blue), "");

    open({plainFrame()});
    showEarlier();
    QVERIFY(!m_overlay->hasSelection());
}

// 5K 的图片编码要一秒左右，截图界面不等它。
void HistoryStripTest::captureDoesNotWaitForWriting()
{
    BusyThreads busy;
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QTest::keySequence(m_overlay, QKeySequence::Copy);
    QCOMPARE(finished.count(), 1);
    toggle();
    QVERIFY(cards().isEmpty());
    // 写完就出现。
    busy.release();
    waitForWriting();
    QCOMPARE(cards().size(), 1);
}

// 打开时只读缩略图。原图坏了也显示得出来，点了才发现，这张跟着消失，剪贴板不变。
void HistoryStripTest::openingReadsOnlyThumbnails()
{
    takeCapture(gradientFrame());
    takeColors({Qt::red});
    const QString path = QDir(m_archiveDir).filePath(files().first());
    QVERIFY(QFile::resize(path, QFileInfo(path).size() * 3 / 4));
    QVERIFY(QImage(path).isNull());
    const QSize thumbnail = QImage(QDir(m_archiveDir).filePath("thumbnails/" + files("thumbnails").first())).size();
    QVERIFY(thumbnail.width() <= 420 && thumbnail.height() <= 300);

    toggle();
    QCOMPARE(cards().size(), 2);
    QVERIFY(sameColor(shownColor(0), Qt::red));
    QGuiApplication::clipboard()->setText("原来的");
    clickCard(0);
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的");
    QVERIFY(historyStrip());
    QCOMPARE(cards().size(), 1);
}

// 很长的图整张缩小会成一条线，只显示开头。
void HistoryStripTest::longScreenshotShowsItsStart()
{
    ScrollingPage page;
    QPainter painter(&page.page);
    painter.fillRect(0, 0, 1360, 2100, Qt::red);
    painter.fillRect(0, 2100, 1360, 6900, Qt::blue);
    // 滚动时靠这些线认出滚了多远。
    for (int y = 0, step = 7; y < 9000; y += step, step = step % 31 + 5)
        painter.fillRect(20 + y % 900, y, 200, 2, Qt::white);
    painter.end();
    startLongCapture(page);
    page.scrollTo({0, 3600});
    clickButton(scrollToolbar(), "复制");
    waitForWriting();
    toggle();
    const QImage card = cards().first()->grab().toImage();
    int red = 0;
    for (int y = 0; y < card.height(); ++y) {
        for (int x = 0; x < card.width(); ++x) {
            const QColor color = card.pixelColor(x, y);
            QVERIFY(!(color.blue() > 200 && color.red() < 80));
            red += color.red() > 200 && color.blue() < 80;
        }
    }
    QVERIFY(red > card.width() * card.height() / 6);

    // Qt 默认不读展开后超过 256 MB 的图片，这里把上限改小，代替一张那么大的长图。
    const int limit = QImageReader::allocationLimit();
    QImageReader::setAllocationLimit(1);
    QGuiApplication::clipboard()->clear();
    clickCard(0);
    QCOMPARE(QImageReader::allocationLimit(), 1);
    QImageReader::setAllocationLimit(limit);
    QCOMPARE(copied().size(), QSize(1000, 4200));
    QCOMPARE(files().size(), 1);
}

// 默认保留 7 天，过期的连同缩略图一起从磁盘上删除。
void HistoryStripTest::expiredScreenshotsAreDeleted()
{
    for (int i = 0; i < 3; ++i)
        takeCapture(plainFrame());
    makeOlder(2, 8);
    makeOlder(1, 6);
    // 原图被用户删掉以后，留下的缩略图也没有用了。用户自己放进来的文件不动。
    const QString lost = QDir(m_archiveDir).filePath("thumbnails/1.png");
    QVERIFY(plainFrame().image.save(lost));
    const QString own = QDir(m_archiveDir).filePath("我的图.png");
    QVERIFY(plainFrame().image.save(own));

    m_archive = std::make_unique<ScreenshotArchive>(m_archiveDir);
    QVERIFY(QFile::remove(own));
    QCOMPARE(files().size(), 2);
    QCOMPARE(files("thumbnails"), files());
    toggle();
    QCOMPARE(cards().size(), 2);
    const QDateTime earlier = QDateTime::fromMSecsSinceEpoch(files().last().chopped(4).toLongLong());
    QCOMPARE(cards().last()->text(), "1000 × 600 · " + earlier.toString("MM-dd HH:mm"));
}

void HistoryStripTest::limitsCanBeChanged()
{
    for (int i = 0; i < 6; ++i)
        takeCapture(plainFrame());
    for (int i = 5; i > 0; --i)
        makeOlder(i, i);
    openSettingsPage("截图");
    QCOMPARE(spinBox("archiveDays")->text(), "7 天");
    QCOMPARE(spinBox("archiveLimit")->text(), "100 张");
    const auto type = [this](const QString &name, const QString &number) {
        spinBox(name)->selectAll();
        QTest::keyClicks(spinBox(name), number);
        // 还没输完，不能先删掉。
        QCOMPARE(files().size(), 6);
        QTest::keyClick(spinBox(name), Qt::Key_Return);
    };
    type("archiveDays", "14");
    QCOMPARE(files().size(), 6);
    type("archiveDays", "4");
    QCOMPARE(files().size(), 4);

    spinBox("archiveLimit")->setValue(2);
    QCOMPARE(files().size(), 2);
    // 再截一张，去掉最早的。
    const QString newest = files().first();
    takeCapture(plainFrame());
    QCOMPARE(files().size(), 2);
    QCOMPARE(files().last(), newest);
    QCOMPARE(files("thumbnails"), files());

    openSettingsPage("截图");
    QCOMPARE(spinBox("archiveDays")->value(), 4);
    QCOMPARE(spinBox("archiveLimit")->value(), 2);
}

// 关掉以后不再存新的，菜单栏里不再显示“历史截图…”，已经存下的还在，要清空才删除。
// 按 , 和 . 接着改截过的图不受影响。
void HistoryStripTest::historyCanBeTurnedOff()
{
    const auto menuItems = [] {
        QMenu *menu = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *found = qobject_cast<QMenu *>(widget); found && !found->parentWidget())
                menu = found;
        }
        preparedWindows.insert(menu);
        menu->popup({});
        QStringList items;
        for (const QAction *action : menu->actions()) {
            if (action->isVisible() && !action->isSeparator())
                items.append(action->text());
        }
        menu->close();
        return items;
    };

    m_session.reset();
    m_globalShortcuts.unregisterAll();
    auto application = std::make_unique<Application>();
    QVERIFY(menuItems().contains("历史截图…"));

    const QImage first = takeCapture(gradientFrame());
    openSettingsPage("截图");
    QVERIFY(settingsOption(kKeepOption)->isChecked());
    QTest::mouseClick(settingsOption(kKeepOption), Qt::LeftButton, {}, {10, 10});
    QVERIFY(!menuItems().contains("历史截图…"));
    QVERIFY(menuItems().contains("图片拼接…"));
    QVERIFY(menuItems().contains("视频剪辑…"));
    // 退出后重新打开，依然不显示。
    application.reset();
    m_globalShortcuts.unregisterAll();
    application = std::make_unique<Application>();
    QVERIFY(!menuItems().contains("历史截图…"));

    const QImage second = takeCapture(plainFrame());
    QCOMPARE(files().size(), 1);
    open({grayFrame()});
    showEarlier();
    QCOMPARE(difference(exported(), second), "");
    showEarlier();
    QCOMPARE(difference(exported(), first), "");
    showLater();
    showLater();
    QVERIFY(!m_overlay->hasSelection());
    m_session.reset();

    toggle();
    QCOMPARE(cards().size(), 1);
    clickOnCard(0, "delete");
    QCOMPARE(emptyText(), "历史截图已经关闭，可以在设置的“截图”里打开。");

    openSettingsPage("截图");
    QVERIFY(!settingsOption(kKeepOption)->isChecked());
    QTest::mouseClick(settingsOption(kKeepOption), Qt::LeftButton, {}, {10, 10});
    QVERIFY(menuItems().contains("历史截图…"));
    takeCapture(plainFrame());
    QCOMPARE(files().size(), 1);
}

// 旁白切换开关时不经过鼠标点击，也要马上生效。
void HistoryStripTest::voiceOverCanTurnHistoryOff()
{
    openSettingsPage("截图");
    toggleByVoiceOver(settingsOption(kKeepOption));
    QVERIFY(!settingsOption(kKeepOption)->isChecked());
    takeCapture(plainFrame());
    QCOMPARE(files(), QStringList());
}

void HistoryStripTest::historyCanBeCleared()
{
    takeColors({Qt::red, Qt::green});
    toggle();
    click("keepOpen");
    QCOMPARE(cards().size(), 2);
    openSettingsPage("截图");
    QString asked;
    answerDialogs({answerMessage("取消", &asked)});
    clickPushButton(m_settings.get(), "清空…");
    QCOMPARE(asked, "清空历史截图？\n存着的截图会全部删除，不能恢复。");
    QCOMPARE(files().size(), 2);

    answerDialogs({answerMessage("清空", &asked)});
    clickPushButton(m_settings.get(), "清空…");
    QCOMPARE(files(), QStringList());
    QCOMPARE(files("thumbnails"), QStringList());
    // 开着的横条也马上变空。
    QVERIFY(cards().isEmpty());
    QVERIFY(!emptyText().isEmpty());
}

// 磁盘写不进去时，不影响截图，也不留下半张图片。
void HistoryStripTest::failedWriteLeavesNothing()
{
    takeCapture(plainFrame());
    const QString thumbnails = QDir(m_archiveDir).filePath("thumbnails");
    setWritable(thumbnails, false);
    QGuiApplication::clipboard()->clear();
    const QImage image = takeCapture(gradientFrame());
    setWritable(thumbnails, true);
    QCOMPARE(difference(copied(), image), "");
    QCOMPARE(files().size(), 1);
    QCOMPARE(files("thumbnails"), files());
}

// 用户在文件夹里删掉了图片，不显示空的，也不会出错。
void HistoryStripTest::deletedFilesDisappear()
{
    takeColors({Qt::red, Qt::green, Qt::blue});
    QVERIFY(QFile::remove(QDir(m_archiveDir).filePath(files().first())));
    QVERIFY(QFile::remove(QDir(m_archiveDir).filePath("thumbnails/" + files("thumbnails").last())));
    toggle();
    QCOMPARE(cards().size(), 1);
    QVERIFY(sameColor(shownColor(0), Qt::green));

    // 横条开着的时候删掉的，点到它时消失，剪贴板不变。
    QGuiApplication::clipboard()->setText("原来的");
    const auto click = [this](const QString &name) { name.isEmpty() ? clickCard(0) : clickOnCard(0, name); };
    for (const QString &name : {"", "pin", "save"}) {
        QVERIFY(QDir(m_archiveDir).removeRecursively());
        click(name);
        QVERIFY(cards().isEmpty());
        QVERIFY(!emptyText().isEmpty());
        QVERIFY(pins().isEmpty());
        QVERIFY(!QApplication::activeModalWidget());
        QCOMPARE(QGuiApplication::clipboard()->text(), "原来的");
        toggle();
        takeCapture(plainFrame());
        QGuiApplication::clipboard()->setText("原来的");
        toggle();
        QCoreApplication::processEvents();
    }

    // 还没有显示过的，轮到显示时消失。
    toggle();
    toggle();
    QCOMPARE(cards().size(), 1);
    QVERIFY(QDir(m_archiveDir).removeRecursively());
    QTRY_VERIFY(cards().isEmpty());
}

void HistoryStripTest::emptyStripExplains()
{
    toggle();
    QVERIFY(historyStrip()->isVisible());
    QCOMPARE(emptyText(), "还没有历史截图。复制、保存或贴到屏幕上的截图会出现在这里。");
    toggle();
    takeCapture(plainFrame());
    toggle();
    QCOMPARE(emptyText(), "");
}

// 在鼠标所在屏幕的上边居中，张数越多越宽，不会占满整个屏幕。
void HistoryStripTest::stripIsAtTopOfMouseScreen()
{
    const auto checkPlace = [](const QScreen *screen) {
        const QRect available = screen->availableGeometry();
        const QRect place = historyStrip()->geometry();
        QCOMPARE(place.top(), available.top() + 10);
        QCOMPARE(place.height(), 240);
        QVERIFY(std::abs(place.center().x() - available.center().x()) <= 1);
        QVERIFY(place.width() <= available.width() * 0.8);
    };
    QCursor::setPos({300, 300});
    takeCapture(plainFrame());
    toggle();
    checkPlace(QGuiApplication::primaryScreen());
    const int narrow = historyStrip()->width();
    toggle();
    for (int i = 0; i < 5; ++i)
        takeCapture(plainFrame());
    toggle();
    checkPlace(QGuiApplication::primaryScreen());
    QVERIFY(historyStrip()->width() > narrow);
    toggle();

    const SecondScreen second;
    QCursor::setPos({SecondScreen::kLeft + 100, 100});
    toggle();
    QCOMPARE(historyStrip()->screen(), QGuiApplication::screens().last());
    checkPlace(QGuiApplication::screens().last());
}

// 放不下的往右滚。普通的滚轮只能上下滚，也一样用。
void HistoryStripTest::wheelScrollsSideways()
{
    for (int i = 0; i < 8; ++i)
        takeCapture(plainFrame());
    toggle();
    const QScrollBar *bar = historyStrip()->findChild<QScrollArea *>()->horizontalScrollBar();
    QCOMPARE(bar->value(), 0);
    QVERIFY(bar->maximum() > 0);
    const auto isShown = [this](int index) { return !cards().at(index)->visibleRegion().isEmpty(); };
    QVERIFY(isShown(0) && !isShown(7));
    const QPoint center = historyStrip()->rect().center();
    turnWheel(historyStrip(), center, -1);
    const int step = bar->value();
    QVERIFY(step > 0);
    turnWheel(historyStrip(), center, 1);
    QCOMPARE(bar->value(), 0);
    // 触摸板横着滑，手指移动多少就滚动多少。
    QTest::wheelEvent(historyStrip()->windowHandle(), center, {-80, 8}, {-40, 4});
    QCOMPARE(bar->value(), 40);
    turnWheel(historyStrip(), center, -50);
    QCOMPARE(bar->value(), bar->maximum());
    QVERIFY(!isShown(0) && isShown(7));

    // 删掉一张，停在原来的地方。
    click("keepOpen");
    turnWheel(historyStrip(), center, 2);
    const int before = bar->value();
    clickOnCard(5, "delete");
    QCOMPARE(cards().size(), 7);
    QCOMPARE(bar->value(), std::min(before, bar->maximum()));
    QVERIFY(bar->value() > 0);
}

// 打开和点图都不会切到 Stasis，用户可以直接在原来的程序里粘贴。
void HistoryStripTest::keyboardStaysInOtherProgram()
{
    takeColors({Qt::red, Qt::green});
    m_session.reset();
    appActivated = false;
    toggle();
    QVERIFY(historyStrip()->testAttribute(Qt::WA_ShowWithoutActivating));
    QVERIFY(historyStrip()->windowFlags().testFlag(Qt::WindowDoesNotAcceptFocus));
    QVERIFY(!QApplication::activeWindow());
    click("keepOpen");
    clickCard(1);
    QVERIFY(!QApplication::activeWindow());
    QVERIFY(!QApplication::focusWidget());
    QVERIFY(!appActivated);
}

void HistoryStripTest::stripCloses_data()
{
    QTest::addColumn<QString>("way");
    for (const QString &way : {"Esc", "点别的程序", "点自己的窗口", "再按快捷键", "关闭按钮"})
        QTest::newRow(qPrintable(way)) << way;
}

void HistoryStripTest::stripCloses()
{
    QFETCH(QString, way);
    takeCapture(plainFrame());
    openSettings();
    toggle();
    QVERIFY(historyStrip());
    // 点横条里空的地方，它还在。
    QTest::mouseClick(historyStrip(), Qt::LeftButton, {}, {5, 60});
    QVERIFY(historyStrip());
    if (way == "Esc") {
        // 键盘在别的程序里，用全局快捷键接收。
        QVERIFY(registeredHotkeys.contains(Qt::Key_Escape));
        emit registeredHotkeys.value(Qt::Key_Escape)->activated();
    } else if (way == "点别的程序") {
        FakeOutsideClicks::press(Qt::LeftButton, {10, 500});
    } else if (way == "点自己的窗口") {
        QTest::mouseClick(m_settings.get(), Qt::LeftButton, {}, {5, 5});
    } else if (way == "再按快捷键") {
        toggle();
    } else {
        click("close");
    }
    QVERIFY(!historyStrip());
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    // 收起以后，Esc 还给别的程序。
    QVERIFY(!registeredHotkeys.contains(Qt::Key_Escape));
    QVERIFY(!FakeOutsideClicks::current);
}

// 连续给四个人发图：定住以后，点图只复制，切到别的程序、点别处都不收起。
void HistoryStripTest::pinnedStripStays()
{
    const QList<QColor> colors{Qt::red, Qt::green, Qt::blue, Qt::yellow};
    takeColors(colors);
    openSettings();
    toggle();
    QVERIFY(!stripButton("keepOpen")->isChecked());
    click("keepOpen");
    QVERIFY(stripButton("keepOpen")->isChecked());
    QVERIFY(!registeredHotkeys.contains(Qt::Key_Escape));
    QVERIFY(!FakeOutsideClicks::current);

    const QRect place = historyStrip()->geometry();
    for (int i = 0; i < 4; ++i) {
        const QImage before = cards().at(i)->grab().toImage();
        clickCard(i);
        QVERIFY(historyStrip());
        QVERIFY(sameColor(mainColor(copied(), {QPoint(10, 10)}), colors.at(3 - i)));
        // 点过的一张写着“已复制”，过一会儿自己消失。
        for (int other = 0; other < 4; ++other)
            QCOMPARE(cards().at(other)->property("copied").toBool(), other == i);
        QVERIFY(!changedPixels(before, cards().at(i)->grab().toImage()).isEmpty());
        QTest::mouseClick(m_settings.get(), Qt::LeftButton, {}, {5, 5});
        QVERIFY(historyStrip());
    }
    QTRY_VERIFY(!cards().last()->property("copied").toBool());
    QCOMPARE(historyStrip()->geometry(), place);

    // 再点图钉，恢复成点一张就收起。
    click("keepOpen");
    QVERIFY(historyStrip());
    clickCard(0);
    QVERIFY(!historyStrip());

    // 定住时也能用快捷键收起，再打开时没有定住。
    toggle();
    QVERIFY(!stripButton("keepOpen")->isChecked());
    click("keepOpen");
    toggle();
    QVERIFY(!historyStrip());
    toggle();
    QVERIFY(!stripButton("keepOpen")->isChecked());
}

// 定住时又截了图，新的出现在最前面，滚动过也看得到。
void HistoryStripTest::newScreenshotComesFirst()
{
    for (int i = 0; i < 6; ++i)
        takeCapture(plainFrame());
    toggle();
    click("keepOpen");
    turnWheel(historyStrip(), historyStrip()->rect().center(), -50);
    takeColors({Qt::red});
    QCOMPARE(cards().size(), 7);
    QVERIFY(sameColor(shownColor(0), Qt::red));
    QVERIFY(cards().first()->visibleRegion().contains(cards().first()->rect().center()));
    QVERIFY(stripButton("keepOpen")->isChecked());
}

// 开始截图前收起，不会截进画面。定住的和贴图一样留在屏幕上。
void HistoryStripTest::captureClosesUnpinnedStrip()
{
    HistoryStrip::closeUnpinned();
    toggle();
    HistoryStrip::closeUnpinned();
    QVERIFY(!historyStrip());
    toggle();
    click("keepOpen");
    HistoryStrip::closeUnpinned();
    QVERIFY(historyStrip());
}

// 鼠标停在一张图上时才有三个按钮。固定图片和定住横条的图标、说明都不一样。
void HistoryStripTest::buttonsAppearUnderMouse()
{
    takeColors({Qt::red, Qt::green});
    toggle();
    const auto shown = [this](int index) {
        QStringList names;
        for (const auto *button : cards().at(index)->findChildren<QAbstractButton *>()) {
            if (button->isVisible())
                names.append(button->toolTip().section('\n', 0, 0));
        }
        return names;
    };
    const QStringList names{"贴到屏幕上", "另存为文件", "从历史截图里删除"};
    hover(historyStrip()->findChild<QLabel *>("title"));
    QCOMPARE(shown(0), QStringList());
    hover(cards().at(0));
    QCOMPARE(shown(0), names);
    QCOMPARE(shown(1), QStringList());
    // 移到按钮上，它们还在，停一会儿出现提示。
    hover(cards().at(0)->findChild<QAbstractButton *>("save"));
    QCOMPARE(shown(0), names);
    QTRY_VERIFY(m_toolTip->isVisible());
    QCOMPARE(m_toolTip->findChild<QLabel *>()->text(), "另存为文件");
    hover(cards().at(1));
    QCOMPARE(shown(0), QStringList());
    QCOMPARE(shown(1), names);
    hover(cards().at(0));
    QCOMPARE(shown(0), names);

    const QAbstractButton *keepOpen = stripButton("keepOpen");
    const auto *pin = cards().at(0)->findChild<QAbstractButton *>("pin");
    QCOMPARE(keepOpen->toolTip().section('\n', 0, 0), "不自动收起");
    QCOMPARE(stripButton("close")->toolTip(), "收起");
    const auto picture = [](const QAbstractButton *button) { return button->icon().pixmap(20, 20).toImage(); };
    QVERIFY(changedPixels(picture(keepOpen), picture(pin)).size() > 40);
}

// 图片出现在横条所在屏幕的正中，大小和截下时一样。
void HistoryStripTest::screenshotCanBePinned()
{
    const QImage image = takeCapture(gradientFrame(), QRect(10, 20, 200, 100));
    m_session.reset();
    toggle();
    click("keepOpen");
    clickOnCard(0, "pin");
    QVERIFY(historyStrip());
    QCOMPARE(pins().size(), 1);
    const QRect screen = QGuiApplication::primaryScreen()->geometry();
    const qreal scale = QGuiApplication::primaryScreen()->devicePixelRatio();
    QCOMPARE(pins().first()->size(), (QSizeF(400, 200) / scale).toSize());
    QVERIFY((pins().first()->geometry().center() - screen.center()).manhattanLength() <= 2);
    QImage shown = copiedPin(pins().first());
    shown.setDevicePixelRatio(kScale);
    QCOMPARE(difference(shown, image), "");

    // 没有定住时，横条收起。
    click("keepOpen");
    clickOnCard(0, "pin");
    QVERIFY(!historyStrip());
    QCOMPARE(pins().size(), 2);
}

void HistoryStripTest::screenshotCanBeSaved_data()
{
    QTest::addColumn<bool>("direct");
    QTest::newRow("弹出对话框") << false;
    QTest::newRow("直接保存") << true;
}

// 和截图界面里的保存一样。弹出对话框时才到前台，之后回到用户的程序。
void HistoryStripTest::screenshotCanBeSaved()
{
    QFETCH(bool, direct);
    const QImage image = takeCapture(gradientFrame());
    m_session.reset();
    QSettings().setValue("output/savesDirectly", direct);
    appActivated = false;
    previousAppRestored = false;
    for (const bool pinned : {true, false}) {
        toggle();
        if (pinned)
            click("keepOpen");
        const QString path = QDir(m_imageDir).filePath(pinned ? "定住.png" : "没有定住.png");
        if (!direct) {
            answerDialogs({[path](QDialog *dialog) {
                // 输入框里有光标时，selectFile() 不改里面的文件名。
                dialog->findChild<QLineEdit *>()->setText(path);
                QMetaObject::invokeMethod(dialog, "accept");
            }});
        }
        clickOnCard(0, "save");
        QCOMPARE(bool(historyStrip()), pinned);
        if (pinned)
            toggle();
        waitForWriting();
        QCOMPARE(appActivated, !direct);
        QCOMPARE(previousAppRestored, !direct);
    }
    const QDir directory(m_imageDir);
    const QStringList names = directory.entryList(QDir::Files);
    QCOMPARE(names.size(), 2);
    QCOMPARE(names.contains("定住.png") && names.contains("没有定住.png"), !direct);
    for (const QString &name : names) {
        QImage saved(directory.filePath(name));
        saved.convertTo(QImage::Format_ARGB32_Premultiplied);
        saved.setDevicePixelRatio(kScale);
        QCOMPARE(difference(saved, image), "");
    }
    // 不是新截的图，不会再存一份。
    QCOMPARE(files().size(), 1);
}

void HistoryStripTest::screenshotCanBeDeleted()
{
    takeColors({Qt::red, Qt::green, Qt::blue});
    toggle();
    clickOnCard(1, "delete");
    QVERIFY(historyStrip());
    QCOMPARE(cards().size(), 2);
    QVERIFY(sameColor(shownColor(0), Qt::blue));
    QVERIFY(sameColor(shownColor(1), Qt::red));
    QCOMPARE(files().size(), 2);
    QCOMPARE(files("thumbnails"), files());
}

// 删掉一张后横条变窄，图片移到了别的位置，鼠标没有动。
void HistoryStripTest::hoverFollowsNarrowedStrip()
{
    takeColors({Qt::red, Qt::green, Qt::blue});
    m_session.reset();
    toggle();
    const auto button = [this] { return cards().at(0)->findChild<QAbstractButton *>("delete"); };
    hover(cards().at(0));
    // Qt 按 QCursor::pos() 找新出现的图片里鼠标停在哪里，hover() 不改它。
    QCursor::setPos(button()->mapToGlobal(button()->rect().center()));
    QCoreApplication::processEvents();
    hover(button());
    QVERIFY(button()->underMouse());
    const int width = historyStrip()->width();
    QTest::mouseClick(button(), Qt::LeftButton);
    QVERIFY(historyStrip()->width() < width);
    const QPoint mouse = QCursor::pos();
    QVERIFY(!button()->rect().contains(button()->mapFromGlobal(mouse)));
    QVERIFY(!button()->underMouse());
    QVERIFY(cards().at(0)->rect().contains(cards().at(0)->mapFromGlobal(mouse)));
    QVERIFY(button()->isVisible());
}

void HistoryStripTest::stripIsReadable_data()
{
    QTest::addColumn<bool>("glass");
    QTest::addColumn<Qt::ColorScheme>("scheme");
    QTest::newRow("玻璃，浅色") << true << Qt::ColorScheme::Light;
    QTest::newRow("玻璃，深色") << true << Qt::ColorScheme::Dark;
    QTest::newRow("没有玻璃，浅色") << false << Qt::ColorScheme::Light;
    QTest::newRow("没有玻璃，深色") << false << Qt::ColorScheme::Dark;
}

// 系统支持时窗口底下是玻璃，自己不画底色，否则画和其他面板一样的底色。开着时换外观也跟着变。
void HistoryStripTest::stripIsReadable()
{
    QFETCH(bool, glass);
    QFETCH(Qt::ColorScheme, scheme);
    glassSupported = glass;
    takeCapture(plainFrame());
    toggle();
    FakeAppearance::current->changeSystem(scheme);
    QCoreApplication::processEvents();
    QImage strip(historyStrip()->size(), QImage::Format_ARGB32_Premultiplied);
    strip.fill(Qt::transparent);
    historyStrip()->render(&strip, {}, {}, QWidget::DrawChildren);
    const auto [background, field, text] = ui::panelColors();
    const QColor shown = strip.pixelColor(8, 120);
    QCOMPARE(shown.alpha(), glass ? 0 : 255);
    if (!glass) {
        QCOMPARE(shown, background);
        // 圆角外是透明的。
        QCOMPARE(strip.pixelColor(1, 1).alpha(), 0);
    }
    // 标题的颜色和底色差得够远。
    const auto *title = historyStrip()->findChild<QLabel *>("title");
    const QRect area = title->geometry();
    int written = 0;
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            const QColor color = strip.pixelColor(x, y);
            written += color.alpha() > 200 && std::abs(qGray(color.rgb()) - qGray(text.rgb())) < 60;
        }
    }
    QVERIFY(written > 20);
}

// 玻璃窗口四周留出透明边距时，可见内容区大小、离屏幕顶部的距离和卡片排布都保持不变。
void HistoryStripTest::glassInsetKeepsContentAligned()
{
    takeColors({Qt::red});
    toggle();
    const QRect base = historyStrip()->geometry();
    toggle();

    glassInset = 2;
    toggle();
    QWidget *strip = historyStrip();
    QVERIFY(strip);
    QCOMPARE(strip->contentsRect().size(), base.size());
    QCOMPARE(strip->y() + 2, base.y());
    QCOMPARE(strip->findChild<QScrollArea *>()->horizontalScrollBar()->maximum(), 0);

    // 定住后再新增一张截图触发刷新，边距仍然计入窗口尺寸，不会把内容区挤小或出现多余滚动条。
    click("keepOpen");
    takeCapture(plainFrame());
    QCOMPARE(strip->contentsRect().height(), base.height());
    QVERIFY(strip->contentsRect().width() > base.width());
    QCOMPARE(strip->y() + 2, base.y());
    QCOMPARE(strip->findChild<QScrollArea *>()->horizontalScrollBar()->maximum(), 0);
}

void HistoryStripTest::openStripFollowsLanguage()
{
    toggle();
    click("keepOpen");
    ui::setLanguage("en");
    QCoreApplication::processEvents();
    QCOMPARE(historyStrip()->findChild<QLabel *>("title")->text(), "Screenshot history");
    QVERIFY(emptyText().startsWith("No screenshots yet."));
    QCOMPARE(stripButton("close")->toolTip(), "Close");
}

static const bool registered = registerTest<HistoryStripTest>();

#include "HistoryStripTest.moc"
