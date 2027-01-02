#include "support/Fixture.h"
#include "support/TextCheck.h"
#include "support/VoiceOver.h"

#include "app/Application.h"
#include "output/RecordingOutput.h"
#include "trim/Timeline.h"
#include "ui/Language.h"

#include <QCloseEvent>
#include <QFileDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QShortcut>
#include <QSignalSpy>

#include <qpa/qplatformdrag.h>

#include <algorithm>

using platform::TimeRange;
using trim::Timeline;

// 独立的视频剪辑窗口：空引导页、拖入/选择视频、快捷打开上次录屏、自绘播放按钮、时间轴和保留原文件的副本保存。
class TrimTest : public Fixture {
    Q_OBJECT

private slots:
    void recordingCanOpenTrim_data();
    void recordingCanOpenTrim();
    void emptyWindowCanOpenVideos();
    void videosCanBeDropped();
    void playButtonIsCustomPainted();
    void playWaitsForVideo();
    void headAndTailAreCut();
    void middleIsCutOnRelease();
    void cutsCanBeRestoredAndAdjusted();
    void tinyPartsAreIgnored();
    void cutsCanBeUndone();
    void playbackSkipsCuts();
    void frameIsShownWherePicked();
    void trimmedVideoKeepsOriginal();
    void folderCanStayClosed();
    void savingIsNotRestarted();
    void savingCanBeCanceled();
    void closingStopsReading();
    void leavingStopsSaving_data();
    void leavingStopsSaving();
    void failedSavingKeepsEverything();
    void unreadableVideoReturnsToEmpty();
    void windowsAreReused();
    void timelineShowsRecording();
    void trimIsAlwaysInMenu();
    void windowIsReadable();

private:
    // 录一段 time 毫秒的视频并点 button 结束，返回保存在哪里。
    QString record(qint64 time = kDuration, const QString &format = "MP4", const QString &button = "完成");
    // 录一段并打开剪辑窗口，等时间轴上的缩略图显示出来。
    QString openTrim(qint64 duration = kDuration);
    static QList<trim::TrimWindow *> windows();
    static trim::TrimWindow *window() { return windows().value(0); }
    static Timeline *timeline() { return window()->findChild<Timeline *>(); }
    static QString text(const QString &name) { return window()->findChild<QLabel *>(name)->text(); }
    static QPushButton *button(const QString &text);
    static QAbstractButton *playButton() { return window()->findChild<QAbstractButton *>("playButton"); }
    // 缩略图上时间 time 的位置。
    static QPoint at(qint64 time) { return {qRound(timeline()->xOf(time)), kStripY}; }
    static void dragTime(const QPoint &from, const QPoint &to) { drag(timeline(), from, to); }
    static void press(const QKeySequence &keys) { QTest::keySequence(window(), keys); }
    // 点“保存”，返回留下的几段。
    static QList<TimeRange> kept();
    // 图里最亮和最暗的地方差多少。
    static int contrastOf(const QImage &image);
    static QColor colorAt(const QPoint &pos)
    {
        return timeline()->grab().toImage().pixelColor(pos * timeline()->devicePixelRatio());
    }
    static QByteArray contents(const QString &path);
    // 菜单栏图标的菜单，要先创建 Application。
    static QMenu *applicationMenu();
    // 像系统那样把本地文件拖到剪辑窗口上。
    static bool dragOver(const QMimeData &data);
    static void dragAway();
    static void drop(const QMimeData &data);
    static bool showsDropHint() { return window()->findChild<QWidget *>("dropHint")->isVisible(); }
    // 在临时目录里建一个假视频文件，写入 content。
    QString createVideo(const QString &name, const QByteArray &content = "mp4") const;

    static constexpr qint64 kDuration = 42000;
    // 刻度和缩略图正中的高度。
    static constexpr int kRulerY = 44;
    static constexpr int kStripY = 84;
};

QString TrimTest::record(qint64 time, const QString &format, const QString &button)
{
    // 文件名里的时间精确到秒，上一段留着时会重名。
    for (const QString &file : QDir(m_recordingDir).entryList(QDir::Files))
        QFile::remove(QDir(m_recordingDir).filePath(file));
    openRecorder({format});
    clickButton(recordingBar(), "开始录制");
    FakeRecording::send(FakeRecording::blank(), 0);
    FakeRecording::send(FakeRecording::blank(), time);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(recordingBar(), button);
    [[maybe_unused]] const bool isFinished = finished.wait();
    const QStringList files = QDir(m_recordingDir).entryList(QDir::Files);
    return files.isEmpty() ? QString() : QDir(m_recordingDir).filePath(files.first());
}

QString TrimTest::openTrim(qint64 duration)
{
    const QString path = record(kDuration, "MP4", "完成并剪辑");
    FakeVideo::open(duration);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    finishFades(window());
    return path;
}

QList<trim::TrimWindow *> TrimTest::windows()
{
    QList<trim::TrimWindow *> found;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto *window = qobject_cast<trim::TrimWindow *>(widget); window && window->isVisible())
            found.append(window);
    }
    return found;
}

QPushButton *TrimTest::button(const QString &text)
{
    const auto buttons = window()->findChildren<QPushButton *>();
    const auto found =
        std::ranges::find_if(buttons, [&](const auto *item) { return item->isVisible() && item->text() == text; });
    return found == buttons.end() ? nullptr : *found;
}

QList<TimeRange> TrimTest::kept()
{
    QTest::mouseClick(button("保存"), Qt::LeftButton);
    return FakeVideoExport::current ? FakeVideoExport::current->kept : QList<TimeRange>();
}

QByteArray TrimTest::contents(const QString &path)
{
    QFile file(path);
    return file.open(QFile::ReadOnly) ? file.readAll() : QByteArray();
}

QMenu *TrimTest::applicationMenu()
{
    QMenu *menu = nullptr;
    for (QWidget *widget : QApplication::topLevelWidgets()) {
        if (auto *found = qobject_cast<QMenu *>(widget); found && !found->parentWidget())
            menu = found;
    }
    return menu;
}

bool TrimTest::dragOver(const QMimeData &data)
{
    const QPoint pos = window()->rect().center();
    return QWindowSystemInterface::handleDrag(window()->windowHandle(), &data, pos, Qt::CopyAction, Qt::LeftButton, {})
        .isAccepted();
}

void TrimTest::dragAway()
{
    QWindowSystemInterface::handleDrag(window()->windowHandle(), nullptr, {}, Qt::IgnoreAction, {}, {});
}

void TrimTest::drop(const QMimeData &data)
{
    QVERIFY(dragOver(data));
    const QPoint pos = window()->rect().center();
    QWindowSystemInterface::handleDrop(window()->windowHandle(), &data, pos, Qt::CopyAction, {}, {});
}

QString TrimTest::createVideo(const QString &name, const QByteArray &content) const
{
    const QString path = QDir(m_recordingDir).filePath(name);
    QFile file(path);
    if (file.open(QFile::WriteOnly))
        file.write(content);
    return path;
}

// 拖动的位置换算成时间时，差不到一个像素。
static bool isNear(const QList<TimeRange> &actual, const QList<TimeRange> &expected)
{
    const auto near = [](const TimeRange &a, const TimeRange &b) {
        return std::abs(a.start - b.start) <= 60 && std::abs(a.end - b.end) <= 60;
    };
    const bool isSame = std::ranges::equal(actual, expected, near);
    if (!isSame) {
        for (const TimeRange &range : actual)
            qWarning() << range.start << range.end;
    }
    return isSame;
}

void TrimTest::recordingCanOpenTrim_data()
{
    QTest::addColumn<QString>("format");
    QTest::addColumn<bool>("canTrim");
    QTest::newRow("MP4") << "MP4" << true;
    // 系统打不开这两种，不显示“完成并剪辑”。
    QTest::newRow("WebM") << "WebM" << false;
    QTest::newRow("GIF") << "GIF" << false;
}

void TrimTest::recordingCanOpenTrim()
{
    QFETCH(QString, format);
    QFETCH(bool, canTrim);
    openRecorder({format});
    clickButton(recordingBar(), "开始录制");
    QCOMPARE(buttonIn(recordingBar(), "完成并剪辑") != nullptr, canTrim);
    FakeRecording::send(FakeRecording::blank(), 0);
    FakeRecording::send(FakeRecording::blank(), kDuration);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(recordingBar(), "完成");
    QVERIFY(finished.wait());
    const QStringList files = QDir(m_recordingDir).entryList(QDir::Files);
    QCOMPARE(files.size(), 1);
    const QString saved = QDir(m_recordingDir).filePath(files.first());
    QVERIFY(saved.endsWith('.' + format.toLower()));
    QCOMPARE(shownInFolder, QStringList{saved});
    QVERIFY(windows().isEmpty());
    if (!canTrim) {
        QCOMPARE(output::lastRecording(), "");
        return;
    }
    QCOMPARE(output::lastRecording(), saved);

    // 点“完成并剪辑”存好以后直接打开剪辑窗口，先不打开文件夹，也不把前台还给上一个程序。
    shownInFolder.clear();
    previousAppRestored = false;
    const QString path = record(kDuration, "MP4", "完成并剪辑");
    QVERIFY(shownInFolder.isEmpty());
    QVERIFY(!previousAppRestored);
    QCOMPARE(windows().size(), 1);
    QCOMPARE(window()->path(), path);
    QCOMPARE(window()->windowTitle(), "视频剪辑 " + QFileInfo(path).fileName());
    QCOMPARE(FakeVideo::current->path, path);
    // 画面占满时间轴上面的地方。
    QCOMPARE(FakeVideo::current->view->width(), window()->width());
    // 还没有打开时不能剪，也不会出错。
    timeline()->grab();
    QVERIFY(!timeline()->isEnabled() && !button("保存")->isEnabled());
}

// 从菜单打开空白引导页：支持选择视频，有最近录屏时可以一键打开，打开以后也能换成别的视频。
void TrimTest::emptyWindowCanOpenVideos()
{
    m_session.reset();
    trim::showTrim({});
    QCOMPARE(windows().size(), 1);
    QCOMPARE(window()->path(), "");
    QCOMPARE(window()->windowTitle(), "视频剪辑");
    QVERIFY(button("选择视频…"));
    // 还没有录过屏，不显示“打开上次录屏”。
    QVERIFY(!button("打开上次录屏"));

    // 取消选择对话框，停留在空白页。
    answerDialogs({[](QDialog *dialog) { dialog->reject(); }});
    QTest::mouseClick(button("选择视频…"), Qt::LeftButton);
    QCOMPARE(window()->path(), "");

    // 录一段 MP4，切回空白剪辑窗口，出现“打开上次录屏”，点一下直接载入。
    const QString recorded = record();
    QEvent activate(QEvent::WindowActivate);
    QApplication::sendEvent(window(), &activate);
    QPushButton *openLast = button("打开上次录屏");
    QVERIFY(openLast);
    QVERIFY(openLast->toolTip().contains(QFileInfo(recorded).fileName()));
    QTest::mouseClick(openLast, Qt::LeftButton);
    QCOMPARE(window()->path(), recorded);
    QCOMPARE(window()->windowTitle(), "视频剪辑 " + QFileInfo(recorded).fileName());

    // 正在后台读缩略图时换成另一段视频，旧的读取马上停下，不会覆盖新视频的时间轴。
    FakeVideo::thumbnailsAreSlow = true;
    FakeVideo::open(kDuration);
    const QString other = createVideo("片段.mov", "mov");
    answerDialogs({[other](QDialog *dialog) {
        dialog->findChild<QLineEdit *>("fileNameEdit")->setText(other);
        QMetaObject::invokeMethod(dialog, "accept");
    }});
    QTest::mouseClick(button("打开…"), Qt::LeftButton);
    QCOMPARE(window()->path(), other);
    QVERIFY(QThreadPool::globalInstance()->waitForDone(1000));
    FakeVideo::thumbnailsAreSlow = false;
    FakeVideo::open(15000);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    QCOMPARE(text("original"), "原来 00:15.00");
}

// 符合格式的视频可以拖进空白页或已经打开视频的窗口，不支持的文件直接拒绝。
void TrimTest::videosCanBeDropped()
{
    m_session.reset();
    trim::showTrim({});
    const QString textFile = createVideo("说明.txt", "hello");
    const QString webmFile = createVideo("录屏.webm", "webm");
    const QString mp4File = createVideo("示例.mp4", "mp4");
    const QString movFile = createVideo("演示.MOV", "mov");

    const auto fileData = [](const QStringList &paths) {
        auto data = std::make_unique<QMimeData>();
        QList<QUrl> urls;
        for (const QString &path : paths)
            urls.append(QUrl::fromLocalFile(path));
        data->setUrls(urls);
        return data;
    };

    // 非支持格式和空拖放都不接收。每次测试结束后移开，和系统里的独立拖放一致。
    QMimeData empty;
    QVERIFY(!dragOver(empty));
    dragAway();
    QVERIFY(!dragOver(*fileData({textFile})));
    dragAway();
    QVERIFY(!dragOver(*fileData({webmFile})));
    dragAway();
    QVERIFY(!showsDropHint());

    // 拖入 MP4：先显示蓝色的拖放遮罩，移开后收起，松手后打开。
    const QImage before = window()->grab().toImage();
    const auto mp4Data = fileData({mp4File});
    QVERIFY(dragOver(*mp4Data));
    QVERIFY(showsDropHint());
    QVERIFY(window()->grab().toImage() != before);
    dragAway();
    QVERIFY(!showsDropHint());

    drop(*mp4Data);
    QVERIFY(!showsDropHint());
    QCOMPARE(window()->path(), mp4File);
    FakeVideo::open(kDuration);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    finishFades(window());

    // 已经开着视频时再拖一个 MOV：拖放时隐藏原生画面让遮罩露出来，移开恢复，松手切换。
    const auto movData = fileData({movFile});
    QVERIFY(dragOver(*movData));
    QVERIFY(showsDropHint());
    QVERIFY(!FakeVideo::current->view->isVisible());
    dragAway();
    QVERIFY(!showsDropHint());
    QVERIFY(FakeVideo::current->view->isVisible());

    drop(*movData);
    QCOMPARE(window()->path(), movFile);
    FakeVideo::open(20000);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    QCOMPARE(text("original"), "原来 00:20.00");

    // 保存期间不接收拖放，也不允许切换视频。
    dragTime(at(5000), at(10000));
    kept();
    QVERIFY(!button("打开…"));
    QVERIFY(!dragOver(*mp4Data));
}

int TrimTest::contrastOf(const QImage &image)
{
    int lo = 255;
    int hi = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const int g = qGray(image.pixel(x, y));
            lo = std::min(lo, g);
            hi = std::max(hi, g);
        }
    }
    return hi - lo;
}

// 播放/暂停按钮自己绘制，不用原生工具按钮，在浅色和深色下都有清晰对比，悬停和切换状态都会变化。
void TrimTest::playButtonIsCustomPainted()
{
    openTrim();
    QAbstractButton *play = playButton();
    QVERIFY(play);
    QVERIFY(!qobject_cast<QToolButton *>(play));
    QCOMPARE(play->accessibleName(), "播放或暂停");

    for (const Qt::ColorScheme scheme : {Qt::ColorScheme::Light, Qt::ColorScheme::Dark}) {
        FakeAppearance::current->changeSystem(scheme);
        QCoreApplication::processEvents();
        const QImage paused = play->grab().toImage();
        QVERIFY(contrastOf(paused) > 100);
        // 按下时略微缩放反馈，松开切换成播放中。
        QTest::mousePress(play, Qt::LeftButton);
        const QImage pressed = play->grab().toImage();
        QVERIFY(pressed != paused);
        QTest::mouseRelease(play, Qt::LeftButton);
        finishFades(play);
        const QImage playing = play->grab().toImage();
        QVERIFY(playing != paused);
        QVERIFY(contrastOf(playing) > 100);
        QTest::mouseClick(play, Qt::LeftButton);
        finishFades(play);
    }
}

// 视频还没有打开好时，播放按钮是淡的，点了不播放。
void TrimTest::playWaitsForVideo()
{
    record(kDuration, "MP4", "完成并剪辑");
    finishFades(window());
    QAbstractButton *play = playButton();
    const QImage waiting = play->grab().toImage();
    QTest::mouseClick(play, Qt::LeftButton);
    QVERIFY(!FakeVideo::current->isPlaying);
    QCOMPARE(play->grab().toImage(), waiting);

    FakeVideo::open(kDuration);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    QVERIFY(contrastOf(play->grab().toImage()) > contrastOf(waiting) * 2);
    QTest::mouseClick(play, Qt::LeftButton);
    QVERIFY(FakeVideo::current->isPlaying);
}

void TrimTest::headAndTailAreCut()
{
    openTrim();
    QCOMPARE(text("kept"), "剩下 00:42.00");
    QCOMPARE(text("original"), "原来 00:42.00");
    // 什么都没有剪时不用保存。
    QVERIFY(!button("保存")->isEnabled());
    // 留下的部分有强调色的边。
    QCOMPARE(colorAt({at(20000).x(), 55}), accentColor());

    const QImage before = timeline()->grab().toImage();
    QTest::mousePress(timeline(), Qt::LeftButton, {}, at(0) - QPoint(6, 0));
    QTest::mouseMove(timeline(), at(4200));
    finishFades(timeline());
    // 拖动时上面写着剪掉多少，画面是剪切的地方。
    const QRect tip(QPoint(at(4200).x() - 60, 0), QSize(120, 34));
    QVERIFY(before.copy(tip) != timeline()->grab().toImage().copy(tip));
    QVERIFY(std::abs(FakeVideo::current->now - 4200) <= 60);
    QVERIFY(text("kept").startsWith("剩下 00:37."));
    QTest::mouseRelease(timeline(), Qt::LeftButton, {}, at(4200));
    QTest::mousePress(timeline(), Qt::LeftButton, {}, at(kDuration) + QPoint(6, 0));
    QTest::mouseMove(timeline(), at(37500));
    finishFades(timeline());
    const QRect tailTip(QPoint(at(37500).x() - 60, 0), QSize(120, 34));
    QVERIFY(before.copy(tailTip) != timeline()->grab().toImage().copy(tailTip));
    QTest::mouseRelease(timeline(), Qt::LeftButton, {}, at(37500));
    QVERIFY(text("kept").startsWith("剩下 00:33."));
    QVERIFY(button("保存")->isEnabled());
    // 还能接着拖。
    dragTime(at(37500) + QPoint(6, 0), at(40000));
    QVERIFY(isNear(kept(), {{4200, 40000}}));
}

void TrimTest::middleIsCutOnRelease()
{
    openTrim();
    QTest::mousePress(timeline(), Qt::LeftButton, {}, at(16000));
    QTest::mouseMove(timeline(), at(23000));
    // 松手以前是红色的，还没有剪。
    QVERIFY(colorAt(at(19000) + QPoint(0, -29)).red() > 180 && colorAt(at(19000) + QPoint(0, -29)).blue() < 100);
    QCOMPARE(text("kept"), "剩下 00:42.00");
    QTest::mouseRelease(timeline(), Qt::LeftButton, {}, at(23000));
    QVERIFY(text("kept").startsWith("剩下 00:35.") || text("kept").startsWith("剩下 00:34."));
    QVERIFY(isNear(kept(), {{0, 16000}, {23000, kDuration}}));
    window()->close();

    // 从右往左拖也一样，和剪掉的重叠时连成一段。
    openTrim();
    dragTime(at(30000), at(25000));
    dragTime(at(20000), at(27000));
    QVERIFY(isNear(kept(), {{0, 20000}, {30000, kDuration}}));
}

void TrimTest::cutsCanBeRestoredAndAdjusted()
{
    openTrim();
    dragTime(at(16000), at(23000));
    dragTime(at(30000), at(31000));
    // 拖两边微调，剪掉多少写在这一段里，上面还是原来的提示。
    const QImage before = timeline()->grab().toImage();
    QTest::mousePress(timeline(), Qt::LeftButton, {}, at(16000));
    QTest::mouseMove(timeline(), at(14000));
    const QRect tip(0, 0, timeline()->width(), 20);
    QCOMPARE(timeline()->grab().toImage().copy(tip), before.copy(tip));
    QTest::mouseRelease(timeline(), Qt::LeftButton, {}, at(14000));
    dragTime(at(23000), at(25000));
    QVERIFY(text("kept").startsWith("剩下 00:30.") || text("kept").startsWith("剩下 00:29."));
    // 点中间就恢复，没有移动，也不会换画面。
    hover(timeline(), at(18000));
    QCOMPARE(timeline()->cursor().shape(), Qt::PointingHandCursor);
    hover(timeline(), at(14000));
    QCOMPARE(timeline()->cursor().shape(), Qt::SizeHorCursor);
    hover(timeline(), at(10000));
    QCOMPARE(timeline()->cursor().shape(), Qt::ArrowCursor);
    QTest::mouseClick(timeline(), Qt::LeftButton, {}, at(18000));
    QVERIFY(isNear(kept(), {{0, 30000}, {31000, kDuration}}));
}

// 精度到 0.01 秒：很短的录屏也能剪掉 0.05 秒，不到 0.01 秒的手抖忽略，至少保留 0.05 秒。
void TrimTest::tinyPartsAreIgnored()
{
    openTrim(600);
    QCOMPARE(text("original"), "原来 00:00.60");
    // 剪掉 0.05 秒也能成功。
    dragTime(at(0) - QPoint(6, 0), at(50));
    QVERIFY(button("保存")->isEnabled());
    QCOMPARE(text("kept"), "剩下 00:00.55");
    dragTime(at(200), at(250));
    QCOMPARE(text("kept"), "剩下 00:00.50");
    // 离边上不到 0.01 秒时连同边上一起剪掉，留下的不到 0.05 秒时不剪。
    dragTime(at(55), at(100));
    dragTime(at(500), at(595));
    QCOMPARE(text("kept"), "剩下 00:00.35");
    dragTime(at(120), at(480));
    QVERIFY(isNear(kept(), {{100, 200}, {250, 500}}));

    // 不到 0.01 秒的一小段不算。
    window()->close();
    openTrim(100);
    dragTime(at(50), at(50) + QPoint(QApplication::startDragDistance(), 0));
    QVERIFY(!button("保存")->isEnabled());
}

void TrimTest::cutsCanBeUndone()
{
    openTrim();
    press(QKeySequence::Undo);
    dragTime(at(16000), at(23000));
    dragTime(at(0) - QPoint(6, 0), at(4000));
    QVERIFY(text("kept").startsWith("剩下 00:31.") || text("kept").startsWith("剩下 00:30."));
    // 一次拖动是一步。
    press(QKeySequence::Undo);
    QVERIFY(text("kept").startsWith("剩下 00:35.") || text("kept").startsWith("剩下 00:34."));
    press(QKeySequence::Undo);
    QCOMPARE(text("kept"), "剩下 00:42.00");
    QVERIFY(!button("保存")->isEnabled());
    press(QKeySequence::Redo);
    QVERIFY(text("kept").startsWith("剩下 00:35.") || text("kept").startsWith("剩下 00:34."));
    // 又剪了一次，就不能再重做。
    dragTime(at(30000), at(32000));
    press(QKeySequence::Redo);
    QVERIFY(text("kept").startsWith("剩下 00:33.") || text("kept").startsWith("剩下 00:32."));
}

void TrimTest::playbackSkipsCuts()
{
    openTrim();
    dragTime(at(0) - QPoint(6, 0), at(4000));
    dragTime(at(16000), at(23000));
    dragTime(at(kDuration) + QPoint(6, 0), at(40000));
    const auto near = [](qint64 a, qint64 b) { return std::abs(a - b) <= 60; };

    // 停在最后时从头开始。
    QTest::mouseClick(playButton(), Qt::LeftButton);
    QVERIFY(FakeVideo::current->isPlaying);
    QVERIFY(near(FakeVideo::current->now, 4000));
    FakeVideo::current->now = 10000;
    QTRY_COMPARE(timeline()->position(), 10000);
    // 放到剪掉的地方，跳到它后面。
    FakeVideo::current->now = 16500;
    QTRY_VERIFY(near(FakeVideo::current->now, 23000));
    QTRY_VERIFY(near(timeline()->position(), 23000));
    QVERIFY(FakeVideo::current->isPlaying);
    // 放完停在结尾。
    FakeVideo::current->now = 40500;
    QTRY_VERIFY(!FakeVideo::current->isPlaying);
    QVERIFY(near(timeline()->position(), 40000));

    // 空格也能播放和暂停。
    press(Qt::Key_Space);
    QVERIFY(FakeVideo::current->isPlaying);
    press(Qt::Key_Space);
    QVERIFY(!FakeVideo::current->isPlaying);
}

void TrimTest::frameIsShownWherePicked()
{
    openTrim();
    press(Qt::Key_Space);
    // 点一下时间轴就停下来，显示那里的画面。
    QTest::mouseClick(timeline(), Qt::LeftButton, {}, at(9000));
    QVERIFY(!FakeVideo::current->isPlaying);
    QVERIFY(std::abs(FakeVideo::current->now - 9000) <= 60);
    // 右键没有作用。
    QTest::mouseClick(timeline(), Qt::RightButton, {}, at(20000));
    QVERIFY(std::abs(FakeVideo::current->now - 9000) <= 60);
    // 在刻度上拖动和在最下面的进度条轨道上拖动都只换画面，不剪，也不会和剪裁框打架。
    dragTime({at(9000).x(), kRulerY}, {at(20000).x(), kRulerY});
    QVERIFY(std::abs(FakeVideo::current->now - 20000) <= 60);
    QVERIFY(!button("保存")->isEnabled());
    const int bottomTrackY = timeline()->height() - 10;
    hover(timeline(), {at(20000).x(), bottomTrackY});
    QCOMPARE(timeline()->cursor().shape(), Qt::PointingHandCursor);
    dragTime({at(20000).x(), bottomTrackY}, {at(30000).x(), bottomTrackY});
    QVERIFY(std::abs(FakeVideo::current->now - 30000) <= 60);
    QVERIFY(!button("保存")->isEnabled());
    // 方向键一次移动一帧。
    const qint64 picked = FakeVideo::current->now;
    press(Qt::Key_Right);
    QCOMPARE(FakeVideo::current->now, picked + 33);
    press(Qt::Key_Left);
    press(Qt::Key_Left);
    QCOMPARE(FakeVideo::current->now, picked - 33);
}

// 保存时保留原视频不动，在旁边生成带时间戳的新 MP4 副本，并且保持窗口打开方便继续剪多个版本。
void TrimTest::trimmedVideoKeepsOriginal()
{
    const QString path = openTrim();
    dragTime(at(16000), at(23000));
    // 剪好的先放在别处，做完才移到原视频旁边。
    QVERIFY(isNear(kept(), {{0, 16000}, {23000, kDuration}}));
    QCOMPARE(FakeVideoExport::current->path, path);
    QVERIFY(QFileInfo(FakeVideoExport::current->target).dir() != QFileInfo(path).dir());
    QCOMPARE(text("progress"), "正在保存 0%");
    FakeVideoExport::current->onProgress(62);
    QCOMPARE(text("progress"), "正在保存 62%");
    QCOMPARE(window()->findChild<QProgressBar *>()->value(), 62);
    // 保存时不能再剪。
    QVERIFY(!timeline()->isEnabled());
    press(QKeySequence::Undo);
    QVERIFY(text("kept").startsWith("剩下 00:35.") || text("kept").startsWith("剩下 00:34."));
    QCOMPARE(contents(path), "mp4");

    FakeVideoExport::finish();
    // 窗口留在屏幕上，按钮短暂提示“已保存”，方便继续剪第二个版本。
    QCOMPARE(windows().size(), 1);
    QVERIFY(!FakeVideoExport::current);
    QVERIFY(button("已保存"));
    QTRY_VERIFY_WITH_TIMEOUT(button("保存"), 2500);

    // 原视频保持原样，旁边多出一个带时间戳的新 MP4 文件。
    QCOMPARE(contents(path), "mp4");
    QCOMPARE(shownInFolder.size(), 1);
    const QString firstSaved = shownInFolder.first();
    QVERIFY(firstSaved != path);
    QCOMPARE(QFileInfo(firstSaved).dir(), QFileInfo(path).dir());
    const QString base = QRegularExpression::escape(QFileInfo(path).completeBaseName());
    QVERIFY2(QRegularExpression(QStringLiteral("^%1 剪辑 \\d{8}-\\d{6}\\.mp4$").arg(base))
                 .match(QFileInfo(firstSaved).fileName())
                 .hasMatch(),
             qPrintable(firstSaved));
    QCOMPARE(contents(firstSaved), "trimmed");

    // 紧接着再剪一次，趁“已保存”还在时继续剪会立刻恢复成“保存”；同一秒内连续存两版也自动避免重名。
    dragTime(at(28000), at(34000));
    QVERIFY(button("保存"));
    kept();
    FakeVideoExport::finish();
    const QString secondSaved = shownInFolder.last();
    dragTime(at(2000), at(4000));
    QVERIFY(button("保存"));
    kept();
    FakeVideoExport::finish();
    const QString thirdSaved = shownInFolder.last();
    QCOMPARE(shownInFolder.size(), 3);
    QVERIFY(secondSaved != path && secondSaved != firstSaved && thirdSaved != secondSaved);
    for (const QString &copy : {secondSaved, thirdSaved}) {
        QVERIFY2(QRegularExpression(QStringLiteral("^%1 剪辑 \\d{8}-\\d{6}( \\d+)?\\.mp4$").arg(base))
                     .match(QFileInfo(copy).fileName())
                     .hasMatch(),
                 qPrintable(copy));
        QCOMPARE(contents(copy), "trimmed");
    }
    QCOMPARE(contents(path), "mp4");
    QCOMPARE(contents(firstSaved), "trimmed");

    // 剪 MOV 文件也导出成 MP4，原来的 MOV 不动。
    window()->close();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    const QString mov = createVideo("片段.mov", "mov");
    trim::showTrim(mov);
    FakeVideo::open(kDuration);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();
    finishFades(window());
    dragTime(at(10000), at(15000));
    kept();
    QVERIFY(FakeVideoExport::current->target.endsWith(".mp4"));
    FakeVideoExport::finish();
    QCOMPARE(contents(mov), "mov");
    QVERIFY(shownInFolder.last().endsWith(".mp4"));
    QVERIFY(QFileInfo(shownInFolder.last()).fileName().startsWith("片段 剪辑 "));
}

// 在设置里关掉以后，录完和剪完都不打开文件夹，仍然可以剪。
void TrimTest::folderCanStayClosed()
{
    const QString option = "录完后打开文件夹";
    openSettingsPage("录屏");
    QVERIFY(settingsOption(option) && settingsOption(option)->isChecked());
    settingsOption(option)->click();
    openSettingsPage("录屏");
    QVERIFY(!settingsOption(option)->isChecked());

    const QString path = openTrim();
    QCOMPARE(contents(path), "mp4");
    QCOMPARE(shownInFolder, QStringList());
    dragTime(at(16000), at(23000));
    kept();
    FakeVideoExport::finish();
    QCOMPARE(contents(path), "mp4");
    QCOMPARE(QDir(m_recordingDir).entryList(QDir::Files).size(), 2);
    QCOMPARE(shownInFolder, QStringList());

    toggleByVoiceOver(settingsOption(option));
    const QString reopened = record();
    QCOMPARE(shownInFolder, QStringList{reopened});
}

// 正在保存时再按一次保存，不会从头再来。
void TrimTest::savingIsNotRestarted()
{
    openTrim();
    dragTime(at(16000), at(23000));
    kept();
    const FakeVideoExport *saving = FakeVideoExport::current;
    QVERIFY(saving);
    saving->onProgress(40);
    press(QKeySequence::Save);
    QCOMPARE(FakeVideoExport::current, saving);
    QVERIFY(text("progress").contains("40"));
    FakeVideoExport::finish();
    QCOMPARE(shownInFolder.size(), 1);
}

void TrimTest::savingCanBeCanceled()
{
    const QString path = openTrim();
    dragTime(at(16000), at(23000));
    kept();
    QTest::mouseClick(button("取消"), Qt::LeftButton);
    QVERIFY(!FakeVideoExport::current);
    QCOMPARE(contents(path), "mp4");
    // 剪好的还在，可以接着剪。
    QVERIFY(text("kept").startsWith("剩下 00:35.") || text("kept").startsWith("剩下 00:34."));
    QVERIFY(timeline()->isEnabled() && button("保存")->isVisible());
    // 不保存就关掉，原来的不变，也不问。
    kept();
    frontLeft = false;
    press(QKeySequence::Close);
    QVERIFY(windows().isEmpty());
    QVERIFY(frontLeft);
    QTRY_VERIFY(!FakeVideoExport::current);
    QCOMPARE(contents(path), "mp4");
    QVERIFY(shownInFolder.isEmpty());
}

// 缩略图读到一半就关掉窗口，退出时不用等它读完。
void TrimTest::closingStopsReading()
{
    FakeVideo::thumbnailsAreSlow = true;
    record(kDuration, "MP4", "完成并剪辑");
    FakeVideo::open(kDuration);
    window()->close();
    // 关闭的窗口之后才销毁。
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(QThreadPool::globalInstance()->waitForDone(1000));
}

void TrimTest::leavingStopsSaving_data()
{
    QTest::addColumn<QString>("item");
    QTest::addColumn<int>("exitCode");
    QTest::newRow("退出") << "退出 Stasis" << 0;
    QTest::newRow("重启") << "重启 Stasis" << Application::kRestartExitCode;
}

// 正在保存时退出或重启，马上停下来，原来的文件不变。
void TrimTest::leavingStopsSaving()
{
    QFETCH(QString, item);
    QFETCH(int, exitCode);
    const QString path = openTrim();
    m_session.reset();
    m_globalShortcuts.unregisterAll();
    const Application application;
    dragTime(at(16000), at(23000));
    kept();
    QVERIFY(FakeVideoExport::current);
    const auto actions = applicationMenu()->actions();
    const auto action = std::ranges::find(actions, item, &QAction::text);
    QVERIFY(action != actions.end());
    QTimer::singleShot(0, *action, &QAction::trigger);
    QCOMPARE(QApplication::exec(), exitCode);
    QVERIFY(windows().isEmpty());
    QVERIFY(!FakeVideoExport::current);
    QCOMPARE(contents(path), "mp4");
}

void TrimTest::failedSavingKeepsEverything()
{
    const QString path = openTrim();
    dragTime(at(16000), at(23000));
    kept();
    QString shown;
    answerDialogs({answerMessage("好", &shown)});
    FakeVideoExport::finish("磁盘满了");
    QCOMPARE(shown, "无法保存录屏\n磁盘满了");
    QVERIFY(text("kept").startsWith("剩下 00:35.") || text("kept").startsWith("剩下 00:34."));

    // 剪好了，但是放不进文件夹。
    kept();
    const QString target = FakeVideoExport::current->target;
    setWritable(m_recordingDir, false);
    answerDialogs({answerMessage("好", &shown)});
    FakeVideoExport::finish();
    setWritable(m_recordingDir, true);
    QVERIFY2(shown.startsWith("无法保存录屏") && shown.contains(QDir::toNativeSeparators(m_recordingDir)),
             qPrintable(shown));
    QVERIFY(!QFile::exists(target));
    QCOMPARE(contents(path), "mp4");
    // 原视频和剪好的进度都在，可以直接再存一次。
    QVERIFY(isNear(kept(), {{0, 16000}, {23000, kDuration}}));
    FakeVideoExport::finish();
    QCOMPARE(contents(path), "mp4");
    QCOMPARE(contents(shownInFolder.last()), "trimmed");
}

void TrimTest::unreadableVideoReturnsToEmpty()
{
    record(kDuration, "MP4", "完成并剪辑");
    QString shown;
    answerDialogs({answerMessage("好", &shown)});
    FakeVideo::open(0);
    QVERIFY2(shown.startsWith("无法打开这段视频"), qPrintable(shown));
    QCOMPARE(windows().size(), 1);
    QCOMPARE(window()->path(), "");
    QVERIFY(button("选择视频…"));
}

void TrimTest::windowsAreReused()
{
    m_session.reset();
    // 空白窗口只开一个，最小化了也会恢复。
    trim::showTrim({});
    window()->showMinimized();
    trim::showTrim({});
    QCOMPARE(windows().size(), 1);
    QVERIFY(!window()->isMinimized());

    // 带着视频打开时复用空白窗口。
    const QString first = createVideo("一.mp4");
    trim::showTrim(first);
    QCOMPARE(windows().size(), 1);
    QCOMPARE(window()->path(), first);
    FakeVideo::open(kDuration);
    QThreadPool::globalInstance()->waitForDone();
    QCoreApplication::processEvents();

    // 同一个视频不再开新窗口，不同的视频开第二个窗口。
    window()->showMinimized();
    trim::showTrim(first);
    QCOMPARE(windows().size(), 1);
    QVERIFY(!window()->isMinimized());
    const QString second = createVideo("二.mp4");
    trim::showTrim(second);
    QCOMPARE(windows().size(), 2);
}

void TrimTest::timelineShowsRecording()
{
    // 没有声音时不留出波形的位置。
    openTrim();
    const int silent = timeline()->height();
    // 第一张是红的，最后一张是蓝的。
    QVERIFY(colorAt(at(1500)).red() > 200 && colorAt(at(1500)).blue() < 50);
    QVERIFY(colorAt(at(38500)).blue() > 200 && colorAt(at(38500)).red() < 80);
    window()->close();

    FakeVideo::levels = QList<float>(Timeline::kLevelCount, 0);
    std::fill(FakeVideo::levels.begin() + 128, FakeVideo::levels.end(), 1.0F);
    openTrim();
    QTRY_VERIFY(timeline()->height() > silent);
    // 后一半响，波形高。
    const auto ink = [](int from, int to) {
        const QImage image = timeline()->grab().toImage();
        const qreal ratio = timeline()->devicePixelRatio();
        const QColor back = image.pixelColor(0, 0);
        int count = 0;
        for (int y = int((kStripY + 32) * ratio); y < int((kStripY + 53) * ratio); ++y) {
            for (int x = int(from * ratio); x < int(to * ratio); ++x)
                count += image.pixelColor(x, y) != back;
        }
        return count;
    };
    QVERIFY(ink(at(24000).x(), at(40000).x()) > 4 * ink(at(2000).x(), at(18000).x()));

    // 剪掉的变淡，窄得写不下字也能恢复。
    const QColor before = colorAt(at(1500));
    dragTime(at(0) - QPoint(6, 0), at(4000));
    QVERIFY(colorAt(at(1500)).green() > before.green() + 100);
    dragTime(at(20000), at(21000));
    timeline()->grab();
    QTest::mouseClick(timeline(), Qt::LeftButton, {}, at(20500));
    QVERIFY(text("kept").startsWith("剩下 00:38.") || text("kept").startsWith("剩下 00:37."));
    dragTime(at(20000), at(23000));
    timeline()->grab();
    window()->close();

    // 录了一整天，刻度也不会挤在一起。
    openTrim(24 * 3600 * 1000);
    QCOMPARE(text("original"), "原来 24:00:00");
    timeline()->grab();
}

// 菜单栏按“截图 | 拼接、剪辑、历史 | 设置 | 重启、退出”分组，点“视频剪辑…”打开空白剪辑窗口。
void TrimTest::trimIsAlwaysInMenu()
{
    m_session.reset();
    m_globalShortcuts.unregisterAll();
    const Application application;
    QMenu *menu = applicationMenu();
    QVERIFY(menu);
    preparedWindows.insert(menu);
    menu->popup({});
    menu->close();
    QList<QStringList> groups(1);
    QAction *trimItem = nullptr;
    for (QAction *action : menu->actions()) {
        if (!action->isVisible())
            continue;
        if (action->isSeparator()) {
            groups.emplaceBack();
            continue;
        }
        groups.last().append(action->text());
        if (action->text() == "视频剪辑…")
            trimItem = action;
    }
    QCOMPARE(groups.size(), 4);
    QCOMPARE(groups[0].size(), 1);
    QVERIFY(groups[0][0].startsWith("截图"));
    QCOMPARE(groups[1], (QStringList{"图片拼接…", "视频剪辑…", "历史截图…"}));
    QVERIFY(groups[2].contains("设置…"));
    QCOMPARE(groups[3], (QStringList{"重启 Stasis", "退出 Stasis"}));
    QVERIFY(trimItem);
    trimItem->trigger();
    QCOMPARE(windows().size(), 1);
    QCOMPARE(window()->path(), "");
}

void TrimTest::windowIsReadable()
{
    const QString path = record();
    m_session.reset();
    for (const QString &language : {"zh-Hans", "en"}) {
        ui::setLanguage(language);
        trim::showTrim({});
        finishFades(window());
        QCOMPARE(textProblems(window()), QStringList());
        window()->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);

        trim::showTrim(path);
        FakeVideo::open(kDuration);
        QThreadPool::globalInstance()->waitForDone();
        QCoreApplication::processEvents();
        finishFades(window());
        QCOMPARE(textProblems(window()), QStringList());
        window()->close();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

static const bool registered = registerTest<TrimTest>();

#include "TrimTest.moc"
