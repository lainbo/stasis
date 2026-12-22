#include "capture/CaptureSession.h"

#include "capture/CaptureOverlay.h"
#include "capture/ToolState.h"
#include "output/ImageOutput.h"
#include "platform/Windowing.h"

#include <QAction>
#include <QCursor>
#include <QIcon>

#include <algorithm>

namespace stasis {

CaptureSession::CaptureSession(const QList<platform::ScreenFrame> &frames, QObject *parent)
    : QObject(parent)
    , m_tools(new ToolState(this))
{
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

    const QList<QList<QAction *>> toolbarItems{
        {m_tools->action(Tool::Arrow), m_tools->action(Tool::Line)},
        {m_tools->action(Tool::Rectangle), m_tools->action(Tool::Ellipse), m_tools->action(Tool::Spotlight)},
        {m_tools->action(Tool::Text)},
        {m_tools->action(Tool::Highlighter)},
        {m_tools->action(Tool::Mosaic)},
        {},
        {m_cancelAction},
        {m_saveAction},
        {m_copyAction},
    };
    for (const platform::ScreenFrame &frame : frames) {
        auto &overlay = m_overlays.emplace_back(std::make_unique<CaptureOverlay>(frame, toolbarItems, m_tools));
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
    if (it != m_overlays.end())
        (*it)->activateWindow();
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
    m_saveAction->setEnabled(hasSelection);
    m_copyAction->setEnabled(hasSelection);
    m_deleteAction->setEnabled(hasSelection);
}

void CaptureSession::copySelection()
{
    output::copyImage(selectedOverlay()->selectedImage());
    finish();
}

void CaptureSession::saveSelection()
{
    const QImage image = selectedOverlay()->selectedImage();
    // 先收起覆盖窗口，保存对话框才不会被挡住。
    for (const auto &overlay : m_overlays)
        overlay->hide();
    output::saveImageWithDialog(image);
    finish();
}

void CaptureSession::finish()
{
    for (const auto &overlay : m_overlays)
        overlay->hide();
    platform::restorePreviousApp();
    emit finished();
}

} // namespace stasis
