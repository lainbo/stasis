#include "settings/AppearancePage.h"

#include "capture/CaptureToolbar.h"
#include "capture/Shortcuts.h"
#include "capture/ToolbarLayout.h"
#include "settings/ComboBox.h"
#include "settings/PageLayout.h"
#include "settings/Segments.h"
#include "ui/Appearance.h"
#include "ui/Icon.h"
#include "ui/PanelShadow.h"
#include "ui/Style.h"

#include <QAction>
#include <QGridLayout>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace stasis::settings {

namespace {

// 和选项的顺序一样。
constexpr Qt::ColorScheme kSchemes[]{Qt::ColorScheme::Unknown, Qt::ColorScheme::Light, Qt::ColorScheme::Dark};
constexpr ui::PanelTheme kPanelThemes[]{ui::PanelTheme::Island, ui::PanelTheme::Classic};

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

// 照现在的样式画出来的截图工具栏。只给人看，不能操作。
class ToolbarPreview : public QWidget {
public:
    explicit ToolbarPreview(QWidget *parent)
        : QWidget(parent)
    {
        setObjectName(QStringLiteral("toolbarPreview"));
        setContentsMargins(0, kPreviewSpacing, 0, 0);
        setFixedHeight(kPreviewSpacing + kPreviewHeight);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        rebuild();
        ui::onLookChanged(this, [this] { rebuild(); });
    }

protected:
    void resizeEvent(QResizeEvent *) override { place(); }

    void paintEvent(QPaintEvent *) override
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

private:
    // 工具栏的大小在创建时按样式定好，阴影也跟着它，所以换了样式就整个重建。
    void rebuild()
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

    void place()
    {
        m_stage->setGeometry(contentsRect());
        const QSize room = m_stage->size() - m_toolbar->size();
        m_toolbar->move(room.width() / 2, room.height() / 2);
    }

    // 工具栏和它的阴影都在这里面。
    std::unique_ptr<QWidget> m_stage;
    CaptureToolbar *m_toolbar = nullptr;
};

} // namespace

AppearancePage::AppearancePage()
{
    createHeader(this, tr("settings.appearance.title"), nullptr, tr("settings.appearance.hint"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    Card *card = addCard(content->contentLayout());
    content->contentLayout()->addStretch();

    const auto saved = std::ranges::find(kSchemes, ui::savedColorScheme());
    auto *choices = new Segments(
        {tr("settings.appearance.system"), tr("settings.appearance.light"), tr("settings.appearance.dark")},
        int(saved - std::begin(kSchemes)), card);
    connect(choices, &Segments::chosen, this, [](int index) { ui::setColorScheme(kSchemes[index]); });
    addRow(card, tr("settings.appearance.scheme"), nullptr, choices);

    const auto savedTheme = std::ranges::find(kPanelThemes, ui::panelTheme());
    auto *themes = new ComboBox(card);
    themes->setObjectName(QStringLiteral("panelTheme"));
    themes->addItems({tr("settings.appearance.island"), tr("settings.appearance.classic")});
    themes->setCurrentIndex(int(savedTheme - std::begin(kPanelThemes)));
    connect(themes, &QComboBox::activated, this, [](int index) { ui::setPanelTheme(kPanelThemes[index]); });
    QWidget *row = addRow(card, tr("settings.appearance.panelTheme"),
                          createNote(tr("settings.appearance.panelTheme.hint"), card), themes);
    static_cast<QGridLayout *>(row->layout())->addWidget(new ToolbarPreview(row), 2, 0, 1, 2);
}

} // namespace stasis::settings
