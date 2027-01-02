#include "trim/TrimWindow.h"

#include "config/Setting.h"
#include "output/RecordingOutput.h"
#include "output/SaveDialog.h"
#include "platform/Windowing.h"
#include "trim/Cuts.h"
#include "trim/Timeline.h"
#include "ui/Alerts.h"
#include "ui/Colors.h"
#include "ui/DropHint.h"
#include "ui/Motion.h"
#include "ui/Panel.h"
#include "ui/ShortcutField.h"
#include "ui/TimeText.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>

#include <algorithm>
#include <chrono>
#include <utility>

namespace stasis::trim {

using namespace std::chrono_literals;

namespace {

constexpr QSize kSize(1100, 720);
constexpr QSize kMinSize(640, 440);
// 窗口的标题栏，和窗口与屏幕边缘之间至少留的空隙。
constexpr int kScreenMargin = 60;
constexpr int kMargin = 36;
constexpr int kBottomHeight = 34;
constexpr int kSaveWidth = 90;
constexpr int kHoverDuration = 150;
// 画面四周的底色比窗口深一些，看得出画面到哪里为止。
constexpr int kBackdropDarkness = 112;
constexpr auto kFollowInterval = 16ms;
constexpr auto kDoneTime = 1500ms;
// 按一次方向键移动一帧，录屏每秒 30 帧，单位是毫秒。
constexpr qint64 kFrameTime = 33;
const config::Setting<QString> kLastDirectory("trim/lastDirectory", {.staysHere = true});

// 保留 0.01 秒精度，一小时以上省略小数部分。
QString durationText(qint64 time)
{
    if (time >= 3600'000)
        return ui::timeText(time + 500);
    const qint64 centiseconds = (time + 5) / 10;
    return QStringLiteral("%1.%2").arg(ui::timeText(centiseconds * 10)).arg(centiseconds % 100, 2, 10, u'0');
}

bool isSupportedVideo(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == u"mp4" || suffix == u"mov" || suffix == u"m4v";
}

QString droppedVideo(const QMimeData &data)
{
    for (const QUrl &url : data.urls()) {
        if (url.isLocalFile() && isSupportedVideo(url.toLocalFile()))
            return url.toLocalFile();
    }
    return {};
}

// 时间轴上显示的内容，在后台线程里读。
struct Overview {
    QList<QImage> thumbnails;
    QList<float> levels;
};

// 空白引导页中心的虚线拖拽卡片，和拼图窗口一样直接画在窗口上。
class DropCard : public QWidget {
public:
    explicit DropCard(QWidget *parent)
        : QWidget(parent)
    {
        setFixedSize(460, 260);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor text = palette().color(QPalette::WindowText);
        painter.setBrush(ui::withOpacity(text, 0.03));
        painter.setPen(QPen(ui::withOpacity(text, 0.2), 1.5, Qt::DashLine));
        painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 16, 16);

        // 顶部画一个简洁的胶片播放示意图标。
        const QPointF center(width() / 2.0, 62);
        const QRectF frame(center.x() - 22, center.y() - 16, 44, 32);
        painter.setPen(QPen(ui::withOpacity(text, 0.45), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(frame, 6, 6);
        QPainterPath play;
        play.moveTo(center + QPointF(-4, -6));
        play.lineTo(center + QPointF(7, 0));
        play.lineTo(center + QPointF(-4, 6));
        play.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(ui::withOpacity(text, 0.45));
        painter.drawPath(play);
    }
};

} // namespace

// 自绘圆形播放/暂停按钮：悬停、按压和播放↔暂停状态切换都有柔和过渡。
class PlayButton : public QAbstractButton {
public:
    explicit PlayButton(QWidget *parent)
        : QAbstractButton(parent)
        , m_hover(this, 0.0)
        , m_playing(this, 0.0)
    {
        setObjectName(QStringLiteral("playButton"));
        setFixedSize(kBottomHeight, kBottomHeight);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

    void setPlaying(bool playing) { m_playing.play(playing ? 1.0 : 0.0, 180, ui::easeOut()); }
    // 马上变成没有播放的样子。
    void reset() { m_playing.jump(0.0); }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QAbstractButton::enterEvent(event);
        m_hover.play(1.0, kHoverDuration, ui::easeOut());
    }

    void leaveEvent(QEvent *event) override
    {
        QAbstractButton::leaveEvent(event);
        m_hover.play(0.0, kHoverDuration, ui::easeOut());
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor text = palette().color(QPalette::WindowText);
        const QPointF center = QRectF(rect()).center();
        painter.setOpacity(isEnabled() ? 1.0 : 0.35);
        painter.translate(center);
        if (isDown())
            painter.scale(0.93, 0.93);

        const qreal radius = width() / 2.0 - 1.0;
        const qreal fillAlpha = 0.09 + 0.08 * m_hover.value() + (isDown() ? 0.07 : 0.0);
        const qreal ringAlpha = 0.16 + 0.12 * m_hover.value();
        painter.setBrush(ui::withOpacity(text, fillAlpha));
        painter.setPen(QPen(ui::withOpacity(text, ringAlpha), 1.0));
        painter.drawEllipse(QPointF(0, 0), radius, radius);

        const qreal playing = m_playing.value();
        // 播放三角形：视觉重心略偏右，向左缩小并淡出。
        if (playing < 0.99) {
            const qreal alpha = 1.0 - playing;
            const qreal scale = 0.72 + 0.28 * alpha;
            painter.save();
            painter.setOpacity(painter.opacity() * alpha);
            painter.scale(scale, scale);
            QPainterPath triangle;
            triangle.moveTo(-3.5, -5.8);
            triangle.lineTo(6.2, 0.0);
            triangle.lineTo(-3.5, 5.8);
            triangle.closeSubpath();
            painter.setPen(QPen(text, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(text);
            painter.drawPath(triangle);
            painter.restore();
        }

        // 暂停双竖条：从小放大并淡入。
        if (playing > 0.01) {
            const qreal scale = 0.72 + 0.28 * playing;
            painter.save();
            painter.setOpacity(painter.opacity() * playing);
            painter.scale(scale, scale);
            painter.setPen(Qt::NoPen);
            painter.setBrush(text);
            painter.drawRoundedRect(QRectF(-5.2, -6.0, 3.4, 12.0), 1.5, 1.5);
            painter.drawRoundedRect(QRectF(1.8, -6.0, 3.4, 12.0), 1.5, 1.5);
            painter.restore();
        }
    }

private:
    ui::Motion m_hover;
    // 播放时是 1，暂停时是 0。
    ui::Motion m_playing;
};

void showTrim(const QString &path)
{
    TrimWindow *empty = nullptr;
    for (QWidget *window : QApplication::topLevelWidgets()) {
        auto *opened = qobject_cast<TrimWindow *>(window);
        if (!opened)
            continue;
        if (opened->path() == path) {
            opened->setWindowState(opened->windowState() & ~Qt::WindowMinimized);
            platform::showInFront(opened);
            return;
        }
        if (opened->path().isEmpty())
            empty = opened;
    }
    if (empty) {
        empty->openFile(path);
        empty->setWindowState(empty->windowState() & ~Qt::WindowMinimized);
        platform::showInFront(empty);
        return;
    }
    platform::showInFront(new TrimWindow(path));
}

TrimWindow::TrimWindow(const QString &path)
    : m_cuts(new Cuts(this))
    , m_pages(new QStackedWidget(this))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAcceptDrops(true);

    m_emptyPage = createEmptyPage();
    m_editorPage = createEditorPage();
    m_pages->addWidget(m_emptyPage);
    m_pages->addWidget(m_editorPage);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_pages);
    setMinimumSize(kMinSize);
    resize(kSize.boundedTo(screen()->availableGeometry().size() - QSize(kScreenMargin, kScreenMargin)));

    m_dropHint = new ui::DropHint(tr("trim.drop"), this);

    new QShortcut(QKeySequence::Close, this, this, &QWidget::close);
    m_openShortcut = new QShortcut(QKeySequence::Open, this, this, &TrimWindow::chooseFile);
    // 时间轴不能用时，这些快捷键也没有作用。
    new QShortcut(QKeySequence::Undo, m_timeline, m_cuts, &Cuts::undo);
    new QShortcut(QKeySequence::Redo, m_timeline, m_cuts, &Cuts::redo);
    new QShortcut(Qt::Key_Space, m_timeline, this, [this] { setPlaying(!m_isPlaying); });
    for (const auto &[key, step] : {std::pair(Qt::Key_Left, -kFrameTime), std::pair(Qt::Key_Right, kFrameTime)})
        new QShortcut(key, m_timeline, this, [this, step] { showFrame(m_timeline->position() + step); });

    connect(m_cuts, &Cuts::changed, this, &TrimWindow::refresh);
    connect(m_timeline, &Timeline::positionPicked, this, &TrimWindow::showFrame);
    m_followTimer.setInterval(kFollowInterval);
    m_followTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_followTimer, &QTimer::timeout, this, &TrimWindow::followPlayer);
    m_doneTimer.setSingleShot(true);
    m_doneTimer.setInterval(kDoneTime);
    connect(&m_doneTimer, &QTimer::timeout, this, [this] { m_saveButton->setText(tr("trim.save")); });

    if (path.isEmpty())
        showEmpty();
    else
        openFile(path);
}

TrimWindow::~TrimWindow()
{
    *m_loadCanceled = true;
}

QWidget *TrimWindow::createEmptyPage()
{
    auto *page = new QWidget(this);
    auto *card = new DropCard(page);

    auto *heading = new QLabel(tr("trim.empty"), card);
    QFont titleFont = heading->font();
    titleFont.setPixelSize(16);
    titleFont.setBold(true);
    heading->setFont(titleFont);
    heading->setAlignment(Qt::AlignCenter);

    auto *hint = new QLabel(tr("trim.empty.hint"), card);
    hint->setForegroundRole(QPalette::PlaceholderText);
    hint->setAlignment(Qt::AlignCenter);

    auto *chooseButton = new QPushButton(tr("trim.choose"), card);
    chooseButton->setDefault(true);
    connect(chooseButton, &QPushButton::clicked, this, &TrimWindow::chooseFile);

    m_openLastButton = new QPushButton(tr("trim.openLast"), card);
    connect(m_openLastButton, &QPushButton::clicked, this, [this] { openFile(output::lastRecording()); });

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(10);
    buttons->addStretch();
    buttons->addWidget(chooseButton);
    buttons->addWidget(m_openLastButton);
    buttons->addStretch();

    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(24, 100, 24, 28);
    cardLayout->setSpacing(8);
    cardLayout->addWidget(heading);
    cardLayout->addWidget(hint);
    cardLayout->addSpacing(12);
    cardLayout->addLayout(buttons);

    auto *layout = new QVBoxLayout(page);
    layout->addStretch();
    layout->addWidget(card, 0, Qt::AlignCenter);
    layout->addStretch();
    return page;
}

QWidget *TrimWindow::createEditorPage()
{
    auto *page = new QWidget(this);
    m_view = new QWidget(page);
    m_timeline = new Timeline(m_cuts, page);

    // 只有它需要原生窗口，其他控件仍然画在一起。
    m_view->setAttribute(Qt::WA_DontCreateNativeAncestors);
    m_view->setAttribute(Qt::WA_NativeWindow);
    m_view->setAutoFillBackground(true);
    QPalette backdrop = m_view->palette();
    backdrop.setColor(QPalette::Window, backdrop.color(QPalette::Window).darker(kBackdropDarkness));
    m_view->setPalette(backdrop);

    m_bottom = new QStackedWidget(page);
    m_bottom->setFixedHeight(kBottomHeight);
    m_bottom->addWidget(createControls());
    m_bottom->addWidget(createProgress());

    m_controlsArea = new QWidget(page);
    auto *bottomLayout = new QVBoxLayout(m_controlsArea);
    bottomLayout->setContentsMargins(kMargin - Timeline::kInset, 8, kMargin - Timeline::kInset, 12);
    bottomLayout->setSpacing(12);
    bottomLayout->addWidget(m_timeline);
    bottomLayout->addWidget(m_bottom);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_view, 1);
    layout->addWidget(m_controlsArea);
    return page;
}

QWidget *TrimWindow::createControls()
{
    auto *controls = new QWidget(this);
    m_playButton = new PlayButton(controls);
    m_playButton->setAccessibleName(tr("trim.play"));
    m_playButton->setToolTip(tr("trim.play") + u'\t' + ui::shortcutText(Qt::Key_Space));
    connect(m_playButton, &QAbstractButton::clicked, this, [this] { setPlaying(!m_isPlaying); });
    m_kept = new QLabel(controls);
    m_kept->setObjectName(QStringLiteral("kept"));
    m_original = new QLabel(controls);
    m_original->setObjectName(QStringLiteral("original"));
    m_original->setForegroundRole(QPalette::PlaceholderText);
    auto *openButton = new QPushButton(tr("trim.open"), controls);
    openButton->setToolTip(tr("trim.open.hint") + u'\t' + ui::shortcutText(QKeySequence::Open));
    connect(openButton, &QPushButton::clicked, this, &TrimWindow::chooseFile);
    m_saveButton = new QPushButton(tr("trim.save"), controls);
    m_saveButton->setMinimumWidth(kSaveWidth);
    m_saveButton->setDefault(true);
    m_saveButton->setToolTip(tr("trim.save.hint") + u'\t' + ui::shortcutText(QKeySequence::Save));
    connect(m_saveButton, &QPushButton::clicked, this, &TrimWindow::save);
    // 正在保存时按钮不显示，快捷键跟着停用。
    new QShortcut(QKeySequence::Save, m_saveButton, m_saveButton, &QPushButton::click);

    auto *layout = new QHBoxLayout(controls);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    layout->addWidget(m_playButton);
    layout->addWidget(m_kept);
    layout->addWidget(m_original);
    layout->addStretch();
    layout->addWidget(openButton);
    layout->addWidget(m_saveButton);
    return controls;
}

QWidget *TrimWindow::createProgress()
{
    auto *page = new QWidget(this);
    m_progressText = new QLabel(page);
    m_progressText->setObjectName(QStringLiteral("progress"));
    m_progress = new QProgressBar(page);
    m_progress->setTextVisible(false);
    auto *cancelButton = new QPushButton(tr("alert.cancel"), page);
    cancelButton->setMinimumWidth(kSaveWidth);
    connect(cancelButton, &QPushButton::clicked, this, [this] {
        m_export.reset();
        setSaving(false);
    });

    auto *layout = new QHBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    layout->addWidget(m_progressText);
    layout->addWidget(m_progress, 1);
    layout->addWidget(cancelButton);
    return page;
}

void TrimWindow::updateLastRecording()
{
    const QString last = output::lastRecording();
    m_openLastButton->setVisible(!last.isEmpty());
    if (!last.isEmpty())
        m_openLastButton->setToolTip(QFileInfo(last).fileName());
}

void TrimWindow::chooseFile()
{
    const QString directory = kLastDirectory.saved().value_or(output::recordingDirectory());
    const QString path = QFileDialog::getOpenFileName(this, tr("trim.open.title"), directory, tr("trim.open.filter"));
    if (path.isEmpty())
        return;
    kLastDirectory.save(QFileInfo(path).absolutePath());
    openFile(path);
}

void TrimWindow::showEmpty()
{
    *m_loadCanceled = true;
    m_followTimer.stop();
    m_doneTimer.stop();
    m_player.reset();
    m_path.clear();
    m_cuts->reset();
    m_timeline->reset();
    setWindowTitle(tr("trim.title"));
    updateLastRecording();
    m_pages->setCurrentWidget(m_emptyPage);
}

void TrimWindow::openFile(const QString &path)
{
    *m_loadCanceled = true;
    m_loadCanceled = std::make_shared<std::atomic<bool>>(false);
    m_followTimer.stop();
    m_doneTimer.stop();
    m_player.reset();
    m_path = path;
    m_cuts->reset();
    m_timeline->reset();
    m_saveButton->setText(tr("trim.save"));
    setWindowTitle(tr("trim.titleWithFile").arg(QFileInfo(path).fileName()));

    // 打开以后才能剪。
    m_timeline->setEnabled(false);
    m_bottom->setEnabled(false);
    m_bottom->setCurrentIndex(0);
    setPlaying(false);
    m_playButton->reset();
    const bool switchingPage = m_pages->currentWidget() != m_editorPage;
    m_pages->setCurrentWidget(m_editorPage);
    if (switchingPage) {
        // 原生视频视图不能挂透明效果，只对下方控制区做淡入过渡。
        m_controlsArea->hide();
        ui::fadeIn(m_controlsArea);
    }

    m_player = platform::openVideo(m_path, m_view, [this](qint64 duration) { showOpened(duration); });
}

void TrimWindow::showOpened(qint64 duration)
{
    if (duration == 0) {
        ui::showWarning(tr("trim.unreadable"), tr("trim.unreadable.detail"));
        showEmpty();
        return;
    }
    m_cuts->setDuration(duration);
    m_original->setText(tr("trim.original").arg(durationText(duration)));
    m_timeline->setEnabled(true);
    m_bottom->setEnabled(true);
    const auto canceled = m_loadCanceled;
    QtConcurrent::run([path = m_path, duration, size = m_timeline->thumbnailSize(), canceled] {
        return Overview{platform::videoThumbnails(path, duration, Timeline::kThumbnailCount, size, *canceled),
                        platform::soundLevels(path, Timeline::kLevelCount, *canceled)};
    }).then(this, [this, canceled](const Overview &overview) {
        if (*canceled)
            return;
        m_timeline->setThumbnails(overview.thumbnails);
        m_timeline->setSoundLevels(overview.levels);
    });
}

bool TrimWindow::event(QEvent *event)
{
    // 刚录完新的录屏切回空白剪辑窗口时，更新“打开上次录屏”按钮。
    if (event->type() == QEvent::WindowActivate && m_path.isEmpty())
        updateLastRecording();
    return QWidget::event(event);
}

void TrimWindow::closeEvent(QCloseEvent *event)
{
    QWidget::closeEvent(event);
    platform::leaveFront();
}

void TrimWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (m_export || droppedVideo(*event->mimeData()).isEmpty())
        return;
    event->acceptProposedAction();
    // 原生视频画面会盖住 Qt 的遮罩，拖放期间暂时藏起来。
    if (m_pages->currentWidget() == m_editorPage)
        m_view->hide();
    m_dropHint->showOver();
}

void TrimWindow::dragLeaveEvent(QDragLeaveEvent *)
{
    m_dropHint->hideHint();
    if (m_pages->currentWidget() == m_editorPage)
        m_view->show();
}

void TrimWindow::dropEvent(QDropEvent *event)
{
    event->acceptProposedAction();
    m_dropHint->hideHint();
    if (m_pages->currentWidget() == m_editorPage)
        m_view->show();
    openFile(droppedVideo(*event->mimeData()));
}

void TrimWindow::refresh()
{
    m_kept->setText(tr("trim.kept").arg(durationText(m_cuts->keptDuration())));
    m_saveButton->setEnabled(!m_cuts->removed().isEmpty());
    if (m_doneTimer.isActive()) {
        m_doneTimer.stop();
        m_saveButton->setText(tr("trim.save"));
    }
}

void TrimWindow::setPlaying(bool playing)
{
    m_isPlaying = playing;
    m_playButton->setPlaying(playing);
    if (!playing) {
        m_followTimer.stop();
        if (m_player)
            m_player->setPlaying(false);
        return;
    }
    // 已经放完了，从头开始。
    if (m_timeline->position() >= m_cuts->end() - kFrameTime || m_timeline->position() < m_cuts->start())
        m_player->seek(m_cuts->start());
    m_player->setPlaying(true);
    m_followTimer.start();
}

void TrimWindow::followPlayer()
{
    const qint64 position = m_player->position();
    if (position >= m_cuts->end()) {
        showFrame(m_cuts->end());
        return;
    }
    const auto isInside = [position](const TimeRange &range) {
        return position >= range.start && position < range.end;
    };
    const Ranges &removed = m_cuts->removed();
    if (const auto cut = std::ranges::find_if(removed, isInside); cut != removed.end())
        m_player->seek(cut->end);
    m_timeline->setPosition(m_player->position());
}

void TrimWindow::showFrame(qint64 time)
{
    setPlaying(false);
    const qint64 position = std::clamp(time, m_cuts->start(), m_cuts->end());
    m_timeline->setPosition(position);
    m_player->seek(position);
}

void TrimWindow::save()
{
    setPlaying(false);
    const QString target = output::newRecordingPath(QStringLiteral("mp4"));
    const auto showProgress = [this](int percent) {
        m_progress->setValue(percent);
        m_progressText->setText(tr("trim.saving").arg(percent));
    };
    showProgress(0);
    setSaving(true);
    m_export = platform::exportVideo(m_path, target, m_cuts->kept(), showProgress,
                                     [this, target](const QString &error) { finishSaving(target, error); });
}

void TrimWindow::setSaving(bool saving)
{
    ui::crossfadeSwitch(m_bottom, saving ? 1 : 0);
    m_timeline->setEnabled(!saving);
    m_openShortcut->setEnabled(!saving);
}

void TrimWindow::finishSaving(const QString &target, const QString &error)
{
    m_export.reset();
    const QString saved = error.isEmpty() ? output::saveTrimmedRecording(m_path, target) : QString();
    if (!saved.isEmpty()) {
        m_saveButton->setText(tr("trim.saved"));
        m_doneTimer.start();
    }
    setSaving(false);
    if (!saved.isEmpty()) {
        output::revealRecording(saved);
        return;
    }
    if (error.isEmpty())
        output::showSaveError(tr("save.recording.failed"), QFileInfo(m_path).absolutePath());
    else
        ui::showWarning(tr("save.recording.failed"), error);
}

} // namespace stasis::trim
