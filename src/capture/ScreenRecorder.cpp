#include "capture/ScreenRecorder.h"

#include "capture/AreaFrame.h"
#include "capture/CaptureToolbar.h"
#include "capture/FloatingWindow.h"
#include "capture/MouseKeys.h"
#include "capture/PanelLayout.h"
#include "capture/Shortcuts.h"
#include "output/RecordingOutput.h"
#include "platform/Windowing.h"
#include "trim/TrimWindow.h"
#include "ui/AccessGuide.h"
#include "ui/Alerts.h"
#include "ui/Colors.h"
#include "ui/Icon.h"
#include "ui/PanelShadow.h"
#include "ui/ShortcutField.h"
#include "ui/TimeText.h"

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

#include <functional>

namespace stasis {

namespace {

constexpr auto kFormatKey = "recording/format";
constexpr auto kSystemAudioKey = "recording/systemAudio";
constexpr auto kMicrophoneKey = "recording/microphone";
constexpr auto kClickEffectKey = "recording/clickEffect";
constexpr auto kKeysKey = "recording/keys";

// 怎样在系统设置里允许使用麦克风。
QString microphoneHelp()
{
#ifdef Q_OS_WIN
    return ScreenRecorder::tr("recording.microphone.denied.windows");
#else
    return ScreenRecorder::tr("recording.microphone.denied.macos");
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

ScreenRecorder::ScreenRecorder(const QRect &screen, const QRectF &selection, qreal scale, const QSize &ratio,
                               QAction *recordAction, QAction *leaveAction)
    : m_screen(screen)
    , m_selector({{QRectF(QPointF(), screen.size()), scale}})
    , m_scale(scale)
    , m_frame(std::make_unique<AreaFrame>(screen))
    , m_barWindow(createPanelWindow(QStringLiteral("recordingBar"), Qt::Tool))
{
    m_frame->setObjectName(QStringLiteral("recordingFrame"));
    m_selector.setRect(selection);
    m_selector.setRatio(ratio);
    while (m_edges.size() < m_selector.edgeAreas().size())
        m_edges.push_back(std::make_unique<Edge>(screen, m_selector, [this] { placeWindows(); }));
    MouseKeys::enableIn(m_barWindow.get());

    auto *areas = new QActionGroup(this);
    QAction *selectionAction = createOption(tr("recording.selection"), {}, tr("recording.selection.hint"));
    areas->addAction(selectionAction)->setChecked(true);
    m_fullScreenAction = createOption(tr("recording.fullScreen"), {}, tr("recording.fullScreen.hint"));
    areas->addAction(m_fullScreenAction);
    connect(m_fullScreenAction, &QAction::toggled, this, [this] {
        placeWindows();
        showEdges();
    });
    createOptions();

    auto *startAction =
        new QAction(ui::createIcon(QStringLiteral(":/icons/record-start.svg")), tr("recording.start"), this);
    startAction->setPriority(QAction::HighPriority);
    startAction->setShortcuts(kConfirmKeys);
    showShortcutInToolTip(startAction);
    connect(startAction, &QAction::triggered, this, &ScreenRecorder::startRecording);
    m_recordingActions = new QActionGroup(this);
    m_pauseAction = m_recordingActions->addAction(QString());
    m_pauseAction->setPriority(QAction::HighPriority);
    connect(m_pauseAction, &QAction::triggered, this, [this] {
        setPaused(!m_isPaused);
        // 按钮上的字变了，工具栏要变宽或变窄。
        placeWindows();
    });
    m_stopAction = m_recordingActions->addAction(ui::createIcon(QStringLiteral(":/icons/record-stop.svg")),
                                                 tr("recording.finish"));
    m_stopAction->setToolTip(tr("recording.finish.hint").arg(QDir::toNativeSeparators(output::recordingDirectory())));
    m_stopAction->setPriority(QAction::HighPriority);
    connect(m_stopAction, &QAction::triggered, this, &ScreenRecorder::stopRecording);
    m_trimAction =
        m_recordingActions->addAction(ui::createIcon(QStringLiteral(":/icons/trim.svg")), tr("recording.trim"));
    m_trimAction->setToolTip(tr("recording.trim.hint"));
    m_trimAction->setPriority(QAction::HighPriority);
    connect(m_trimAction, &QAction::triggered, this, [this] {
        m_trims = true;
        stopRecording();
    });
    QAction *copyAction = m_recordingActions->addAction(ui::createIcon(copyCommand().icon), tr("recording.copy"));
    copyAction->setToolTip(tr("recording.copy.hint"));
    connect(copyAction, &QAction::triggered, this, [this] {
        m_copies = true;
        stopRecording();
    });
    QAction *discardAction =
        m_recordingActions->addAction(ui::createIcon(QStringLiteral(":/icons/trash.svg")), tr("recording.discard"));
    discardAction->setToolTip(tr("recording.discard.hint"));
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
    m_isLeaving = true;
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
             FormatOption{recording::Format::Mp4, QStringLiteral("MP4"), QStringLiteral("mp4"), tr("recording.mp4")},
             FormatOption{recording::Format::WebM, QStringLiteral("WebM"), QStringLiteral("webm"),
                          tr("recording.webm")},
             FormatOption{recording::Format::Gif, QStringLiteral("GIF"), QStringLiteral("gif"), tr("recording.gif")},
         }) {
        QAction *action = createOption(option.name, {}, option.detail);
        action->setData(QVariant::fromValue(option));
        m_formats->addAction(action);
        // 第一个是默认的。
        action->setChecked(m_formats->actions().size() == 1 || settings.value(kFormatKey) == option.suffix);
    }

    m_systemAudioAction = createOption(tr("recording.systemAudio"), QStringLiteral(":/icons/speaker.svg"),
                                       tr("recording.systemAudio.hint"));
    m_systemAudioAction->setChecked(settings.value(kSystemAudioKey).toBool());
    connect(m_systemAudioAction, &QAction::triggered, this, [](bool on) { QSettings().setValue(kSystemAudioKey, on); });
    m_microphoneAction = createOption(tr("recording.microphone"), QStringLiteral(":/icons/microphone.svg"),
                                      tr("recording.microphone.hint"));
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
    QAction *ripple =
        createOption(tr("recording.ripple"), QStringLiteral(":/icons/click-ripple.svg"), tr("recording.ripple.hint"));
    QAction *dent =
        createOption(tr("recording.dent"), QStringLiteral(":/icons/click-dent.svg"), tr("recording.dent.hint"));
    const int saved = settings.value(kClickEffectKey, int(recording::ClickEffect::Ripple)).toInt();
    for (const auto &[action, effect] :
         {std::pair(ripple, recording::ClickEffect::Ripple), std::pair(dent, recording::ClickEffect::Dent)}) {
        action->setData(int(effect));
        m_clickEffects->addAction(action)->setChecked(int(effect) == saved);
    }
    connect(m_clickEffects, &QActionGroup::triggered, this,
            [this] { QSettings().setValue(kClickEffectKey, int(clickEffect())); });

    m_keysAction = createOption(tr("recording.keys"), QStringLiteral(":/icons/keyboard.svg"),
                                tr("recording.keys.hint").arg(ui::shortcutText(QKeySequence::Copy)));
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
            } else if (recorder->askToOpenSettings(tr("recording.microphone.denied"), microphoneHelp())) {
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
        if (askToOpenSettings(tr("recording.keys.denied"), tr("recording.keys.denied.detail"))) {
            platform::requestKeyPressAccess();
            ui::showAccessGuide(ui::Access::KeyPresses);
        }
        return;
    }
    QSettings().setValue(kKeysKey, on);
}

bool ScreenRecorder::askToOpenSettings(const QString &title, const QString &detail)
{
    // 对话框的层级比这些窗口低，先收起来。
    hide();
    platform::activateApp();
    const bool accepted = ui::confirm(title, detail, tr("alert.openSystemSettings"));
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
                        QMetaObject::invokeMethod(this, [this, time] {
                            setStatus(ui::timeText(time));
                            stopWhenDiskIsFull();
                        });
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
    for (QAction *action : m_recordingActions->actions()) {
        // WebM 和 GIF 不能剪辑，不显示“完成并剪辑”。
        if (action != m_trimAction || format().format == recording::Format::Mp4)
            items.append({action});
    }
    setToolbar(items, ui::timeText(0));
    // 让用户马上能操作要录的程序。
    platform::leaveFront();
}

void ScreenRecorder::setPaused(bool paused)
{
    m_isPaused = paused;
    m_recording->setPaused(paused);
    m_pauseAction->setText(paused ? tr("recording.resume") : tr("recording.pause"));
    m_pauseAction->setIcon(ui::createIcon(paused ? QStringLiteral(":/icons/record-start.svg")
                                                 : QStringLiteral(":/icons/record-pause.svg")));
    m_pauseAction->setToolTip(paused ? tr("recording.resume.hint") : tr("recording.pause.hint"));
    m_frame->setColor(paused ? kAccent : ui::kPrimaryColor);
    emit recordingChanged(paused ? RecordingState::Paused : RecordingState::Recording);
}

void ScreenRecorder::stopWatching()
{
    m_clicks.reset();
    m_keys.reset();
    emit recordingChanged(RecordingState::Stopped);
}

void ScreenRecorder::stopWhenDiskIsFull()
{
    // 已经放弃，或者正在写完。
    if (!m_recording || !m_recordingActions->isEnabled() || platform::hasRoomToRecord(m_path))
        return;
    m_stopReason = tr("recording.stopped.full");
    stopRecording();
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
    QString saved;
    if (!error.isEmpty() || !isWritten) {
        QFile::remove(m_path);
        const QString reason = error.isEmpty() ? tr("recording.failed.write") : error;
        ui::showWarning(tr("recording.failed"), m_stopReason.isEmpty() ? reason : m_stopReason);
    } else if (m_copies) {
        output::copyFile(m_path);
    } else {
        saved = output::saveRecording(m_path);
        if (!saved.isEmpty() && !m_stopReason.isEmpty())
            ui::showWarning(tr("recording.stopped"),
                            m_stopReason + QStringLiteral("\n\n")
                                + tr("recording.stopped.saved").arg(QDir::toNativeSeparators(saved)));
    }
    const bool canOpen = !saved.isEmpty() && !m_isLeaving;
    const bool opensTrim = canOpen && m_trims;
    emit finished(!opensTrim);
    if (opensTrim)
        trim::showTrim(saved);
    // 结束时会回到用户原来的程序，之后再打开文件夹，它才在最前面。
    else if (canOpen)
        output::revealRecording(saved);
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
    ui::addWindowShadow(m_toolbar);
    m_status = nullptr;
    if (!status.isEmpty()) {
        m_status = new QLabel(m_toolbar);
        m_status->setCursor(Qt::SizeAllCursor);
        // 拖动时间移动整个工具栏。
        const auto *drag = new ToolbarDrag(m_status, m_toolbar);
        connect(drag, &ToolbarDrag::dragged, this, [this](const QPoint &position) {
            m_barPosition = position - m_screen.topLeft();
            placeWindows();
        });
        connect(drag, &ToolbarDrag::finished, this, [this] { platform::releaseKeyboard(m_barWindow.get()); });
        m_status->setObjectName(QStringLiteral("status"));
        m_status->setContentsMargins(8, 0, 8, 0);
        m_status->setMinimumWidth(m_status->fontMetrics().horizontalAdvance(ui::timeText(0)) + 16);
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

QRectF ScreenRecorder::recordedArea() const
{
    return m_fullScreenAction->isChecked() ? QRectF(QPointF(), m_screen.size()) : selection();
}

void ScreenRecorder::placeWindows()
{
    m_frame->setArea(recordedArea(), !m_edges.empty() && !m_fullScreenAction->isChecked());
    const auto areas = m_selector.edgeAreas();
    for (size_t i = 0; i < m_edges.size(); ++i)
        m_edges[i]->setGeometry(areas[i].translated(m_screen.topLeft()));
    m_toolbar->adjustSize();
    m_barWindow->setGeometry(QRect(barPosition(m_toolbar->size()), m_toolbar->size()));
}

QPoint ScreenRecorder::barPosition(const QSize &size) const
{
    return m_screen.topLeft()
        + (m_barPosition ? nearestPosition(size, *m_barPosition, QRect(QPoint(), m_screen.size()))
                         : panelPosition(size, recordedArea().toAlignedRect(), m_screen.size()));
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
