#include "settings/ToolbarPreview.h"

#include "capture/CaptureToolbar.h"
#include "capture/Shortcuts.h"
#include "capture/ToolbarLayout.h"
#include "ui/Appearance.h"
#include "ui/Icon.h"
#include "ui/PanelShadow.h"
#include "ui/Style.h"

#include <QAction>
#include <QPainter>

#include <algorithm>

namespace stasis::settings {

namespace {

// 预览和上面的说明隔开多远，预览自己有多高。
constexpr int kPreviewSpacing = 8;
constexpr int kPreviewHeight = 84;
// 工具栏后面像是一张壁纸，浅色和深色的工具栏放在上面都看得清。
constexpr QColor kWallpaperStart(126, 156, 204);
constexpr QColor kWallpaperEnd(168, 142, 204);

// 预览里的按钮：工具栏上每一种样子的按钮都有，又放得进设置窗口。
QStringList previewButtons()
{
    const auto tool = [](Tool tool) { return toolCommand(toolSpec(tool)).settingsKey; };
    return {tool(Tool::Arrow),  tool(Tool::Rectangle),    tool(Tool::Text),          tool(Tool::Pen),
            tool(Tool::Mosaic), kToolbarSeparator,        undoButton().id,           redoButton().id,
            kToolbarSeparator,  pinCommand().settingsKey, saveCommand().settingsKey, copyCommand().settingsKey};
}

} // namespace

ToolbarPreview::ToolbarPreview(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("toolbarPreview"));
    setContentsMargins(0, kPreviewSpacing, 0, 0);
    setFixedHeight(kPreviewSpacing + kPreviewHeight);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    rebuild();
    ui::onLookChanged(this, [this] { rebuild(); });
}

void ToolbarPreview::resizeEvent(QResizeEvent *)
{
    place();
}

void ToolbarPreview::paintEvent(QPaintEvent *)
{
    const QRectF area = contentsRect();
    QLinearGradient wallpaper(area.topLeft(), area.bottomRight());
    wallpaper.setColorAt(0, kWallpaperStart);
    wallpaper.setColorAt(1, kWallpaperEnd);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(wallpaper);
    painter.drawRoundedRect(area, ui::kWindowControlRadius, ui::kWindowControlRadius);
}

void ToolbarPreview::rebuild()
{
    m_stage = std::make_unique<QWidget>(this);
    const QList<ToolbarButton> all = toolbarButtons();
    QList<QList<QAction *>> items;
    for (const QString &id : previewButtons()) {
        if (id == kToolbarSeparator) {
            items.append(QList<QAction *>{});
            continue;
        }
        const ToolbarButton &button = *std::ranges::find(all, id, &ToolbarButton::id);
        auto *action = new QAction(ui::createIcon(button.icon), button.name, m_stage.get());
        action->setProperty("primary", id == copyCommand().settingsKey);
        // 第一个工具画成选中的样子。
        action->setCheckable(items.isEmpty());
        action->setChecked(items.isEmpty());
        items.append(button.hasMenu ? QList{action, action} : QList{action});
    }
    m_toolbar = new CaptureToolbar(items, m_stage.get());
    ui::addPanelShadow(m_toolbar);
    place();
    m_stage->show();
}

void ToolbarPreview::place()
{
    m_stage->setGeometry(contentsRect());
    const QSize room = m_stage->size() - m_toolbar->size();
    m_toolbar->move(room.width() / 2, room.height() / 2);
}

} // namespace stasis::settings
