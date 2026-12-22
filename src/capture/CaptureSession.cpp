#include "capture/CaptureSession.h"

#include "capture/CaptureOverlay.h"
#include "capture/ScrollCapture.h"
#include "capture/TargetPicker.h"
#include "capture/ToolState.h"
#include "output/ImageOutput.h"
#include "platform/Windowing.h"

#include <QAction>
#include <QActionGroup>
#include <QCursor>
#include <QIcon>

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

    // 只有快捷键，不放进工具栏。Mac 键盘上的 delete 键在 Qt 里是 Backspace。
    m_deleteAction = new QAction(tr("删除标注"), this);
    m_deleteAction->setShortcuts({Qt::Key_Backspace, Qt::Key_Delete});
    connect(m_deleteAction, &QAction::triggered, this, [this] { selectedOverlay()->deleteSelectedAnnotation(); });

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

    const QList<QList<QAction *>> toolbarItems{
        {m_tools->action(Tool::Arrow), m_tools->action(Tool::Line)},
        {m_tools->action(Tool::Rectangle), m_tools->action(Tool::Ellipse), m_tools->action(Tool::Spotlight)},
        {m_tools->action(Tool::Text)},
        {m_tools->action(Tool::Highlighter)},
        {m_tools->action(Tool::Mosaic)},
        {},
        {m_scrollAction},
        {},
        {m_cancelAction},
        {m_saveAction},
        {m_copyAction},
    };
    m_scrollToolbarItems = toolbarItems;
    const auto afterScroll = toolbarItems.indexOf({m_scrollAction}) + 1;
    m_scrollToolbarItems.insert(afterScroll, {m_horizontalAction});
    m_scrollToolbarItems.insert(afterScroll, {verticalAction});
    for (const platform::ScreenFrame &frame : frames) {
        auto &overlay =
            m_overlays.emplace_back(std::make_unique<CaptureOverlay>(frame, toolbarItems, m_tools, m_picker));
        CaptureOverlay *current = overlay.get();
        current->addAction(m_deleteAction);
        connect(current, &CaptureOverlay::selectionStarted, this, [this, current] {
            for (const auto &other : m_overlays) {
                if (other.get() != current)
                    other->clearSelection();
            }
        });
        connect(current, &CaptureOverlay::selectionChanged, this, &CaptureSession::updateActions);
        connect(current, &CaptureOverlay::confirmRequested, m_copyAction, &QAction::trigger);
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
        // 鼠标还没动就显示预览。
        m_picker->pointAt(cursor);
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
    const bool hasSelection = selectedOverlay() != nullptr;
    m_picker->setEnabled(!hasSelection);
    m_saveAction->setEnabled(hasSelection);
    m_copyAction->setEnabled(hasSelection);
    m_deleteAction->setEnabled(hasSelection);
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
    if (m_tools->tool())
        m_tools->action(*m_tools->tool())->setChecked(false);
    if (!m_scroll) {
        m_scroll = std::make_unique<ScrollCapture>(overlay->geometry(), overlay->selection(), overlay->imageScale(),
                                                   m_scrollToolbarItems);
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
