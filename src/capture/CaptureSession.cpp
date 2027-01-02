#include "capture/CaptureSession.h"

#include "capture/CaptureOverlay.h"
#include "capture/CaptureToolbar.h"
#include "capture/CopiedScreenshot.h"
#include "capture/Countdown.h"
#include "capture/Magnifier.h"
#include "capture/PinnedImage.h"
#include "capture/ScreenRecorder.h"
#include "capture/ScreenshotArchive.h"
#include "capture/ScrollCapture.h"
#include "capture/Shortcuts.h"
#include "capture/TargetPicker.h"
#include "capture/ToolState.h"
#include "capture/ToolbarLayout.h"
#include "config/Setting.h"
#include "ocr/TextRecognizer.h"
#include "output/ImageOutput.h"
#include "platform/OutsideClicks.h"
#include "platform/Windowing.h"
#include "ui/Alerts.h"
#include "ui/Icon.h"

#include <QAction>
#include <QActionGroup>
#include <QClipboard>
#include <QCursor>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QUrl>
#include <QtConcurrentRun>

#include <algorithm>
#include <array>
#include <functional>
#include <utility>

namespace stasis {

namespace {

// 截图界面淡出时每隔多少毫秒变淡一次，一共多少次。
constexpr int kFadeInterval = 15;
constexpr int kFadeSteps = 12;

// 可以选的倒数时间，单位是秒。
constexpr std::array kDelays{3, 5, 10, 30};
constexpr int kDefaultDelay = 5;
const config::Setting<int> kDelay("delayedCapture/seconds", {.isValid = [](int seconds) {
                                      return std::ranges::find(kDelays, seconds) != kDelays.end();
                                  }});

} // namespace

CaptureSession::CaptureSession(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows,
                               CaptureHistory &history, ScreenshotArchive &archive, QObject *parent)
    : QObject(parent)
    , m_tools(new ToolState(this))
    , m_history(history)
    , m_archive(archive)
    , m_moments(history.momentsOn(frames))
    , m_shown(m_moments.size())
{
    if (!m_moments.isEmpty()) {
        const QList<CaptureOverlay::Content> &contents = m_moments.last().screens;
        const auto content = std::ranges::find_if_not(contents, &QRectF::isEmpty, &CaptureOverlay::Content::selection);
        m_lastSelection = content->selection;
        m_lastScreen = content - contents.begin();
    }
    m_moments.append(CaptureMoment{.screens = {}, .windows = windows});
    QList<QRect> screens;
    for (const platform::ScreenFrame &frame : frames)
        screens.append(frame.geometry);
    m_picker = new TargetPicker(screens, this);
    m_picker->setWindows(windows);

    m_leaveAction = new QAction(ui::createIcon(leaveButton().icon), leaveButton().name, this);
    m_leaveAction->setObjectName(leaveButton().id);
    m_leaveAction->setShortcuts(kLeaveKeys);
    showShortcutInToolTip(m_leaveAction);
    connect(m_leaveAction, &QAction::triggered, this, &CaptureSession::finish);

    const auto createAction = [this](const Command &command, const QList<QKeySequence> &fixed = {}) {
        QAction *action = Shortcuts::shared()->createAction(command, this, fixed);
        m_outputActions.append(action);
        return action;
    };
    // 不用先框选，没有选区时处理鼠标下面识别出的范围。
    const auto runOnTarget = [this](const QAction *action, void (CaptureSession::*run)()) {
        connect(action, &QAction::triggered, this, [this, run] {
            if (selectTarget())
                (this->*run)();
        });
    };
    runOnTarget(createAction(saveCommand()), &CaptureSession::saveSelection);
    m_copyAction = createAction(copyCommand(), kConfirmKeys);
    m_copyAction->setProperty("primary", true);
    runOnTarget(m_copyAction, &CaptureSession::copySelection);
    m_pinAction = createAction(pinCommand());
    runOnTarget(m_pinAction, &CaptureSession::pinSelection);
    runOnTarget(createAction(extractTextCommand()), &CaptureSession::copyText);

    // 只有快捷键，不放进工具栏。
    const auto createSwitch = [this](const Command &command, const std::function<void()> &run) {
        QAction *action = Shortcuts::shared()->createAction(command, this);
        connect(action, &QAction::triggered, this, run);
        return action;
    };
    m_restoreAction = createSwitch(restoreSelectionCommand(), [this] { restoreSelection(); });
    QAction *earlierAction = createSwitch(earlierCaptureCommand(), [this] { showMoment(m_shown - 1); });
    QAction *laterAction = createSwitch(laterCaptureCommand(), [this] { showMoment(m_shown + 1); });
    m_windowsOnlyAction = Shortcuts::shared()->createAction(windowsOnlyCommand(), this);
    connect(m_windowsOnlyAction, &QAction::triggered, this, [this] {
        if (!m_picker->target().isEmpty())
            m_picker->toggleElements();
    });
    m_pointerAction = Shortcuts::shared()->createAction(pointerCommand(), this);
    connect(m_pointerAction, &QAction::triggered, this, &CaptureSession::togglePointer);

    m_scrollAction = createAction(longCaptureCommand());
    m_scrollAction->setCheckable(true);
    connect(m_scrollAction, &QAction::toggled, this, &CaptureSession::setScrolling);
    m_recordAction = createAction(recordCommand());
    m_recordAction->setCheckable(true);
    connect(m_recordAction, &QAction::toggled, this, &CaptureSession::setRecording);
    m_delayAction = createAction(delayedCaptureCommand());
    m_delayAction->setCheckable(true);
    connect(m_delayAction, &QAction::toggled, this, [this](bool on) {
        if (!on)
            return;
        m_scrollAction->setChecked(false);
        closeTool();
    });
    // 选了标注工具就停下来画。
    connect(m_tools, &ToolState::toolChanged, this, [this] {
        if (!m_tools->tool())
            return;
        m_scrollAction->setChecked(false);
        m_delayAction->setChecked(false);
    });
    auto *directions = new QActionGroup(this);
    QAction *verticalAction = directions->addAction(ui::createIcon(QStringLiteral(":/icons/scroll-vertical.svg")),
                                                    tr("longCapture.vertical"));
    verticalAction->setToolTip(tr("longCapture.vertical.hint"));
    m_horizontalAction = directions->addAction(ui::createIcon(QStringLiteral(":/icons/scroll-horizontal.svg")),
                                               tr("longCapture.horizontal"));
    m_horizontalAction->setToolTip(tr("longCapture.horizontal.hint"));
    for (QAction *action : directions->actions())
        action->setCheckable(true);
    verticalAction->setChecked(true);
    connect(m_horizontalAction, &QAction::toggled, this,
            [this](bool checked) { m_scroll->setDirection(checked ? Qt::Horizontal : Qt::Vertical); });

    const QList<QAction *> sessionActions = m_outputActions + QList{m_leaveAction};
    QList<QList<QAction *>> buttons;
    for (QAction *action : sessionActions)
        buttons.append({action});
    QList<QList<QAction *>> scrollItems = arrangeToolbar(m_tools->toolbarItems() + buttons);
    // 滚动时要能停下来和换方向，没有放进工具栏时也显示。
    if (!scrollItems.contains({m_scrollAction}))
        scrollItems = QList<QList<QAction *>>{{m_scrollAction}, {}} + scrollItems;
    // 滚动时没有撤销和重做，它们空出来的地方不留多余的分隔线。
    for (const QList<QAction *> &item : std::as_const(scrollItems)) {
        if (!item.isEmpty() || (!m_scrollToolbarItems.isEmpty() && !m_scrollToolbarItems.last().isEmpty()))
            m_scrollToolbarItems.append(item);
    }
    if (m_scrollToolbarItems.last().isEmpty())
        m_scrollToolbarItems.removeLast();
    const auto afterScroll = m_scrollToolbarItems.indexOf({m_scrollAction}) + 1;
    m_scrollToolbarItems.insert(afterScroll, {m_horizontalAction});
    m_scrollToolbarItems.insert(afterScroll, {verticalAction});
    if (Magnifier::isEnabled()) {
        m_magnifier = std::make_unique<Magnifier>();
        connect(m_magnifier.get(), &Magnifier::colorCopied, this, &CaptureSession::finish);
    }
    const QList<QList<QAction *>> delayMenu = createDelayMenu();
    createRatios();
    for (const platform::ScreenFrame &frame : frames) {
        auto &overlay = m_overlays.emplace_back(std::make_unique<CaptureOverlay>(frame, buttons, m_tools, m_picker));
        CaptureOverlay *current = overlay.get();
        current->setDelayMenu(m_delayAction, delayMenu);
        current->setRatios(m_ratios);
        // 没有放进工具栏的，快捷键也能用。
        current->addActions(sessionActions
                            + QList{m_restoreAction, m_windowsOnlyAction, m_pointerAction, earlierAction, laterAction});
        connect(current, &CaptureOverlay::selectionStarted, this, [this, current] {
            for (const auto &other : m_overlays) {
                if (other.get() != current)
                    other->clearSelection();
            }
        });
        current->setReselectCheck([this] {
            const CaptureOverlay *selected = selectedOverlay();
            return !selected || !selected->hasWork();
        });
        connect(current, &CaptureOverlay::selectionChanged, this, &CaptureSession::updateActions);
        connect(current, &CaptureOverlay::confirmRequested, m_copyAction, &QAction::trigger);
        connect(current, &CaptureOverlay::pinRequested, m_pinAction, &QAction::trigger);
        connect(current, &CaptureOverlay::backRequested, this, &CaptureSession::goBack);
        connect(current, &CaptureOverlay::copyTextRequested, this, [this](const QString &text) {
            QGuiApplication::clipboard()->setText(text);
            finish();
        });
        connect(current, &CaptureOverlay::openRequested, this, [this](const QUrl &url) {
            // 先把前台交还给原来的程序，之后打开的浏览器才会留在最前面。
            finish();
            QDesktopServices::openUrl(url);
        });
        if (m_magnifier)
            m_magnifier->watch(current, frame);
    }
    for (qsizetype i = 0; i < frames.size(); ++i) {
        QList<CaptureOverlay *> joined;
        for (qsizetype j = 0; j < frames.size(); ++j) {
            if (platform::canJoin(frames[i], frames[j]))
                joined.append(m_overlays[j].get());
        }
        m_overlays[i]->setJoined(joined);
    }
    updateActions();
}

CaptureSession::~CaptureSession() = default;

void CaptureSession::showOverlays()
{
    for (const auto &overlay : m_overlays) {
        platform::prepareOverlayWindow(overlay.get());
        overlay->show();
    }
    platform::activateApp();
}

void CaptureSession::start()
{
    showOverlays();

    // 让鼠标所在屏幕的窗口接收键盘输入。
    const QPoint cursor = QCursor::pos();
    if (CaptureOverlay *overlay = overlayAt(cursor)) {
        overlay->activateWindow();
        // 鼠标还没动就显示预览和放大镜。
        m_picker->pointAt(cursor);
        if (m_magnifier)
            m_magnifier->pointAt(overlay, overlay->mapFromGlobal(cursor));
    }
}

void CaptureSession::startFullScreen()
{
    start();
    if (CaptureOverlay *overlay = overlayAt(QCursor::pos()))
        select(overlay, {QPointF(), overlay->image().deviceIndependentSize()});
}

void CaptureSession::startWith(const QRect &screen, const QRectF &selection)
{
    start();
    const auto it = std::ranges::find(m_overlays, screen, [](const auto &overlay) { return overlay->geometry(); });
    if (it != m_overlays.end())
        select(it->get(), selection);
}

QList<QList<QAction *>> CaptureSession::createDelayMenu()
{
    m_delays = new QActionGroup(this);
    const int saved = kDelay.saved().value_or(kDefaultDelay);
    QList<QList<QAction *>> items;
    for (const int seconds : kDelays) {
        QAction *option = m_delays->addAction(tr("delayedCapture.seconds").arg(seconds));
        option->setCheckable(true);
        option->setChecked(seconds == saved);
        option->setData(seconds);
        items.append({option});
    }
    connect(m_delays, &QActionGroup::triggered, this,
            [](const QAction *option) { kDelay.save(option->data().toInt()); });
    auto *startAction =
        new QAction(ui::createIcon(QStringLiteral(":/icons/start.svg")), tr("delayedCapture.start"), this);
    startAction->setPriority(QAction::HighPriority);
    startAction->setProperty("primary", true);
    startAction->setToolTip(tr("delayedCapture.start.hint"));
    connect(startAction, &QAction::triggered, this, &CaptureSession::startCountdown);
    return items << QList<QAction *>{} << QList<QAction *>{startAction};
}

void CaptureSession::createRatios()
{
    m_ratios = new QActionGroup(this);
    m_ratios->addAction(tr("selection.anyRatio"))->setData(QSize());
    for (const QSize &ratio : {QSize(1, 1), QSize(4, 3), QSize(3, 2), QSize(16, 9), QSize(3, 4), QSize(9, 16)})
        m_ratios->addAction(QStringLiteral("%1:%2").arg(ratio.width()).arg(ratio.height()))->setData(ratio);
    for (QAction *action : m_ratios->actions())
        action->setCheckable(true);
    m_ratios->actions().first()->setChecked(true);
    connect(m_ratios, &QActionGroup::triggered, this, [this] {
        useRatio(ratio());
        selectedOverlay()->applyRatio();
    });
}

QSize CaptureSession::ratio() const
{
    return m_ratios->checkedAction()->data().toSize();
}

void CaptureSession::useRatio(const QSize &ratio)
{
    const QList<QAction *> actions = m_ratios->actions();
    (*std::ranges::find(actions, ratio, [](const QAction *action) {
        return action->data().toSize();
    }))->setChecked(true);
    for (const auto &overlay : m_overlays)
        overlay->setRatio(ratio);
}

void CaptureSession::startCountdown()
{
    const CaptureOverlay *selected = selectedOverlay();
    const QRect screen = selected->geometry();
    const QRectF selection = selected->exactSelection();
    fadeOut();
    platform::restorePreviousApp();
    m_countdown = std::make_unique<Countdown>(m_delays->checkedAction()->data().toInt(), screen, selection, this);
    for (const auto &overlay : m_overlays) {
        if (const QRectF shown = overlay->shownSelection(); overlay.get() != selected && !shown.isEmpty())
            m_countdown->addScreen(overlay->geometry(), shown);
    }
    connect(m_countdown.get(), &Countdown::canceled, this, &CaptureSession::finish);
    connect(m_countdown.get(), &Countdown::finished, this, [this, screen, selection] {
        m_countdown->stop();
        emit delayEnded(screen, selection);
    });
    m_countdown->start();
}

bool CaptureSession::keepRecording()
{
    return m_recorder && m_recorder->keepRecording();
}

CaptureOverlay *CaptureSession::selectedOverlay() const
{
    const auto it = std::ranges::find_if(m_overlays, [](const auto &overlay) { return overlay->hasSelection(); });
    return it != m_overlays.end() ? it->get() : nullptr;
}

CaptureOverlay *CaptureSession::overlayAt(const QPoint &pos) const
{
    const auto it =
        std::ranges::find_if(m_overlays, [&pos](const auto &overlay) { return overlay->geometry().contains(pos); });
    return it != m_overlays.end() ? it->get() : nullptr;
}

void CaptureSession::select(CaptureOverlay *overlay, const QRectF &selection)
{
    // 选区在另一块屏幕上时，也能在这里画出看不见的标注，不能带进新的选区。
    overlay->clearSelection();
    overlay->setSelection(selection);
    overlay->activateWindow();
}

bool CaptureSession::selectTarget()
{
    // 接收按键的可能是另一块屏幕的窗口，所以按鼠标的位置找。
    const auto pos = m_picker->pos();
    if (CaptureOverlay *overlay = pos ? overlayAt(*pos) : nullptr)
        overlay->selectTarget();
    return selectedOverlay();
}

void CaptureSession::updateActions()
{
    const CaptureOverlay *overlay = selectedOverlay();
    const bool hasSelection = overlay != nullptr;
    m_picker->setEnabled(!hasSelection);
    if (m_magnifier)
        m_magnifier->setActive(!hasSelection || overlay->isResizingSelection());
    m_tools->setEnabled(hasSelection);
    const bool hasLongImage = hasSelection && overlay->hasLongImage();
    m_restoreAction->setEnabled(!hasLongImage && !m_lastSelection.isEmpty());
    m_windowsOnlyAction->setEnabled(!hasSelection);
    m_delayAction->setEnabled(hasSelection);
    // 滚动截取和录屏只能在一块屏幕里进行。
    const bool withinScreen = hasSelection && overlay->isWithinScreen();
    m_recordAction->setEnabled(withinScreen);
    // 以前的画面和现在的页面接不上。
    m_scrollAction->setEnabled(withinScreen && isCurrent());
    // 长图是滚动时拼出来的，没有截图那一刻的指针。
    m_pointerAction->setEnabled(!hasLongImage);
}

void CaptureSession::goBack(const QPoint &pos)
{
    CaptureOverlay *overlay = selectedOverlay();
    if (!overlay) {
        finish();
        return;
    }
    m_scrollAction->setChecked(false);
    if (overlay->hasWork())
        return;
    closeMenu();
    overlay->clearSelection();
    if (m_scroll && isCurrent()) {
        // 长截图时收起了其他屏幕的窗口。
        start();
        m_scroll.reset();
    }
    m_picker->pointAt(pos);
}

void CaptureSession::closeMenu()
{
    m_delayAction->setChecked(false);
    closeTool();
}

void CaptureSession::closeTool()
{
    if (m_tools->tool())
        m_tools->action(*m_tools->tool())->setChecked(false);
}

const CaptureMoment &CaptureSession::keepMoment()
{
    closeMenu();
    CaptureMoment &moment = m_moments[m_shown];
    moment.screens.clear();
    for (const auto &overlay : m_overlays)
        moment.screens.append(overlay->takeContent());
    moment.nextNumber = m_tools->nextNumber();
    moment.dimming = m_tools->dimming();
    moment.ratio = ratio();
    return moment;
}

void CaptureSession::showMoment(qsizetype index)
{
    if (index < 0 || index >= m_moments.size())
        return;
    keepMoment();
    m_shown = index;
    const CaptureMoment &moment = m_moments[index];
    m_tools->setNextNumber(moment.nextNumber);
    m_tools->setDimming(moment.dimming);
    useRatio(moment.ratio);
    m_picker->setWindows(moment.windows);
    for (qsizetype i = 0; i < moment.screens.size(); ++i) {
        const CaptureOverlay::Content &content = moment.screens[i];
        m_overlays[i]->showContent(content);
        if (m_magnifier)
            m_magnifier->watch(m_overlays[i].get(), {content.geometry, content.screen()});
    }
    for (const auto &overlay : m_overlays)
        overlay->updateTextures();
    // 长截图时收起了其他屏幕的窗口。
    start();
    if (CaptureOverlay *overlay = selectedOverlay())
        overlay->activateWindow();
}

void CaptureSession::restoreSelection()
{
    CaptureOverlay *target = m_overlays[m_lastScreen].get();
    CaptureOverlay *selected = selectedOverlay();
    if (selected && target->isJoinedWith(selected)) {
        useRatio({});
        target->takeSelection(m_lastSelection);
        return;
    }
    if (selected && selected->hasWork())
        return;
    // 上次的选区不一定是现在的比例。
    useRatio({});
    // 先选中再清除，中间一直有选区，打开的工具才不会收起。
    select(target, m_lastSelection);
    if (selected)
        selected->clearSelection();
}

void CaptureSession::togglePointer()
{
    // 指针可能在没有选区的屏幕上。
    for (const auto &overlay : m_overlays) {
        overlay->togglePointer();
        if (m_magnifier)
            m_magnifier->watch(overlay.get(), {overlay->geometry(), overlay->image()});
    }
}

void CaptureSession::setScrolling(bool scrolling)
{
    CaptureOverlay *overlay = selectedOverlay();
    if (!scrolling) {
        takeLongImage();
        platform::prepareOverlayWindow(overlay);
        overlay->show();
        m_scroll->stop();
        for (QWidget *window : m_scroll->windows())
            window->hide();
        overlay->activateWindow();
        return;
    }
    closeMenu();
    if (!m_scroll) {
        m_scroll = std::make_unique<ScrollCapture>(
            overlay->geometry(), overlay->exactSelection(), overlay->imageScale(),
            m_horizontalAction->isChecked() ? Qt::Horizontal : Qt::Vertical, m_scrollToolbarItems,
            m_tools->actions() + m_outputActions + QList{m_leaveAction});
        connect(m_scroll.get(), &ScrollCapture::pinRequested, m_pinAction, &QAction::trigger);
        connect(m_scroll.get(), &ScrollCapture::backRequested, this, [this](const QPoint &pos) {
            // 滚动时右键点的是下面的程序，它可能在前台，还会弹出自己的菜单。
            platform::activateApp();
            goBack(pos);
            platform::closeOutsideMenus();
        });
    }
    m_scroll->start();
    for (const auto &other : m_overlays)
        other->hide();
    m_scroll->activate();
}

void CaptureSession::setRecording(bool recording)
{
    CaptureOverlay *overlay = selectedOverlay();
    if (!recording) {
        overlay->setSelection(m_recorder->selection());
        showOverlays();
        overlay->activateWindow();
        m_recorder->hide();
        // 现在正在处理它的工具栏上按钮的点击。
        m_recorder.release()->deleteLater();
        return;
    }
    m_scrollAction->setChecked(false);
    closeMenu();
    m_recorder = std::make_unique<ScreenRecorder>(overlay->geometry(), overlay->exactSelection(), overlay->imageScale(),
                                                  ratio(), m_recordAction, m_leaveAction);
    connect(m_recorder.get(), &ScreenRecorder::finished, this, &CaptureSession::end);
    connect(m_recorder.get(), &ScreenRecorder::recordingChanged, this, &CaptureSession::recordingChanged);
    m_recorder->show();
    for (const auto &other : m_overlays)
        other->hide();
}

void CaptureSession::takeLongImage()
{
    if (const auto image = m_scroll->result())
        selectedOverlay()->showLongImage(*image);
}

void CaptureSession::copySelection()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const CaptureOverlay *overlay = selectedOverlay();
    const QImage image = overlay->selectedImage();
    copyScreenshot(image, overlay->exactSelection().toRect().translated(overlay->geometry().topLeft()));
    output::saveCopiedImage(image);
    m_history.add(keepMoment());
    m_archive.add(image);
    finish();
}

void CaptureSession::copyText()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const QImage image = selectedOverlay()->selectedImage();
    fadeOut();
    platform::restorePreviousApp();
    const auto copy = [this](const QString &text) {
        if (text.isEmpty()) {
            platform::activateApp();
            ui::showWarning(tr("extractText.nothing"), tr("extractText.nothing.detail"));
        } else {
            QGuiApplication::clipboard()->setText(text);
        }
        finish();
    };
    QtConcurrent::run(ocr::recognizeText, image).then(this, copy).onFailed(this, [this] {
        platform::activateApp();
        ui::showWarning(tr("extractText.failed"), tr("extractText.failed.detail"));
        finish();
    });
}

void CaptureSession::pinSelection()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const CaptureOverlay *overlay = selectedOverlay();
    const QRect screen = overlay->geometry();
    const QImage image = overlay->selectedImage();
    // 关闭后自己销毁，截图结束后仍然留在屏幕上。
    auto *pin = new PinnedImage(image, screen.topLeft() + overlay->exactSelection().topLeft().toPoint(), screen);
    pin->showPinned();
    m_history.add(keepMoment());
    m_archive.add(image);
    finish();
}

void CaptureSession::saveSelection()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const QImage image = selectedOverlay()->selectedImage();
    // 对话框开着时，页面还能在下面滚动。
    if (m_scroll)
        m_scroll->stop();
    // 截图界面留在对话框下面，选好位置才淡出。
    auto raiser = platform::raiseDialogs();
    const bool isSaved = output::saveImage(image);
    raiser.reset();
    if (isSaved) {
        m_history.add(keepMoment());
        m_archive.add(image);
        finish();
    } else if (m_scrollAction->isChecked()) {
        m_scroll->start();
        m_scroll->activate();
    } else {
        selectedOverlay()->activateWindow();
    }
}

void CaptureSession::fadeOut()
{
    QList<QWidget *> windows;
    for (const auto &overlay : m_overlays)
        windows.append(overlay.get());
    if (m_scroll) {
        m_scroll->stop();
        windows.append(m_scroll->windows());
    }
    if (m_recorder)
        m_recorder->hide();
    if (m_countdown)
        m_countdown->stop();
    windows.removeIf([](const QWidget *window) { return !window->isVisible() || !window->isEnabled(); });
    if (windows.isEmpty())
        return;

    for (QWidget *window : windows) {
        platform::releaseMouse(window);
        // 禁用以后按键不起作用。先停止重绘，按钮才不会在淡出时变灰。
        window->setUpdatesEnabled(false);
        window->setEnabled(false);
    }
    // 不按经过的时间计算：保存对话框关闭、前台换回原来的程序时，主线程可能停 0.1 秒，画面会一下子跳过去。
    m_fade.setTimerType(Qt::PreciseTimer);
    connect(&m_fade, &QTimer::timeout, this, [this, windows, left = kFadeSteps]() mutable {
        --left;
        const qreal rest = qreal(left) / kFadeSteps;
        for (QWidget *window : windows)
            window->setWindowOpacity(rest * rest);
        if (left > 0)
            return;
        m_fade.stop();
        for (QWidget *window : windows)
            window->hide();
        if (m_isFinished)
            emit closed();
    });
    m_fade.start(kFadeInterval);
}

void CaptureSession::finish()
{
    end(true);
}

void CaptureSession::end(bool restorePrevious)
{
    // 录屏时用户可以换到别的程序，先记下现在用的是哪个，再回到它。
    if (restorePrevious && m_recorder)
        platform::activateApp();
    fadeOut();
    if (restorePrevious)
        platform::restorePreviousApp();
    m_isFinished = true;
    emit finished();
    if (!m_fade.isActive())
        emit closed();
}

} // namespace stasis
