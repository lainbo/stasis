#include "support/Fixture.h"
#include "support/VoiceOver.h"

#include "capture/ScreenRecorder.h"

#include <QApplication>
#include <QClipboard>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QRegularExpression>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>

#include <mkvparser/mkvparser.h>
#include <mkvparser/mkvreader.h>

// 录屏的画面、声音、权限和保存。
class RecordingTest : public Fixture {
    Q_OBJECT

private slots:
    void clicksAreShownInRecording_data();
    void clicksAreShownInRecording();
    void clicksCanBeHidden();
    void dentPushesScreenIn();
    void dentHasNoShadow();
    void keysAreShownInRecording();
    void manyKeysFitInRecording();
    void keysNeedAccess();
    void microphoneNeedsAccess_data();
    void microphoneNeedsAccess();
    void microphoneAnsweredAfterLeaving();
    void gifHasNoSound();
    void systemAudioIsRecorded();
    void gifPlaysRecording();
    void gifKeepsColors();
    void webmPlaysRecording();
    void recordingTimeIsShown();
    void recordingCanBePaused();
    void clicksAndKeysAreIgnoredWhilePaused();
    void pausedRecordingCanBeEnded_data();
    void pausedRecordingCanBeEnded();
    void recordingCanBeCopied();
    void recordingIsSaved();
    void recordingIsSavedElsewhereWhenFolderFails();
    void recordingFolderCanBeChanged();
    void recordingCanBeDiscarded();
    void menuBarIconShowsRecording();
    void interruptedRecordingIsKept();
    void fullDiskKeepsRecording_data();
    void fullDiskKeepsRecording();
    void quittingKeepsRecording();
    void failedRecordingIsReported_data();
    void failedRecordingIsReported();
    void recordingReturnsToPreviousApp();
    void recordingOptionsAreRemembered();
    void voiceOverCanChooseRecordingOptions();
    void recordingStartsFromLongCapture();

private:
    // openRecorder()，并开始录制。
    void startRecording(const QStringList &options = {}, const QRect &selection = kSelection);
    // 点 button 结束录制，等截图界面关闭。
    void finishRecording(const QString &button = "完成");
    // 自动保存的录屏的文件名。
    QStringList savedRecordings() const;
    // Stasis 没有任何窗口显示在屏幕上。
    static bool nothingIsShown();
    // 录屏工具栏上显示的时间和大小。
    QString recordingStatus() const { return recordingBar()->findChild<QLabel *>("status")->text(); }
    bool isRecordingOptionOn(const QString &text) const;
    // 剪贴板里的文件。
    QString copiedFile() const;
    // changes 记下的 recordingChanged 信号依次通知了哪些状态。
    static QList<RecordingState> states(const QSignalSpy &changes);
};

void RecordingTest::startRecording(const QStringList &options, const QRect &selection)
{
    openRecorder(options, selection);
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current);
}

void RecordingTest::finishRecording(const QString &button)
{
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    clickButton(recordingBar(), button);
    QVERIFY(finished.count() || finished.wait());
    QVERIFY(!FakeRecording::current);
    QVERIFY(!recordingBar());
    QVERIFY(!recordingFrame());
}

QStringList RecordingTest::savedRecordings() const
{
    return QDir(m_recordingDir).entryList(QDir::Files);
}

bool RecordingTest::nothingIsShown()
{
    return std::ranges::none_of(QApplication::topLevelWidgets(), &QWidget::isVisible);
}

bool RecordingTest::isRecordingOptionOn(const QString &text) const
{
    const auto buttons = recordingBar()->findChildren<QToolButton *>();
    return (*std::ranges::find_if(buttons, [&](const auto *button) { return button->defaultAction()->text() == text; }))
        ->isChecked();
}

QString RecordingTest::copiedFile() const
{
    return QGuiApplication::clipboard()->mimeData()->urls().value(0).toLocalFile();
}

QList<RecordingState> RecordingTest::states(const QSignalSpy &changes)
{
    QList<RecordingState> states;
    for (const QVariantList &arguments : changes)
        states.append(arguments.first().value<RecordingState>());
    return states;
}

void RecordingTest::clicksAreShownInRecording_data()
{
    QTest::addColumn<QStringList>("options");
    QTest::addColumn<Qt::MouseButton>("button");
    // 默认显示水波纹。
    QTest::newRow("水波纹") << QStringList{} << Qt::LeftButton;
    QTest::newRow("水波纹 右键") << QStringList{} << Qt::RightButton;
    QTest::newRow("凹陷") << QStringList{"凹陷"} << Qt::LeftButton;
    QTest::newRow("凹陷 GIF") << QStringList{"GIF", "凹陷"} << Qt::LeftButton;
}

void RecordingTest::clicksAreShownInRecording()
{
    QFETCH(QStringList, options);
    QFETCH(Qt::MouseButton, button);
    startRecording(options);
    const QImage blank = FakeRecording::blank();
    QCOMPARE(difference(FakeRecording::send(blank, 0), blank), "");

    // 两次点击各自显示，互不影响。
    const QList<QPoint> clicks{{150, 100}, {400, 200}};
    FakeOutsideClicks::press(button, kSelection.topLeft() + clicks[0]);
    QVERIFY(FakeOutsideClicks::reachedPage);
    QList<QRect> changed;
    for (int time = 30; time <= 330; time += 30) {
        if (time == 180)
            FakeOutsideClicks::press(button, kSelection.topLeft() + clicks[1]);
        QRegion region;
        for (const QPoint &pixel : changedPixels(blank, FakeRecording::send(blank, time)))
            region += QRect(pixel, QSize(1, 1));
        changed.append(region.boundingRect());
    }
    const qreal scale = blank.width() / qreal(kSelection.width());
    const QRect around(clicks[0] * scale - QPoint(80, 80) * scale, QSize(160, 160) * scale);
    QVERIFY(changed[2].contains(clicks[0] * scale));
    QVERIFY(around.contains(changed[2]));
    QVERIFY(changed[8].contains(clicks[1] * scale));
    // 过一会儿就消失。
    FakeRecording::send(blank, 900);
    QCOMPARE(difference(FakeRecording::send(blank, 930), blank), "");
}

void RecordingTest::clicksCanBeHidden()
{
    // 再点一次选中的效果就关掉。
    startRecording({"水波纹"});
    QVERIFY(!FakeOutsideClicks::current);
}

void RecordingTest::dentPushesScreenIn()
{
    startRecording({"凹陷"});
    // 一圈黑线，圆心是点击的位置。
    QImage frame = FakeRecording::blank();
    const QPoint center(400, 300);
    constexpr int kRadius = 50;
    {
        QPainter painter(&frame);
        painter.setPen(QPen(Qt::black, 4));
        painter.drawEllipse(center, kRadius, kRadius);
    }
    // 从圆心往右、往左，第一个深色像素离圆心多远。
    const auto distance = [&](const QImage &image, int step) {
        int offset = 0;
        while (qGray(image.pixel(center.x() + offset * step, center.y())) > 100)
            ++offset;
        return offset;
    };
    FakeOutsideClicks::press(Qt::LeftButton, kSelection.topLeft() + center / kScale);
    int smallest = kRadius;
    for (int time = 0; time <= 150; time += 30) {
        const QImage shown = FakeRecording::send(frame, time);
        smallest = std::min(smallest, distance(shown, 1));
        // 陷下去的画面仍然是对称的。
        QVERIFY(std::abs(distance(shown, 1) - distance(shown, -1)) <= 2);
    }
    // 陷进屏幕里的内容离得远，看起来变小了。
    QVERIFY2(smallest < kRadius * 0.9 && smallest > kRadius / 2, qPrintable(QString::number(smallest)));
    // 点在录屏范围的角上时，只改变画面里的部分。
    FakeRecording::send(frame, 1000);
    FakeOutsideClicks::press(Qt::LeftButton, kSelection.topLeft());
    FakeRecording::send(frame, 1030);
    QVERIFY(!changedPixels(frame, FakeRecording::send(frame, 1090)).isEmpty());
}

// 陷下去的形状靠弯折的画面看出来，亮度几乎不变，空白处只有一圈很淡的反光。
void RecordingTest::dentHasNoShadow()
{
    startRecording({"凹陷"});
    int start = 0;
    for (const QColor &color : {QColor(Qt::white), QColor(200, 205, 210), QColor(30, 30, 36)}) {
        QImage frame = FakeRecording::blank();
        frame.fill(color);
        const QPoint center(400, 300);
        FakeOutsideClicks::press(Qt::LeftButton, kSelection.topLeft() + center / kScale);
        int strongest = 0;
        for (int time = 0; time <= 600; time += 30) {
            const QImage shown = FakeRecording::send(frame, start + time);
            for (const QPoint &pixel : changedPixels(frame, shown))
                strongest = std::max(strongest, std::abs(qGray(shown.pixel(pixel)) - qGray(color.rgb())));
            // 鼠标点的地方不变暗，也不变亮。
            QCOMPARE(shown.pixelColor(center), color);
        }
        QVERIFY2(strongest >= 6 && strongest <= 40, qPrintable(QString::number(strongest)));
        start += 1000;
    }
}

void RecordingTest::keysAreShownInRecording()
{
    keyPressesAllowed = true;
    startRecording({"按键"});
    const QImage blank = FakeRecording::blank();
    const auto shownArea = [&](qint64 time) {
        QRegion region;
        for (const QPoint &pixel : changedPixels(blank, FakeRecording::send(blank, time)))
            region += QRect(pixel, QSize(1, 1));
        return region.boundingRect();
    };
    QVERIFY(shownArea(0).isEmpty());
    FakeKeyPresses::current->onPress(Qt::ControlModifier | Qt::Key_C);
    const QRect one = shownArea(100);
    // 在左下角。
    const QRect corner(0, blank.height() - 120, 300, 120);
    QVERIFY(!one.isEmpty() && corner.contains(one));
    // 接着按的排在后面。
    FakeKeyPresses::current->onPress(Qt::ControlModifier | Qt::Key_V);
    const QRect two = shownArea(500);
    QCOMPARE(two.topLeft(), one.topLeft());
    QVERIFY(two.width() > one.width() * 3 / 2);
    // 先按的先消失，剩下的移到最左边。
    const QRect rest = shownArea(2000);
    QCOMPARE(rest.topLeft(), one.topLeft());
    QVERIFY(rest.width() < two.width());
    shownArea(3000);
    QVERIFY(shownArea(3030).isEmpty());

    // 停止以后不再监听。
    finishRecording();
    QVERIFY(!FakeKeyPresses::current);
}

void RecordingTest::manyKeysFitInRecording()
{
    keyPressesAllowed = true;
    startRecording({"按键"}, {100, 80, 160, 120});
    const QImage blank = FakeRecording::blank();
    for (int key = Qt::Key_A; key <= Qt::Key_Z; ++key)
        FakeKeyPresses::current->onPress(Qt::Key(key));
    const auto shown = [&] {
        QRegion region;
        for (const QPoint &pixel : changedPixels(blank, FakeRecording::send(blank, 100)))
            region += QRect(pixel, QSize(1, 1));
        return region.boundingRect();
    };
    // 放不下时只留最近按的，右边也留出空隙。
    const QRect area = shown();
    QVERIFY(area.width() > blank.width() / 2);
    QVERIFY(area.right() < blank.width() - area.left() + 2);
}

void RecordingTest::keysNeedAccess()
{
    openRecorder();
    // 录屏的窗口层级比对话框高，不能盖着它。
    bool isCovered = true;
    QTimer::singleShot(50, this, [&] {
        isCovered = !QApplication::activeModalWidget() || recordingFrame() || recordingEdge(kSelection.topLeft());
    });
    QCOMPARE(clickAndAnswer("按键", "取消"), "显示按键需要“输入监控”权限");
    QVERIFY(!isCovered);
    QVERIFY(!accessSettingsOpened);
    QVERIFY(!isRecordingOptionOn("按键"));
    // 对话框关闭后还能继续。
    QVERIFY(recordingBar()->isVisible() && recordingFrame()->isVisible());
    QVERIFY(recordingEdge(kSelection.topLeft()));
    clickAndAnswer("按键", "打开系统设置");
    QVERIFY(accessSettingsOpened);
    QVERIFY(!isRecordingOptionOn("按键"));
    clickButton(recordingBar(), "开始录制");
    QVERIFY(!FakeKeyPresses::current);
}

void RecordingTest::microphoneNeedsAccess_data()
{
    QTest::addColumn<QString>("format");
    QTest::newRow("MP4") << "MP4";
    QTest::newRow("WebM") << "WebM";
}

void RecordingTest::microphoneNeedsAccess()
{
    QFETCH(QString, format);
    openRecorder({format});
    QCOMPARE(clickAndAnswer("麦克风", "取消"), "没有使用麦克风的权限");
    QVERIFY(!accessSettingsOpened);
    clickAndAnswer("麦克风", "打开系统设置");
    QVERIFY(accessSettingsOpened);
    QVERIFY(!isRecordingOptionOn("麦克风"));

    microphoneWillBeAllowed = true;
    clickButton(recordingBar(), "麦克风");
    QVERIFY(QTest::qWaitFor([this] { return isRecordingOptionOn("麦克风"); }));
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current->options.microphone);
}

void RecordingTest::microphoneAnsweredAfterLeaving()
{
    microphoneWillBeAllowed = true;
    openRecorder();
    clickButton(recordingBar(), "麦克风");
    // 系统还在问的时候就退出录屏。
    clickButton(recordingBar(), "录屏");
    QVERIFY(!recordingBar());
    QVERIFY(QTest::qWaitFor([] { return microphoneAllowed; }));
    clickButton(toolbar(), "录屏");
    QVERIFY(!isRecordingOptionOn("麦克风"));
    clickButton(recordingBar(), "麦克风");
    QVERIFY(isRecordingOptionOn("麦克风"));
}

void RecordingTest::gifHasNoSound()
{
    microphoneAllowed = true;
    openRecorder({"电脑声音", "麦克风", "GIF"});
    const auto buttons = recordingBar()->findChildren<QToolButton *>();
    for (const QString &name : {"电脑声音", "麦克风"}) {
        const auto sound = std::ranges::find_if(
            buttons, [&](const QToolButton *button) { return button->defaultAction()->text() == name; });
        QVERIFY(!(*sound)->isEnabled());
    }
    clickButton(recordingBar(), "开始录制");
    QVERIFY(!FakeRecording::current->options.systemAudio);
    QVERIFY(!FakeRecording::current->options.microphone);
}

void RecordingTest::systemAudioIsRecorded()
{
    // 只录电脑的声音，不需要麦克风的权限。
    startRecording({"MP4", "电脑声音"});
    QVERIFY(FakeRecording::current->options.systemAudio);
    QVERIFY(!FakeRecording::current->options.microphone);
}

void RecordingTest::gifPlaysRecording()
{
    startRecording({"GIF"});
    // 方块一步步往右移，中间停一会儿。
    const auto frame = [](int step) {
        QImage image = FakeRecording::blank();
        QPainter(&image).fillRect(20 + step * 30, 40, 60, 50, Qt::blue);
        return image;
    };
    const QList<std::pair<int, int>> sent{{0, 0}, {83, 1}, {167, 2}, {250, 2}, {1000, 2}, {1083, 3}, {1500, 3}};
    for (const auto &[time, step] : sent)
        FakeRecording::send(frame(step), time);
    const QImage last = frame(3);
    finishRecording("复制");

    QImageReader reader(copiedFile());
    QCOMPARE(reader.format(), "gif");
    QCOMPARE(reader.loopCount(), -1);
    // 没有变化的画面不重复保存，只是显示得久一些。
    QCOMPARE(reader.imageCount(), 4);
    const QList<int> delays{80, 90, 910};
    for (int step = 0; step < 4; ++step) {
        const QImage image = reader.read();
        QCOMPARE(image.pixelColor(20 + step * 30 + 5, 60), QColor(Qt::blue));
        QCOMPARE(image.pixelColor(20 + step * 30 - 5, 60), QColor(Qt::white));
        if (step < delays.size())
            QCOMPARE(reader.nextImageDelay(), delays[step]);
        else
            QCOMPARE(difference(image.convertToFormat(QImage::Format_RGB32), last), "");
    }
}

void RecordingTest::gifKeepsColors()
{
    startRecording({"GIF", "全屏"});
    // 颜色很多的画面：渐变，加上每个像素都不同的一块。
    QImage frame = FakeRecording::blank();
    for (int y = 0; y < frame.height(); ++y) {
        for (int x = 0; x < frame.width(); ++x)
            frame.setPixel(x, y,
                           x < 400 ? qRgb(x * 255 / 400, y * 255 / 600, 128) : qRgb(x % 256, y % 256, (x * y) % 256));
    }
    FakeRecording::send(frame, 0);
    // 之后换成另一种颜色很多的画面，两张都要对。
    const QImage second = frame.flipped(Qt::Horizontal);
    FakeRecording::send(second, 100);
    finishRecording("复制");
    QImageReader reader(copiedFile());
    for (const QImage &expected : {frame, second}) {
        const QImage shown = reader.read().convertToFormat(QImage::Format_RGB32);
        QCOMPARE(shown.size(), expected.size());
        // 只有 256 种颜色，每个像素的颜色会差一点，平均不能差太多。
        qint64 error = 0;
        for (int y = 0; y < shown.height(); ++y) {
            for (int x = 0; x < shown.width(); ++x) {
                const QRgb a = shown.pixel(x, y);
                const QRgb b = expected.pixel(x, y);
                error += std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) + std::abs(qBlue(a) - qBlue(b));
            }
        }
        const qreal average = qreal(error) / (shown.width() * shown.height() * 3);
        QVERIFY2(average < 14, qPrintable(QString::number(average)));
    }
}

void RecordingTest::webmPlaysRecording()
{
    startRecording({"WebM", "电脑声音"});
    constexpr int kFrames = 45;
    for (int i = 0; i < kFrames; ++i) {
        QImage frame = FakeRecording::blank();
        QPainter(&frame).fillRect(i * 10, 100, 80, 80, Qt::red);
        FakeRecording::send(frame, i * 1000 / 30);
        FakeRecording::current->handlers.onSound(QByteArray("\xfc\xff\xfe", 3), i * 20);
    }
    const QSize size = FakeRecording::current->options.size;
    finishRecording("复制");
    QVERIFY(copiedFile().endsWith(".webm"));

    // MkvReader 按系统的编码打开文件，英文版 Windows 上打不开中文的文件名。
    const QString recording = m_dataDir.filePath("recording.webm");
    QVERIFY(QFile::copy(copiedFile(), recording));
    mkvparser::MkvReader reader;
    QCOMPARE(reader.Open(recording.toLocal8Bit().constData()), 0);
    long long position = 0;
    mkvparser::EBMLHeader header;
    QCOMPARE(header.Parse(&reader, position), 0);
    QCOMPARE(header.m_docType, "webm");
    mkvparser::Segment *created = nullptr;
    QCOMPARE(mkvparser::Segment::CreateInstance(&reader, position, created), 0);
    const std::unique_ptr<mkvparser::Segment> segment(created);
    QCOMPARE(segment->Load(), 0);
    QCOMPARE(segment->GetTracks()->GetTracksCount(), 2);
    const auto *video = static_cast<const mkvparser::VideoTrack *>(segment->GetTracks()->GetTrackByIndex(0));
    QCOMPARE(video->GetCodecId(), "V_AV1");
    QCOMPARE(QSize(video->GetWidth(), video->GetHeight()), size);
    const auto *sound = static_cast<const mkvparser::AudioTrack *>(segment->GetTracks()->GetTrackByIndex(1));
    QCOMPARE(sound->GetCodecId(), "A_OPUS");
    QCOMPARE(sound->GetSamplingRate(), 48000);
    QCOMPARE(sound->GetChannels(), 2);
    // 有索引才能拖动进度条。
    QVERIFY(segment->GetCues());
    // 总长到最后一帧显示完，一帧是 1/30 秒。
    QCOMPARE(segment->GetInfo()->GetDuration() / 1000000, 1500);

    QList<int> times;
    int sounds = 0;
    for (const mkvparser::Cluster *cluster = segment->GetFirst(); cluster && !cluster->EOS();
         cluster = segment->GetNext(cluster)) {
        const mkvparser::BlockEntry *entry = nullptr;
        cluster->GetFirst(entry);
        for (; entry && !entry->EOS(); cluster->GetNext(entry, entry)) {
            const mkvparser::Block *block = entry->GetBlock();
            if (block->GetTrackNumber() == sound->GetNumber()) {
                ++sounds;
                continue;
            }
            QCOMPARE(block->IsKey(), times.isEmpty());
            times.append(int(block->GetTime(cluster) / 1000000));
        }
    }
    QCOMPARE(sounds, kFrames);
    QCOMPARE(times.size(), kFrames);
    for (int i = 0; i < kFrames; ++i)
        QCOMPARE(times[i], i * 1000 / 30);
}

void RecordingTest::recordingTimeIsShown()
{
    startRecording();
    QCOMPARE(recordingStatus(), "00:00");
    FakeRecording::send(FakeRecording::blank(), 0);
    FakeRecording::send(FakeRecording::blank(), 65'400);
    QCOMPARE(recordingStatus(), "01:05");
    FakeRecording::send(FakeRecording::blank(), 3'725'000);
    QCOMPARE(recordingStatus(), "1:02:05");
}

void RecordingTest::recordingCanBePaused()
{
    // 边框的颜色，画在录制范围的外面。
    const auto frameColor = [this] {
        const QImage image = recordingFrame()->grab().toImage();
        return image.pixelColor((kSelection.topLeft() + QPoint(kSelection.width() / 4, -2)) * image.devicePixelRatio());
    };
    openRecorder();
    const QColor waiting = frameColor();
    QSignalSpy changes(m_session.get(), &CaptureSession::recordingChanged);
    clickButton(recordingBar(), "开始录制");
    const QColor recording = frameColor();
    const QString path = FakeRecording::current->options.mp4Path;
    FakeRecording::send(FakeRecording::blank(), 5'000);
    QVERIFY(!FakeRecording::current->isPaused);
    QVERIFY(!buttonIn(recordingBar(), "继续"));

    const QRect place = buttonIn(recordingBar(), "暂停")->geometry();
    clickButton(recordingBar(), "暂停");
    QVERIFY(FakeRecording::current->isPaused);
    // 看得出现在没有在录，录到的时间还在。
    QCOMPARE(frameColor(), waiting);
    QCOMPARE(recordingStatus(), "00:05");
    QVERIFY(!buttonIn(recordingBar(), "暂停"));
    // 在同一个位置再点一下就继续。
    QCOMPARE(buttonIn(recordingBar(), "继续")->geometry(), place);

    clickButton(recordingBar(), "继续");
    QVERIFY(!FakeRecording::current->isPaused);
    QCOMPARE(frameColor(), recording);
    QVERIFY(buttonIn(recordingBar(), "暂停"));
    FakeRecording::send(FakeRecording::blank(), 6'000);
    QCOMPARE(recordingStatus(), "00:06");
    // 前后两段在同一个文件里。
    QCOMPARE(FakeRecording::current->options.mp4Path, path);
    QCOMPARE(states(changes), (QList{RecordingState::Recording, RecordingState::Paused, RecordingState::Recording}));
    finishRecording();
    QCOMPARE(savedRecordings().size(), 1);
}

// 暂停时的点击和按键不属于录屏，继续以后也不补上。
void RecordingTest::clicksAndKeysAreIgnoredWhilePaused()
{
    keyPressesAllowed = true;
    startRecording({"按键"});
    const QImage blank = FakeRecording::blank();
    FakeRecording::send(blank, 0);
    const auto clickAndPressKey = [] {
        FakeOutsideClicks::press(Qt::LeftButton, kSelection.center());
        FakeKeyPresses::current->onPress(Qt::ControlModifier | Qt::Key_C);
    };
    clickButton(recordingBar(), "暂停");
    clickAndPressKey();
    clickButton(recordingBar(), "继续");
    FakeRecording::send(blank, 30);
    QCOMPARE(difference(FakeRecording::send(blank, 130), blank), "");
    // 继续以后的照常显示。
    clickAndPressKey();
    FakeRecording::send(blank, 160);
    QVERIFY(!changedPixels(blank, FakeRecording::send(blank, 260)).isEmpty());
}

void RecordingTest::pausedRecordingCanBeEnded_data()
{
    QTest::addColumn<QString>("button");
    QTest::addColumn<int>("saved");
    QTest::newRow("完成") << "完成" << 1;
    QTest::newRow("完成并剪辑") << "完成并剪辑" << 1;
    QTest::newRow("复制") << "复制" << 0;
    QTest::newRow("放弃") << "放弃" << 0;
    QTest::newRow("退出 Stasis") << "" << 1;
}

// 不用先继续，直接就能结束。
void RecordingTest::pausedRecordingCanBeEnded()
{
    QFETCH(QString, button);
    QFETCH(int, saved);
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    clickButton(recordingBar(), "暂停");
    if (button.isEmpty()) {
        QSignalSpy finished(m_session.get(), &CaptureSession::finished);
        QVERIFY(m_session->keepRecording());
        QVERIFY(finished.wait());
    } else {
        finishRecording(button);
    }
    QCOMPARE(savedRecordings().size(), saved);
}

void RecordingTest::recordingCanBeCopied()
{
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    finishRecording("复制");
    // 粘贴到聊天软件里就是这个文件，没有另外保存一份。
    QFile file(copiedFile());
    QVERIFY(file.open(QFile::ReadOnly));
    QCOMPARE(file.readAll(), "mp4");
    QCOMPARE(savedRecordings(), QStringList());
    QVERIFY(shownInFolder.isEmpty());
    QVERIFY(file.remove());
}

// 点“完成”就保存好了，不用再选位置。
void RecordingTest::recordingIsSaved()
{
    QGuiApplication::clipboard()->setText("原来的内容");
    startRecording();
    // 开始之前就知道会存到哪里。
    const auto buttons = recordingBar()->findChildren<QToolButton *>();
    const auto *button =
        *std::ranges::find_if(buttons, [](const auto *item) { return item->defaultAction()->text() == "完成"; });
    QVERIFY2(button->toolTip().contains(QDir::toNativeSeparators(m_recordingDir)), qPrintable(button->toolTip()));
    FakeRecording::send(FakeRecording::blank(), 0);
    const QString recorded = FakeRecording::current->options.mp4Path;
    finishRecording();
    QCOMPARE(savedRecordings().size(), 1);
    // 名字里有时间。
    const QString name = savedRecordings().first();
    QVERIFY2(QRegularExpression("^录屏 \\d{4}-\\d\\d-\\d\\d \\d\\d\\.\\d\\d\\.\\d\\d\\.mp4$").match(name).hasMatch(),
             qPrintable(name));
    QFile saved(QDir(m_recordingDir).filePath(name));
    QVERIFY(saved.open(QFile::ReadOnly));
    QCOMPARE(saved.readAll(), "mp4");
    QVERIFY(!QFile::exists(recorded));
    QCOMPARE(QGuiApplication::clipboard()->text(), "原来的内容");
    // 回到用户原来的程序以后才打开文件夹，它在最前面。屏幕上没有留下别的窗口。
    QCOMPARE(shownInFolder, QStringList{saved.fileName()});
    QVERIFY(previousAppWasRestored);
    QVERIFY(nothingIsShown());
}

// 设置里的文件夹写不进去时（例如移动硬盘拔掉了），录好的内容不丢，让用户另选位置。
void RecordingTest::recordingIsSavedElsewhereWhenFolderFails()
{
    QVERIFY(QDir(m_recordingDir).removeRecursively());
    QTemporaryDir locked;
    QTemporaryDir directory;
    QFile existing(directory.filePath("录屏.mp4"));
    QVERIFY(existing.open(QFile::WriteOnly));
    existing.write("原来的文件");
    existing.close();

    QStringList warnings;
    const auto closeWarning = [&](QDialog *dialog) {
        auto *box = qobject_cast<QMessageBox *>(dialog);
        warnings.append(box->text() + box->informativeText());
        box->close();
    };
    const auto choose = [](const QString &path) {
        return [path](QDialog *dialog) {
            auto *files = qobject_cast<QFileDialog *>(dialog);
            // 用户同意了替换已有的文件。
            files->setOption(QFileDialog::DontConfirmOverwrite);
            files->findChild<QLineEdit *>("fileNameEdit")->setText(path);
            QMetaObject::invokeMethod(files, "accept");
        };
    };
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    setWritable(locked.path(), false);
    answerDialogs({closeWarning, choose(locked.filePath("录屏.mp4")), closeWarning, choose(existing.fileName())});
    finishRecording();
    setWritable(locked.path(), true);
    QCOMPARE(warnings.size(), 2);
    QVERIFY2(warnings[0].startsWith("无法保存录屏") && warnings[0].contains(QDir::toNativeSeparators(m_recordingDir)),
             qPrintable(warnings[0]));
    QVERIFY2(warnings[1].contains(QDir::toNativeSeparators(locked.path())), qPrintable(warnings[1]));
    QVERIFY(existing.open(QFile::ReadOnly));
    QCOMPARE(existing.readAll(), "mp4");
    QCOMPARE(shownInFolder, QStringList{existing.fileName()});

    // 取消就不保存了。
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    answerDialogs({closeWarning, [](QDialog *dialog) { dialog->reject(); }});
    finishRecording();
    QCOMPARE(warnings.size(), 3);
    QCOMPARE(shownInFolder.size(), 1);
}

void RecordingTest::recordingFolderCanBeChanged()
{
    const auto shownFolder = [this] { return m_settings->findChild<QLabel *>("recordingDirectory")->toolTip(); };
    // 没有选过时是系统的“影片”文件夹。
    QSettings().remove("recording/directory");
    openSettingsPage("录屏");
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)));

    const auto change = [this](const std::function<void(QFileDialog *)> &answer) {
        answerDialogs({[&](QDialog *dialog) { answer(qobject_cast<QFileDialog *>(dialog)); }});
        clickPushButton(m_settings.get(), "更改…");
    };
    const QString before = shownFolder();
    change([](QFileDialog *dialog) { dialog->reject(); });
    QCOMPARE(shownFolder(), before);
    QTemporaryDir directory;
    change([&](QFileDialog *dialog) {
        dialog->setDirectory(directory.path());
        QMetaObject::invokeMethod(dialog, "accept");
    });
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(directory.path()));
    // 名字再长也不会把按钮挤出去，看得到开头和结尾。
    const auto *label = m_settings->findChild<QLabel *>("recordingDirectory");
    QVERIFY(label->fontMetrics().horizontalAdvance(label->text()) <= label->width());
    openSettingsPage("录屏");
    QCOMPARE(shownFolder(), QDir::toNativeSeparators(directory.path()));

    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    finishRecording();
    QCOMPARE(QDir(directory.path()).entryList(QDir::Files).size(), 1);
}

void RecordingTest::recordingCanBeDiscarded()
{
    startRecording({"WebM"});
    FakeRecording::send(FakeRecording::blank(), 0);
    const QDir directory(QDir::temp().filePath("Stasis"));
    const QStringList files = directory.entryList({"*.webm"}, QDir::Files, QDir::Time);
    QVERIFY(!files.isEmpty());
    finishRecording("放弃");
    QVERIFY(!directory.exists(files.first()));
    QCOMPARE(savedRecordings(), QStringList());
    QVERIFY(shownInFolder.isEmpty());
}

// 菜单栏图标在录制和暂停时变化，由 Application 按这个信号更换。
void RecordingTest::menuBarIconShowsRecording()
{
    for (const QString &button : {"完成", "完成并剪辑", "复制", "放弃"}) {
        // 文件名里的时间精确到秒，上一段留着时会重名。
        for (const QString &file : savedRecordings())
            QVERIFY(QFile::remove(QDir(m_recordingDir).filePath(file)));
        openRecorder();
        QSignalSpy changes(m_session.get(), &CaptureSession::recordingChanged);
        clickButton(recordingBar(), "开始录制");
        QCOMPARE(states(changes), QList{RecordingState::Recording});
        finishRecording(button);
        QCOMPARE(states(changes), (QList{RecordingState::Recording, RecordingState::Stopped}));
    }
}

void RecordingTest::interruptedRecordingIsKept()
{
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QString detail;
    answerDialogs({[&](QDialog *dialog) {
        auto *box = qobject_cast<QMessageBox *>(dialog);
        detail = box->text() + box->informativeText();
        box->close();
    }});
    FakeRecording::current->handlers.onStopped("用户停止了录制");
    QVERIFY(finished.wait());
    // 说明为什么停了，录好的部分存在哪里。
    QCOMPARE(savedRecordings().size(), 1);
    QVERIFY2(detail.startsWith("录制中断") && detail.contains("用户停止了录制")
                 && detail.contains(QDir::toNativeSeparators(QDir(m_recordingDir).filePath(savedRecordings().first()))),
             qPrintable(detail));
}

void RecordingTest::fullDiskKeepsRecording_data()
{
    QTest::addColumn<QString>("format");
    for (const char *format : {"MP4", "GIF", "WebM"})
        QTest::newRow(format) << format;
}

// 磁盘写满以后文件就坏了，所以快满时先停下，存好已经录到的。
void RecordingTest::fullDiskKeepsRecording()
{
    QFETCH(QString, format);
    startRecording({format});
    FakeRecording::send(FakeRecording::blank(), 0);
    FakeRecording::send(FakeRecording::blank(), 1000);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QString detail;
    answerDialogs({[&](QDialog *dialog) {
        auto *box = qobject_cast<QMessageBox *>(dialog);
        detail = box->text() + box->informativeText();
        box->close();
    }});
    roomToRecord = false;
    FakeRecording::send(FakeRecording::blank(), 2000);
    // 正在结束时又送来一帧，不会再停一次。
    if (FakeRecording::current)
        FakeRecording::send(FakeRecording::blank(), 3000);
    QTRY_COMPARE(finished.count(), 1);
    QCOMPARE(savedRecordings().size(), 1);
    QVERIFY2(detail.startsWith("录制中断") && detail.contains("磁盘快满了")
                 && detail.contains(QDir::toNativeSeparators(QDir(m_recordingDir).filePath(savedRecordings().first()))),
             qPrintable(detail));
}

// 退出或重启 Stasis 时先存好正在录的内容，由 Application 在退出之前调用 keepRecording()。
void RecordingTest::quittingKeepsRecording()
{
    // 还没有开始录，马上就能退出。
    QVERIFY(!m_session->keepRecording());
    openRecorder();
    QVERIFY(!m_session->keepRecording());
    clickButton(recordingBar(), "开始录制");
    FakeRecording::send(FakeRecording::blank(), 0);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    QVERIFY(m_session->keepRecording());
    // 还在写文件时又点了一次退出，接着等。
    QVERIFY(m_session->keepRecording());
    QCOMPARE(savedRecordings(), QStringList());
    QVERIFY(finished.wait());
    QCOMPARE(finished.count(), 1);
    QCOMPARE(savedRecordings().size(), 1);
    // 正在退出，不再打开别的窗口。
    QVERIFY(shownInFolder.isEmpty());
    QVERIFY(nothingIsShown());

    // 点了“完成并剪辑”，还没写完就退出时，也不打开剪辑窗口。
    QVERIFY(QFile::remove(QDir(m_recordingDir).filePath(savedRecordings().first())));
    startRecording();
    FakeRecording::send(FakeRecording::blank(), 0);
    QSignalSpy trimFinished(m_session.get(), &CaptureSession::finished);
    clickButton(recordingBar(), "完成并剪辑");
    QVERIFY(m_session->keepRecording());
    QVERIFY(trimFinished.wait());
    QCOMPARE(savedRecordings().size(), 1);
    QVERIFY(shownInFolder.isEmpty());
    QVERIFY(nothingIsShown());
}

void RecordingTest::failedRecordingIsReported_data()
{
    QTest::addColumn<QString>("format");
    // 界面上写的原因。
    QTest::addColumn<QString>("reason");
    QTest::newRow("系统报告错误") << "MP4" << "没有录到画面";
    // 系统说明了为什么停止时用它的，比“没有录到画面”有用。
    QTest::newRow("一开始就被停止") << "MP4" << "没有录屏权限";
    QTest::newRow("GIF 写不进去") << "GIF" << "没能写入文件";
    QTest::newRow("WebM 写不进去") << "WebM" << "没能写入文件";
}

void RecordingTest::failedRecordingIsReported()
{
    QFETCH(QString, format);
    QFETCH(QString, reason);
    const QString directory = QDir::temp().filePath("Stasis");
    QDir().mkpath(directory);
    if (format != "MP4")
        setWritable(directory, false);
    startRecording({format});
    setWritable(directory, true);
    FakeRecording::send(FakeRecording::blank(), 0);
    QSignalSpy finished(m_session.get(), &CaptureSession::finished);
    if (format == "MP4")
        FakeRecording::error = "没有录到画面";
    QString detail;
    QTimer::singleShot(100, this, [&] {
        auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        detail = box->text() + box->informativeText();
        box->close();
    });
    if (reason == "没有录屏权限")
        FakeRecording::current->handlers.onStopped(reason);
    else
        clickButton(recordingBar(), "完成");
    QVERIFY(finished.wait());
    QVERIFY2(detail.startsWith("录屏失败") && detail.contains(reason), qPrintable(detail));
}

void RecordingTest::recordingReturnsToPreviousApp()
{
    openRecorder();
    // 开始后把前台还给用户的程序，才能马上操作它。
    frontLeft = false;
    clickButton(recordingBar(), "开始录制");
    QVERIFY(frontLeft);
    FakeRecording::send(FakeRecording::blank(), 0);
    // 录制时用户可能换了程序，录完要重新记下现在用的是哪个，结束后回到它。
    appActivated = false;
    previousAppRestored = false;
    finishRecording();
    QVERIFY(appActivated);
    QVERIFY(previousAppRestored);

    // 录制前后点别的按钮离开时也一样。
    for (const bool recording : {false, true}) {
        openRecorder();
        if (recording)
            clickButton(recordingBar(), "开始录制");
        appActivated = false;
        previousAppRestored = false;
        clickButton(recordingBar(), recording ? "放弃" : "退出截图");
        QVERIFY(appActivated);
        QVERIFY(previousAppRestored);
    }
}

void RecordingTest::recordingOptionsAreRemembered()
{
    keyPressesAllowed = true;
    microphoneAllowed = true;
    openRecorder();
    for (const QString &on : {"选区", "MP4", "水波纹"})
        QVERIFY2(isRecordingOptionOn(on), qPrintable(on));
    for (const QString &off : {"全屏", "WebM", "GIF", "电脑声音", "麦克风", "凹陷", "按键"})
        QVERIFY2(!isRecordingOptionOn(off), qPrintable(off));

    openRecorder({"全屏", "WebM", "电脑声音", "麦克风", "凹陷", "按键"});
    openRecorder();
    // 全屏除外，每次先按框选的范围。
    for (const QString &on : {"选区", "WebM", "电脑声音", "麦克风", "凹陷", "按键"})
        QVERIFY2(isRecordingOptionOn(on), qPrintable(on));
    openRecorder({"凹陷"});
    openRecorder();
    QVERIFY(!isRecordingOptionOn("水波纹"));
    QVERIFY(!isRecordingOptionOn("凹陷"));

    // 权限被收回后不再选中。
    keyPressesAllowed = false;
    microphoneAllowed = false;
    openRecorder();
    QVERIFY(!isRecordingOptionOn("麦克风"));
    QVERIFY(!isRecordingOptionOn("按键"));
}

// 旁白切换按钮时不经过鼠标点击，也要马上生效。
void RecordingTest::voiceOverCanChooseRecordingOptions()
{
    keyPressesAllowed = true;
    microphoneAllowed = true;
    const QStringList options{"WebM", "电脑声音", "麦克风", "凹陷", "按键"};
    openRecorder();
    for (const QString &option : options)
        toggleByVoiceOver(recordingBar(), option);
    openRecorder();
    for (const QString &option : options)
        QVERIFY2(isRecordingOptionOn(option), qPrintable(option));
    // 总有一种格式，再按一次还是它。点击效果可以都不选。
    toggleByVoiceOver(recordingBar(), "WebM");
    QVERIFY(isRecordingOptionOn("WebM"));
    toggleByVoiceOver(recordingBar(), "凹陷");
    QVERIFY(!isRecordingOptionOn("凹陷") && !isRecordingOptionOn("水波纹"));
    // GIF 没有声音。
    toggleByVoiceOver(recordingBar(), "GIF");
    QVERIFY(isRecordingOptionOn("GIF") && !isRecordingOptionOn("WebM"));
    QVERIFY(!buttonIn(recordingBar(), "麦克风")->isEnabled());

    // 没有权限时问一次，不选中。
    keyPressesAllowed = false;
    openRecorder();
    QString shown;
    answerDialogs({answerMessage("取消", &shown)});
    toggleByVoiceOver(recordingBar(), "按键");
    QVERIFY(shown.startsWith("显示按键需要“输入监控”权限"));
    QVERIFY(!isRecordingOptionOn("按键"));
    clickButton(recordingBar(), "开始录制");
    QVERIFY(FakeRecording::current);
}

void RecordingTest::recordingStartsFromLongCapture()
{
    ScrollingPage page;
    startLongCapture(page);
    page.scrollTo({0, 200});
    clickButton(scrollToolbar(), "录屏");
    QVERIFY(!scrollToolbar());
    QVERIFY(!FakeStream::current);
    QVERIFY(!m_overlay->isVisible());
    clickButton(recordingBar(), "开始录制");
    QCOMPARE(FakeRecording::current->options.area, QRectF(kSelection));
}

static const bool registered = registerTest<RecordingTest>();

#include "RecordingTest.moc"
