#include "capture/ScreenRecorder.h"

#include "capture/CaptureToolbar.h"
#include "capture/FloatingWindow.h"
#include "capture/MouseKeys.h"
#include "capture/PanelLayout.h"
#include "capture/Shortcuts.h"
#include "output/RecordingOutput.h"
#include "platform/Windowing.h"
#include "ui/Alerts.h"
#include "ui/Colors.h"
#include "ui/Icon.h"
#include "ui/ShortcutField.h"

#include <QAction>
#include <QActionGroup>
#include <QBoxLayout>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QSettings>
#include <QWidget>

#include <algorithm>
#include <functional>

namespace stasis {

namespace {

constexpr int kFrameWidth = 3;

constexpr auto kFormatKey = "recording/format";
constexpr auto kSystemAudioKey = "recording/systemAudio";
constexpr auto kMicrophoneKey = "recording/microphone";
constexpr auto kClickEffectKey = "recording/clickEffect";
constexpr auto kKeysKey = "recording/keys";

// 开始录制以后过了多久，比如 00:05 或 1:02:05。
QString timeText(qint64 time)
{
    const qint64 seconds = time / 1000;
    const QString text = QStringLiteral("%1:%2").arg(seconds / 60 % 60, 2, 10, u'0').arg(seconds % 60, 2, 10, u'0');
    return seconds < 3600 ? text : QStringLiteral("%1:%2").arg(seconds / 3600).arg(text);
}

// 怎样在系统设置里允许使用麦克风。
QString microphoneHelp()
{
#ifdef Q_OS_WIN
    return ScreenRecorder::tr(
        "打开“麦克风访问权限”“让应用访问麦克风”和“让桌面应用访问麦克风”这三个开关，再回来点一次。");
#else
    return ScreenRecorder::tr("在“麦克风”的列表里打开 Stasis 的开关，再回来点一次。");
#endif
}

} // namespace

// 同时用作保存的设置和文件的扩展名。
struct ScreenRecorder::FormatOption {
    recording::Format format;
    QString name;
    QString suffix;
    QString detail;
};

// 录制范围的边框，画在范围外面。范围贴着屏幕边缘的那一边画在里面，否则看不见。鼠标的操作都交给下面的程序。
class ScreenRecorder::Frame : public QWidget {
public:
    explicit Frame(const QRect &screen)
    {
        makeFloating(this, Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
        setObjectName(QStringLiteral("recordingFrame"));
        setGeometry(screen);
    }

    // canAdjust 是要不要画调整大小的方块。
    void setArea(const QRect &area, bool canAdjust)
    {
        m_area = area;
        m_canAdjust = canAdjust;
        update();
    }

    void setColor(const QColor &color)
    {
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        constexpr QMargins margins(kFrameWidth, kFrameWidth, kFrameWidth, kFrameWidth);
        const QRect outer = m_area.marginsAdded(margins) & rect();
        QPainter painter(this);
        painter.setClipRegion(QRegion(outer) - outer.marginsRemoved(margins));
        painter.fillRect(outer, m_color);
        painter.setClipping(false);
        if (m_canAdjust)
            paintResizeHandles(painter, m_area);
    }

private:
    QRect m_area;
    bool m_canAdjust = false;
    QColor m_color = kAccent;
};

// 盖在录制范围一条边上的透明窗口，拖动它调整范围。范围里面不能有窗口，鼠标才能操作下面的程序，所以每条边各用一个。
class ScreenRecorder::Edge : public QWidget {
public:
    Edge(const QRect &screen, RegionSelector &selector, std::function<void()> onAdjusted)
        : m_screen(screen)
        , m_selector(selector)
        , m_onAdjusted(std::move(onAdjusted))
    {
        makeFloating(this, Qt::Tool | Qt::WindowDoesNotAcceptFocus);
        setObjectName(QStringLiteral("recordingEdge"));
        setMouseTracking(true);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        // Windows 上鼠标会穿过全透明的地方，所以涂上一层看不出来的颜色。
        QPainter(this).fillRect(rect(), QColor(0, 0, 0, 1));
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_selector.press(onScreen(event));
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_selector.isDragging()) {
            m_selector.move(onScreen(event));
            m_onAdjusted();
        } else {
            setCursor(RegionSelector::cursorFor(m_selector.handleAt(onScreen(event))));
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_selector.release();
    }

private:
    // 窗口跟着鼠标移动，所以从屏幕的左上角算起。
    QPoint onScreen(const QMouseEvent *event) const
    {
        return platform::positionOn(event->globalPosition(), screen()).toPoint() - m_screen.topLeft();
    }

    QRect m_screen;
    RegionSelector &m_selector;
    std::function<void()> m_onAdjusted;
};

// 录制时工具栏上的时间，拖动它移动整个工具栏。
class ScreenRecorder::TimeLabel : public QLabel {
public:
    TimeLabel(QWidget *toolbar, std::function<void(QPoint)> onDragged)
        : QLabel(toolbar)
        , m_onDragged(std::move(onDragged))
    {
        setCursor(Qt::SizeAllCursor);
    }

protected:
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_grabPos = onScreen(event) - window()->pos();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons().testFlag(Qt::LeftButton))
            m_onDragged(onScreen(event) - m_grabPos);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            platform::releaseKeyboard(window());
    }

private:
    QPoint onScreen(const QMouseEvent *event) const
    {
        return platform::positionOn(event->globalPosition(), screen()).toPoint();
    }

    std::function<void(QPoint)> m_onDragged;
    // 按下鼠标的位置，从工具栏窗口的左上角算起。
    QPoint m_grabPos;
};

ScreenRecorder::ScreenRecorder(const QRect &screen, const QRect &selection, qreal scale, QAction *recordAction,
                               QAction *leaveAction)
    : m_screen(screen)
    , m_selector({QRect(QPoint(), screen.size())})
    , m_scale(scale)
    , m_frame(std::make_unique<Frame>(screen))
    , m_barWindow(createPanelWindow(QStringLiteral("recordingBar"), Qt::Tool))
{
    m_selector.setRect(selection);
    while (m_edges.size() < m_selector.edgeAreas().size())
        m_edges.push_back(std::make_unique<Edge>(screen, m_selector, [this] { placeWindows(); }));
    MouseKeys::enableIn(m_barWindow.get());

    auto *areas = new QActionGroup(this);
    QAction *selectionAction = createOption(tr("选区"), {}, tr("只录框选的范围"));
    areas->addAction(selectionAction)->setChecked(true);
    m_fullScreenAction = createOption(tr("全屏"), {}, tr("录这一块屏幕的全部内容"));
    areas->addAction(m_fullScreenAction);
    connect(m_fullScreenAction, &QAction::toggled, this, [this] {
        placeWindows();
        showEdges();
    });
    createOptions();

    auto *startAction = new QAction(ui::createIcon(QStringLiteral(":/icons/record-start.svg")), tr("开始录制"), this);
    startAction->setPriority(QAction::HighPriority);
    startAction->setShortcuts(kConfirmKeys);
    showShortcutInToolTip(startAction);
    connect(startAction, &QAction::triggered, this, &ScreenRecorder::startRecording);
    m_recordingActions = new QActionGroup(this);
    m_pauseAction = m_recordingActions->addAction(QString());
    m_pauseAction->setPriority(QAction::HighPriority);
    connect(m_pauseAction, &QAction::triggered, this, [this] { setPaused(!m_isPaused); });
    m_stopAction = m_recordingActions->addAction(ui::createIcon(QStringLiteral(":/icons/record-stop.svg")), tr("完成"));
    m_stopAction->setToolTip(tr("停止录制，保存到 %1").arg(QDir::toNativeSeparators(output::recordingDirectory())));
    m_stopAction->setPriority(QAction::HighPriority);
    connect(m_stopAction, &QAction::triggered, this, &ScreenRecorder::stopRecording);
    QAction *copyAction = m_recordingActions->addAction(ui::createIcon(copyCommand().icon), tr("复制"));
    copyAction->setToolTip(tr("停止录制，复制录好的文件，不保存"));
    connect(copyAction, &QAction::triggered, this, [this] {
        m_copies = true;
        stopRecording();
    });
    QAction *discardAction =
        m_recordingActions->addAction(ui::createIcon(QStringLiteral(":/icons/trash.svg")), tr("放弃"));
    discardAction->setToolTip(tr("放弃这次录屏"));
    connect(discardAction, &QAction::triggered, this, &ScreenRecorder::discard);

    QList<QList<QAction *>> items{{recordAction}, {}, {selectionAction}, {m_fullScreenAction}, {}};
    for (QAction *action : m_formats->actions())
        items.append({action});
    items << QList<QAction *>{} << QList<QAction *>{m_systemAudioAction} << QList<QAction *>{m_microphoneAction}
          << QList<QAction *>{};
    for (QAction *action : m_clickEffects->actions())
        items.append({action});
    items << QList<QAction *>{m_keysAction} << QList<QAction *>{} << QList<QAction *>{leaveAction}
          << QList<QAction *>{startAction};
    setToolbar(items);
}

ScreenRecorder::~ScreenRecorder() = default;

void ScreenRecorder::show()
{
    // 边框先显示，工具栏在它上面。
    showFloating(m_frame.get());
    showEdges();
    platform::prepareRecordingControl(m_barWindow.get());
    m_barWindow->show();
    m_barWindow->activateWindow();
}

void ScreenRecorder::hide()
{
    m_barWindow->hide();
    for (const auto &edge : m_edges)
        edge->hide();
    m_frame->hide();
}

bool ScreenRecorder::keepRecording()
{
    if (m_path.isEmpty())
        return false;
    // 已经停下时按钮不能用，这一句不起作用。
    m_stopAction->trigger();
    return true;
}

QAction *ScreenRecorder::createOption(const QString &name, const QString &icon, const QString &detail)
{
    auto *action = new QAction(icon.isEmpty() ? QIcon() : ui::createIcon(icon), name, this);
    action->setCheckable(true);
    showShortcutInToolTip(action, detail);
    return action;
}

void ScreenRecorder::createOptions()
{
    const QSettings settings;
    m_formats = new QActionGroup(this);
    for (const FormatOption &option : {
             FormatOption{recording::Format::Mp4, QStringLiteral("MP4"), QStringLiteral("mp4"),
                          tr("发到聊天软件里能直接播放")},
             FormatOption{recording::Format::WebM, QStringLiteral("WebM"), QStringLiteral("webm"),
                          tr("文件更小，适合当文件发，用浏览器或播放器打开")},
             FormatOption{recording::Format::Gif, QStringLiteral("GIF"), QStringLiteral("gif"),
                          tr("动图，没有声音，适合录几秒钟")},
         }) {
        QAction *action = createOption(option.name, {}, option.detail);
        action->setData(QVariant::fromValue(option));
        m_formats->addAction(action);
        // 第一个是默认的。
        action->setChecked(m_formats->actions().size() == 1 || settings.value(kFormatKey) == option.suffix);
    }

    m_systemAudioAction =
        createOption(tr("电脑声音"), QStringLiteral(":/icons/speaker.svg"), tr("同时录下电脑播放的声音"));
    m_systemAudioAction->setChecked(settings.value(kSystemAudioKey).toBool());
    connect(m_systemAudioAction, &QAction::triggered, this, [](bool on) { QSettings().setValue(kSystemAudioKey, on); });
    m_microphoneAction =
        createOption(tr("麦克风"), QStringLiteral(":/icons/microphone.svg"), tr("同时录下麦克风的声音"));
    m_microphoneAction->setChecked(settings.value(kMicrophoneKey).toBool() && platform::hasMicrophoneAccess());
    connect(m_microphoneAction, &QAction::triggered, this, &ScreenRecorder::setMicrophoneOn);
    const auto updateSound = [this] {
        for (QAction *action : {m_systemAudioAction, m_microphoneAction})
            action->setEnabled(format().format != recording::Format::Gif);
    };
    updateSound();
    connect(m_formats, &QActionGroup::triggered, this, [this, updateSound] {
        QSettings().setValue(kFormatKey, format().suffix);
        updateSound();
    });

    m_clickEffects = new QActionGroup(this);
    // 再点一次选中的就都不选。
    m_clickEffects->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    QAction *ripple = createOption(tr("水波纹"), QStringLiteral(":/icons/click-ripple.svg"),
                                   tr("点击鼠标时，录屏里散开一圈波纹。再点一次关闭"));
    QAction *dent = createOption(tr("凹陷"), QStringLiteral(":/icons/click-dent.svg"),
                                 tr("点击鼠标时，录屏里的画面向里陷一下。再点一次关闭"));
    const int saved = settings.value(kClickEffectKey, int(recording::ClickEffect::Ripple)).toInt();
    for (const auto &[action, effect] :
         {std::pair(ripple, recording::ClickEffect::Ripple), std::pair(dent, recording::ClickEffect::Dent)}) {
        action->setData(int(effect));
        m_clickEffects->addAction(action)->setChecked(int(effect) == saved);
    }
    connect(m_clickEffects, &QActionGroup::triggered, this,
            [this] { QSettings().setValue(kClickEffectKey, int(clickEffect())); });

    m_keysAction = createOption(tr("按键"), QStringLiteral(":/icons/keyboard.svg"),
                                tr("在录屏的左下角显示按下的键，比如 %1")
                                    .arg(QKeySequence(QKeySequence::Copy).toString(QKeySequence::NativeText)));
    m_keysAction->setChecked(settings.value(kKeysKey).toBool() && platform::hasKeyPressAccess());
    connect(m_keysAction, &QAction::triggered, this, &ScreenRecorder::setKeysOn);
}

const ScreenRecorder::FormatOption &ScreenRecorder::format() const
{
    return *static_cast<const FormatOption *>(m_formats->checkedAction()->data().constData());
}

recording::ClickEffect ScreenRecorder::clickEffect() const
{
    const QAction *action = m_clickEffects->checkedAction();
    return action ? recording::ClickEffect(action->data().toInt()) : recording::ClickEffect::None;
}

void ScreenRecorder::setMicrophoneOn(bool on)
{
    if (on && !platform::hasMicrophoneAccess()) {
        // 用户同意以前不算选中。
        m_microphoneAction->setChecked(false);
        platform::requestMicrophoneAccess([recorder = QPointer(this)](bool granted) {
            if (!recorder)
                return;
            if (granted) {
                recorder->m_microphoneAction->setChecked(true);
                recorder->setMicrophoneOn(true);
            } else if (recorder->askToOpenSettings(tr("没有使用麦克风的权限"), microphoneHelp())) {
                platform::openMicrophoneSettings();
            }
        });
        return;
    }
    QSettings().setValue(kMicrophoneKey, on);
}

void ScreenRecorder::setKeysOn(bool on)
{
    if (on && !platform::hasKeyPressAccess()) {
        m_keysAction->setChecked(false);
        if (askToOpenSettings(tr("显示按键需要“输入监控”权限"),
                              tr("在“输入监控”的列表里打开 Stasis 的开关，再按提示重新打开 Stasis。"
                                 "按键只画在录屏里，不会保存到别的地方。")))
            platform::requestKeyPressAccess();
        return;
    }
    QSettings().setValue(kKeysKey, on);
}

bool ScreenRecorder::askToOpenSettings(const QString &title, const QString &detail)
{
    // 对话框的层级比这些窗口低，先收起来。
    hide();
    platform::activateApp();
    const bool accepted = ui::confirm(title, detail, tr("打开系统设置"));
    show();
    return accepted;
}

void ScreenRecorder::startRecording()
{
    const FormatOption &option = format();
    const auto [area, size] =
        recording::frameArea(recordedArea().translated(m_screen.topLeft()), m_scale, option.format);
    const int framesPerSecond = recording::framesPerSecond(option.format);
    const auto isOn = [](const QAction *action) { return action->isEnabled() && action->isChecked(); };
    const bool hasSystemAudio = isOn(m_systemAudioAction);
    const bool hasMicrophone = isOn(m_microphoneAction);
    m_path = output::newRecordingPath(option.suffix);
    if (option.format == recording::Format::WebM)
        m_writer = recording::createWebmWriter(m_path, size, framesPerSecond, hasSystemAudio || hasMicrophone);
    else if (option.format == recording::Format::Gif)
        m_writer = recording::createGifWriter(m_path, size);

    m_effects = std::make_unique<recording::FrameEffects>(clickEffect(), area, size);
    if (clickEffect() != recording::ClickEffect::None)
        m_clicks = platform::watchOutsideClicks([this](Qt::MouseButton, const QPoint &pos) {
            if (!m_isPaused)
                m_effects->addClick(pos);
        });
    if (m_keysAction->isChecked())
        m_keys = platform::watchKeyPresses([this](QKeyCombination key) {
            if (!m_isPaused)
                m_effects->addKey(ui::shortcutText(key));
        });

    m_recording = platform::startScreenRecording(
        {
            .area = area,
            .size = size,
            .framesPerSecond = framesPerSecond,
            .systemAudio = hasSystemAudio,
            .microphone = hasMicrophone,
            .mp4Path = m_writer ? QString() : m_path,
        },
        {
            .onFrame =
                [this](QImage &frame, qint64 time) {
                    m_effects->paint(frame, time);
                    if (m_writer)
                        m_writer->addFrame(frame, time);
                    if (time / 1000 != m_time.exchange(time) / 1000)
                        QMetaObject::invokeMethod(this, [this, time] { setStatus(timeText(time)); });
                },
            .onSound = [this](const QByteArray &packet, qint64 time) { m_writer->addSound(packet, time); },
            .onStopped =
                [this](const QString &reason) {
                    m_stopReason = reason;
                    stopRecording();
                },
        });

    m_edges.clear();
    setPaused(false);
    QList<QList<QAction *>> items;
    for (QAction *action : m_recordingActions->actions())
        items.append({action});
    setToolbar(items, timeText(0));
    // 让用户马上能操作要录的程序。
    platform::leaveFront();
}

void ScreenRecorder::setPaused(bool paused)
{
    m_isPaused = paused;
    m_recording->setPaused(paused);
    m_pauseAction->setText(paused ? tr("继续") : tr("暂停"));
    m_pauseAction->setIcon(ui::createIcon(paused ? QStringLiteral(":/icons/record-start.svg")
                                                 : QStringLiteral(":/icons/record-pause.svg")));
    m_pauseAction->setToolTip(paused ? tr("接着录到同一个文件里") : tr("暂停录制，之后可以接着录"));
    m_frame->setColor(paused ? kAccent : ui::kPrimaryColor);
    emit recordingChanged(paused ? RecordingState::Paused : RecordingState::Recording);
}

void ScreenRecorder::stopWatching()
{
    m_clicks.reset();
    m_keys.reset();
    emit recordingChanged(RecordingState::Stopped);
}

void ScreenRecorder::stopRecording()
{
    stopWatching();
    m_recordingActions->setEnabled(false);
    m_recording->finish([this](const QString &error) { finishRecording(error); });
}

void ScreenRecorder::finishRecording(const QString &error)
{
    m_recording.reset();
    const bool isWritten = !m_writer || m_writer->finish();
    m_writer.reset();
    // 对话框的层级比这些窗口低，先收起来。
    hide();
    platform::activateApp();
    if (!error.isEmpty() || !isWritten) {
        QFile::remove(m_path);
        const QString reason = error.isEmpty() ? tr("没能写入文件，可能是磁盘满了。") : error;
        ui::showWarning(tr("录屏失败"), m_stopReason.isEmpty() ? reason : m_stopReason);
    } else if (m_copies) {
        output::copyFile(m_path);
    } else {
        const QString path = output::saveRecording(m_path);
        if (!path.isEmpty() && !m_stopReason.isEmpty())
            ui::showWarning(tr("录制中断"),
                            tr("%1\n\n已经录到的部分保存在 %2").arg(m_stopReason, QDir::toNativeSeparators(path)));
    }
    emit finished();
}

void ScreenRecorder::discard()
{
    stopWatching();
    m_recording.reset();
    m_writer.reset();
    QFile::remove(m_path);
    emit finished();
}

void ScreenRecorder::setToolbar(const QList<QList<QAction *>> &items, const QString &status)
{
    if (m_toolbar) {
        // 可能正在处理它上面按钮的点击，之后再销毁。
        m_toolbar->hide();
        m_toolbar->deleteLater();
    }
    m_toolbar = new CaptureToolbar(items, m_barWindow.get());
    m_status = nullptr;
    if (!status.isEmpty()) {
        m_status = new TimeLabel(m_toolbar, [this](const QPoint &position) {
            m_barPosition = position - m_screen.topLeft();
            placeWindows();
        });
        m_status->setObjectName(QStringLiteral("status"));
        m_status->setContentsMargins(8, 0, 8, 0);
        m_status->setMinimumWidth(m_status->fontMetrics().horizontalAdvance(timeText(0)) + 16);
        static_cast<QBoxLayout *>(m_toolbar->layout())->insertWidget(0, m_status);
        setStatus(status);
    }
    m_toolbar->show();
    placeWindows();
}

void ScreenRecorder::setStatus(const QString &status)
{
    m_status->setText(status);
    placeWindows();
}

QRect ScreenRecorder::recordedArea() const
{
    return m_fullScreenAction->isChecked() ? QRect(QPoint(), m_screen.size()) : selection();
}

void ScreenRecorder::placeWindows()
{
    m_frame->setArea(recordedArea(), !m_edges.empty() && !m_fullScreenAction->isChecked());
    const auto areas = m_selector.edgeAreas();
    for (size_t i = 0; i < m_edges.size(); ++i)
        m_edges[i]->setGeometry(areas[i].translated(m_screen.topLeft()));
    m_toolbar->adjustSize();
    const QSize size = m_toolbar->size();
    const QPoint position = m_barPosition ? QPoint(std::clamp(m_barPosition->x(), 0, m_screen.width() - size.width()),
                                                   std::clamp(m_barPosition->y(), 0, m_screen.height() - size.height()))
                                          : panelPosition(size, recordedArea(), m_screen.size());
    m_barWindow->setGeometry(QRect(m_screen.topLeft() + position, size));
}

void ScreenRecorder::showEdges()
{
    for (const auto &edge : m_edges) {
        platform::prepareRecordingControl(edge.get());
        edge->setVisible(!m_fullScreenAction->isChecked());
    }
    // 工具栏可能和边重叠，要在它上面。
    m_barWindow->raise();
}

} // namespace stasis
