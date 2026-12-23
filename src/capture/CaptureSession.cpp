#include "capture/CaptureSession.h"

#include "capture/CaptureOverlay.h"
#include "capture/Magnifier.h"
#include "capture/PinnedImage.h"
#include "capture/ScrollCapture.h"
#include "capture/TargetPicker.h"
#include "capture/ToolState.h"
#include "ocr/TextRecognizer.h"
#include "output/ImageOutput.h"
#include "platform/OutsideClicks.h"
#include "platform/Windowing.h"
#include "ui/Alerts.h"

#include <QAction>
#include <QActionGroup>
#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QIcon>
#include <QtConcurrentRun>

#include <algorithm>

namespace stasis {

CaptureSession::CaptureSession(const QList<platform::ScreenFrame> &frames, const QList<platform::ScreenWindow> &windows,
                               QObject *parent)
    : QObject(parent)
    , m_tools(new ToolState(this))
{
    QList<QRect> screens;
    for (const platform::ScreenFrame &frame : frames)
        screens.append(frame.geometry);
    m_picker = new TargetPicker(windows, screens, this);

    m_cancelAction = createAction(QStringLiteral(":/icons/close.svg"), tr("退出截图"), {Qt::Key_Escape});
    m_saveAction = createAction(QStringLiteral(":/icons/save.svg"), tr("保存"), {QKeySequence::Save});
    m_copyAction = createAction(QStringLiteral(":/icons/copy.svg"), tr("复制"),
                                {QKeySequence::Copy, Qt::Key_Return, Qt::Key_Enter});
    connect(m_cancelAction, &QAction::triggered, this, &CaptureSession::finish);
    connect(m_saveAction, &QAction::triggered, this, &CaptureSession::saveSelection);
    connect(m_copyAction, &QAction::triggered, this, &CaptureSession::copySelection);

    m_pinAction = new QAction(QIcon(QStringLiteral(":/icons/pin.svg")), tr("固定在屏幕"), this);
    m_pinAction->setToolTip(tr("固定在屏幕：图片一直显示在其他窗口上面。也可以按鼠标中键"));
    connect(m_pinAction, &QAction::triggered, this, &CaptureSession::pinSelection);

    auto *textAction = new QAction(QIcon(QStringLiteral(":/icons/copy-text.svg")), tr("复制识别到的文字"), this);
    connect(textAction, &QAction::triggered, this, &CaptureSession::copyText);

    m_scrollAction = new QAction(QIcon(QStringLiteral(":/icons/scroll-capture.svg")), tr("长截图"), this);
    m_scrollAction->setToolTip(tr("长截图：滚动页面，拼成一张长图"));
    m_scrollAction->setCheckable(true);
    connect(m_scrollAction, &QAction::toggled, this, &CaptureSession::setScrolling);
    // 选了标注工具就停下来画。
    connect(m_tools, &ToolState::toolChanged, this, [this] {
        if (m_tools->tool())
            m_scrollAction->setChecked(false);
    });
    auto *directions = new QActionGroup(this);
    QAction *verticalAction = directions->addAction(QIcon(QStringLiteral(":/icons/scroll-vertical.svg")), tr("纵向"));
    verticalAction->setToolTip(tr("上下滚动。换方向后重新开始截"));
    m_horizontalAction = directions->addAction(QIcon(QStringLiteral(":/icons/scroll-horizontal.svg")), tr("横向"));
    m_horizontalAction->setToolTip(tr("左右滚动。换方向后重新开始截"));
    for (QAction *action : directions->actions())
        action->setCheckable(true);
    verticalAction->setChecked(true);
    connect(m_horizontalAction, &QAction::toggled, this,
            [this](bool checked) { m_scroll->setDirection(checked ? Qt::Horizontal : Qt::Vertical); });

    const QList<QList<QAction *>> toolbarItems = m_tools->toolbarItems()
        + QList<QList<QAction *>>{
            {}, {m_scrollAction}, {}, {m_cancelAction}, {m_pinAction}, {textAction}, {m_saveAction}, {m_copyAction},
        };
    m_scrollToolbarItems = toolbarItems;
    const auto afterScroll = toolbarItems.indexOf({m_scrollAction}) + 1;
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
        if (m_magnifier)
            m_magnifier->watch(current, frame);
    }
    updateActions();
}

CaptureSession::~CaptureSession() = default;

void CaptureSession::start()
{
    for (const auto &overlay : m_overlays) {
        platform::prepareOverlayWindow(overlay.get());
        overlay->show();
    }
    platform::activateApp();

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

QAction *CaptureSession::createAction(const QString &iconPath, const QString &text,
                                      const QList<QKeySequence> &shortcuts)
{
    auto *action = new QAction(QIcon(iconPath), text, this);
    action->setShortcuts(shortcuts);
    action->setToolTip(QStringLiteral("%1  %2").arg(text, shortcuts.first().toString(QKeySequence::NativeText)));
    return action;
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
    m_saveAction->setEnabled(hasSelection);
    m_copyAction->setEnabled(hasSelection);
    m_pinAction->setEnabled(hasSelection);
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
    if (m_scroll) {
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

void CaptureSession::takeLongImage()
{
    if (const auto image = m_scroll->result())
        selectedOverlay()->showLongImage(*image);
}

void CaptureSession::copySelection()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    output::copyImage(selectedOverlay()->selectedImage());
    finish();
}

void CaptureSession::copyText()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const QImage image = selectedOverlay()->selectedImage();
    hideWindows();
    platform::restorePreviousApp();
    QtConcurrent::run(ocr::recognizeText, image).then(this, [this](const QString &text) {
        if (text.isEmpty()) {
            platform::activateApp();
            ui::showWarning(tr("没有识别到文字"), tr("选区里没有文字，或者文字太模糊。剪贴板里的内容没有改变。"));
        } else {
            QGuiApplication::clipboard()->setText(text);
        }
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
    finish();
}

void CaptureSession::saveSelection()
{
    if (m_scrollAction->isChecked())
        takeLongImage();
    const QImage image = selectedOverlay()->selectedImage();
    // 先收起覆盖窗口，保存对话框才不会被挡住。
    hideWindows();
    output::saveImageWithDialog(image);
    finish();
}

void CaptureSession::hideWindows()
{
    if (m_scroll)
        m_scroll->stop();
    for (const auto &overlay : m_overlays)
        overlay->hide();
}

void CaptureSession::finish()
{
    hideWindows();
    platform::restorePreviousApp();
    emit finished();
}

} // namespace stasis
