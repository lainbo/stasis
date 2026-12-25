#include "capture/CaptureSession.h"

#include "capture/CaptureOverlay.h"
#include "capture/CaptureToolbar.h"
#include "capture/CopiedScreenshot.h"
#include "capture/Magnifier.h"
#include "capture/PinnedImage.h"
#include "capture/ScreenRecorder.h"
#include "capture/ScrollCapture.h"
#include "capture/Shortcuts.h"
#include "capture/TargetPicker.h"
#include "capture/ToolState.h"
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

namespace stasis {

CaptureSession::CaptureSession(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows,
                               CaptureHistory &history, QObject *parent)
    : QObject(parent)
    , m_tools(new ToolState(this))
    , m_history(history)
    , m_moments(history.momentsOn(frames))
    , m_shown(m_moments.size())
{
    if (!m_moments.isEmpty()) {
        const QList<CaptureOverlay::Content> &contents = m_moments.last().screens;
        const auto content = std::ranges::find_if_not(contents, &QRect::isEmpty, &CaptureOverlay::Content::selection);
        m_lastSelection = content->selection;
        m_lastScreen = content - contents.begin();
    }
    m_moments.append(CaptureMoment{.screens = {}, .windows = windows});
    QList<QRect> screens;
    for (const platform::ScreenFrame &frame : frames)
        screens.append(frame.geometry);
    m_picker = new TargetPicker(screens, this);
    m_picker->setWindows(windows);

    m_leaveAction = new QAction(ui::createIcon(QStringLiteral(":/icons/close.svg")), tr("退出截图"), this);
    m_leaveAction->setShortcuts(kLeaveKeys);
    showShortcutInToolTip(m_leaveAction);
    connect(m_leaveAction, &QAction::triggered, this, &CaptureSession::finish);

    const auto createAction = [this](const Command &command, const QList<QKeySequence> &fixed = {}) {
        QAction *action = Shortcuts::shared()->createAction(command, this, fixed);
        m_selectionActions.append(action);
        return action;
    };
    QAction *saveAction = createAction(saveCommand());
    connect(saveAction, &QAction::triggered, this, &CaptureSession::saveSelection);
    m_copyAction = createAction(copyCommand(), kConfirmKeys);
    connect(m_copyAction, &QAction::triggered, this, &CaptureSession::copySelection);
    m_pinAction = createAction(pinCommand());
    connect(m_pinAction, &QAction::triggered, this, &CaptureSession::pinSelection);
    QAction *textAction = createAction(extractTextCommand());
    connect(textAction, &QAction::triggered, this, &CaptureSession::copyText);

    // 只有快捷键，不放进工具栏。
    const auto createStep = [this](const QString &text, const QList<QKeySequence> &keys, int step) {
        auto *action = new QAction(text, this);
        action->setShortcuts(keys);
        action->setAutoRepeat(false);
        connect(action, &QAction::triggered, this, [this, step] { showMoment(m_shown + step); });
        return action;
    };
    const QList<QAction *> steps{createStep(tr("上一次截图"), kEarlierKeys, -1),
                                 createStep(tr("下一次截图"), kLaterKeys, 1)};
    m_restoreAction = new QAction(tr("恢复上次的选区"), this);
    m_restoreAction->setShortcuts(kRestoreKeys);
    m_restoreAction->setAutoRepeat(false);
    connect(m_restoreAction, &QAction::triggered, this, &CaptureSession::restoreSelection);
    m_pointerAction = Shortcuts::shared()->createAction(pointerCommand(), this);
    connect(m_pointerAction, &QAction::triggered, this, &CaptureSession::togglePointer);

    m_scrollAction = createAction(longCaptureCommand());
    m_scrollAction->setCheckable(true);
    connect(m_scrollAction, &QAction::toggled, this, &CaptureSession::setScrolling);
    m_recordAction = createAction(recordCommand());
    m_recordAction->setCheckable(true);
    connect(m_recordAction, &QAction::toggled, this, &CaptureSession::setRecording);
    // 选了标注工具就停下来画。
    connect(m_tools, &ToolState::toolChanged, this, [this] {
        if (m_tools->tool())
            m_scrollAction->setChecked(false);
    });
    auto *directions = new QActionGroup(this);
    QAction *verticalAction =
        directions->addAction(ui::createIcon(QStringLiteral(":/icons/scroll-vertical.svg")), tr("纵向"));
    verticalAction->setToolTip(tr("上下滚动。切换后从头开始截"));
    m_horizontalAction =
        directions->addAction(ui::createIcon(QStringLiteral(":/icons/scroll-horizontal.svg")), tr("横向"));
    m_horizontalAction->setToolTip(tr("左右滚动。切换后从头开始截"));
    for (QAction *action : directions->actions())
        action->setCheckable(true);
    verticalAction->setChecked(true);
    connect(m_horizontalAction, &QAction::toggled, this,
            [this](bool checked) { m_scroll->setDirection(checked ? Qt::Horizontal : Qt::Vertical); });

    const QList<QList<QAction *>> toolbarItems{
        {},           {m_scrollAction}, {m_recordAction}, {}, {m_leaveAction}, {m_pinAction},
        {textAction}, {saveAction},     {m_copyAction},
    };
    m_scrollToolbarItems = m_tools->toolbarItems() + toolbarItems;
    const auto afterScroll = m_scrollToolbarItems.indexOf({m_scrollAction}) + 1;
    m_scrollToolbarItems.insert(afterScroll, {m_horizontalAction});
    m_scrollToolbarItems.insert(afterScroll, {verticalAction});
    if (Magnifier::isEnabled()) {
        m_magnifier = std::make_unique<Magnifier>();
        connect(m_magnifier.get(), &Magnifier::colorCopied, this, &CaptureSession::finish);
    }
    for (const platform::ScreenFrame &frame : frames) {
        auto &overlay =
            m_overlays.emplace_back(std::make_unique<CaptureOverlay>(frame, toolbarItems, m_tools, m_picker));
        CaptureOverlay *current = overlay.get();
        current->addActions(steps);
        current->addActions({m_restoreAction, m_pointerAction});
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
    const auto it =
        std::ranges::find_if(m_overlays, [&](const auto &overlay) { return overlay->geometry().contains(cursor); });
    if (it != m_overlays.end()) {
        (*it)->activateWindow();
        // 鼠标还没动就显示预览和放大镜。
        m_picker->pointAt(cursor);
        if (m_magnifier)
            m_magnifier->pointAt(it->get(), (*it)->mapFromGlobal(cursor));
    }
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

void CaptureSession::updateActions()
{
    const CaptureOverlay *overlay = selectedOverlay();
    const bool hasSelection = overlay != nullptr;
    m_picker->setEnabled(!hasSelection);
    if (m_magnifier)
        m_magnifier->setActive(!hasSelection || overlay->isResizingSelection());
    m_tools->setEnabled(hasSelection);
    m_restoreAction->setEnabled(!hasSelection && !m_lastSelection.isEmpty());
    for (QAction *action : m_selectionActions)
        action->setEnabled(hasSelection);
    // 滚动截取和录屏只能在一块屏幕里进行。
    const bool withinScreen = hasSelection && overlay->isWithinScreen();
    m_recordAction->setEnabled(withinScreen);
    // 以前的画面和现在的页面接不上。
    m_scrollAction->setEnabled(withinScreen && isCurrent());
    // 长图是滚动时拼出来的，没有截图那一刻的指针。
    m_pointerAction->setEnabled(!hasSelection || !overlay->hasLongImage());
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
    closeTool();
    overlay->clearSelection();
    if (m_scroll && isCurrent()) {
        // 长截图时收起了其他屏幕的窗口。
        start();
        m_scroll.reset();
    }
    m_picker->pointAt(pos);
}

void CaptureSession::closeTool()
{
    if (m_tools->tool())
        m_tools->action(*m_tools->tool())->setChecked(false);
}

const CaptureMoment &CaptureSession::keepMoment()
{
    closeTool();
    CaptureMoment &moment = m_moments[m_shown];
    moment.screens.clear();
    for (const auto &overlay : m_overlays)
        moment.screens.append(overlay->takeContent());
    moment.nextNumber = m_tools->nextNumber();
    moment.dimming = m_tools->dimming();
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
    CaptureOverlay *overlay = m_overlays[m_lastScreen].get();
    // 选区在另一块屏幕上时，也能在这里画出看不见的标注，不能带进恢复的选区。
    overlay->clearSelection();
    overlay->setSelection(m_lastSelection);
    overlay->activateWindow();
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
        overlay->activateWindow();
        return;
    }
    closeTool();
    if (!m_scroll) {
        m_scroll = std::make_unique<ScrollCapture>(overlay->geometry(), overlay->selection(), overlay->imageScale(),
                                                   m_horizontalAction->isChecked() ? Qt::Horizontal : Qt::Vertical,
                                                   m_scrollToolbarItems);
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
    closeTool();
    m_recorder = std::make_unique<ScreenRecorder>(overlay->geometry(), overlay->selection(), overlay->imageScale(),
                                                  m_recordAction, m_leaveAction);
    connect(m_recorder.get(), &ScreenRecorder::finished, this, &CaptureSession::finish);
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
    copyScreenshot(image, overlay->selection().translated(overlay->geometry().topLeft()));
    output::saveCopiedImage(image);
    m_history.add(keepMoment());
    finish();
}

void CaptureSession::copyText()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const QImage image = selectedOverlay()->selectedImage();
    hideWindows();
    platform::restorePreviousApp();
    const auto copy = [this](const QString &text) {
        if (text.isEmpty()) {
            platform::activateApp();
            ui::showWarning(tr("没有识别到文字"),
                            tr("可能是文字太小或太模糊，把页面放大后再截一次。剪贴板里的内容没有变。"));
        } else {
            QGuiApplication::clipboard()->setText(text);
        }
        finish();
    };
    QtConcurrent::run(ocr::recognizeText, image).then(this, copy).onFailed(this, [this] {
        platform::activateApp();
        ui::showWarning(tr("没能识别文字"), tr("可能是内存不够，把选区缩小后再截一次。剪贴板里的内容没有变。"));
        finish();
    });
}

void CaptureSession::pinSelection()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const CaptureOverlay *overlay = selectedOverlay();
    const QRect screen = overlay->geometry();
    // 关闭后自己销毁，截图结束后仍然留在屏幕上。
    auto *pin = new PinnedImage(overlay->selectedImage(), screen.topLeft() + overlay->selection().topLeft(), screen);
    pin->showPinned();
    m_history.add(keepMoment());
    finish();
}

void CaptureSession::saveSelection()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const QImage image = selectedOverlay()->selectedImage();
    // 先收起覆盖窗口，保存对话框才不会被挡住。
    hideWindows();
    if (output::saveImage(image))
        m_history.add(keepMoment());
    finish();
}

void CaptureSession::hideWindows()
{
    if (m_scroll)
        m_scroll->stop();
    if (m_recorder)
        m_recorder->hide();
    for (const auto &overlay : m_overlays)
        overlay->hide();
}

void CaptureSession::finish()
{
    // 录屏时用户可以换到别的程序，先记下现在用的是哪个，再回到它。
    if (m_recorder)
        platform::activateApp();
    hideWindows();
    platform::restorePreviousApp();
    emit finished();
}

} // namespace stasis
