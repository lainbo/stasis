#include "settings/AppearancePage.h"

#include "settings/PageLayout.h"
#include "settings/Segments.h"
#include "ui/Appearance.h"

#include <QVBoxLayout>

namespace stasis::settings {

namespace {

// 和选项的顺序一样。
constexpr Qt::ColorScheme kSchemes[]{Qt::ColorScheme::Unknown, Qt::ColorScheme::Light, Qt::ColorScheme::Dark};
constexpr ui::PanelTheme kPanelThemes[]{ui::PanelTheme::Island, ui::PanelTheme::Classic};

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
    auto *themes = new Segments({tr("settings.appearance.island"), tr("settings.appearance.classic")},
                                int(savedTheme - std::begin(kPanelThemes)), card);
    connect(themes, &Segments::chosen, this, [](int index) { ui::setPanelTheme(kPanelThemes[index]); });
    addRow(card, tr("settings.appearance.panelTheme"), createNote(tr("settings.appearance.panelTheme.hint"), card),
           themes);
}

} // namespace stasis::settings
