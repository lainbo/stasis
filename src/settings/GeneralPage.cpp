#include "settings/GeneralPage.h"

#include "platform/LoginItem.h"
#include "settings/ComboBox.h"
#include "settings/PageLayout.h"
#include "settings/Segments.h"
#include "settings/ToolbarPreview.h"
#include "ui/Alerts.h"
#include "ui/Appearance.h"
#include "ui/Language.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace stasis::settings {

namespace {

// 和选项的顺序一样。
constexpr Qt::ColorScheme kSchemes[]{Qt::ColorScheme::Unknown, Qt::ColorScheme::Light, Qt::ColorScheme::Dark};
constexpr ui::PanelTheme kPanelThemes[]{ui::PanelTheme::Island, ui::PanelTheme::Classic};

QString startupHint()
{
#ifdef Q_OS_MACOS
    return GeneralPage::tr("settings.general.launchAtLogin.macos");
#else
    return GeneralPage::tr("settings.general.launchAtLogin.windows");
#endif
}

// 自动启动在系统设置里关掉以后，怎样重新打开。
QString deniedHint()
{
#ifdef Q_OS_MACOS
    return GeneralPage::tr("settings.general.launchDenied.macos");
#else
    return GeneralPage::tr("settings.general.launchDenied.windows");
#endif
}

} // namespace

GeneralPage::GeneralPage()
{
    createHeader(this, tr("settings.general.title"), nullptr);
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    addStartup(addCard(content->contentLayout()));
    addGroup(content->contentLayout(), tr("settings.appearance.title"), tr("settings.appearance.hint"));
    addAppearance(addCard(content->contentLayout()));
    content->contentLayout()->addStretch();
}

void GeneralPage::addStartup(Card *card)
{
    auto *language = new ComboBox(card);
    language->setObjectName(QStringLiteral("language"));
    language->addItem(tr("settings.general.language.system"));
    for (const ui::Language &each : ui::languages())
        language->addItem(each.name, each.tag);
    language->setCurrentIndex(std::max(language->findData(ui::savedLanguage()), 0));
    connect(language, &QComboBox::activated, this, [language] { ui::setLanguage(language->currentData().toString()); });
    addRow(card, tr("settings.general.language"), nullptr, language);

    QCheckBox *button = addOption(card, tr("settings.general.launchAtLogin"), startupHint());

    const auto refresh = [button] {
        // 只是显示现在的状态，不算用户切换。
        const QSignalBlocker blocker(button);
        button->setChecked(platform::loginItem() == platform::LoginItem::On);
    };
    refresh();
    // 用户可能刚在系统设置里改过。
    connect(qApp, &QGuiApplication::applicationStateChanged, button, refresh);
    // 旁白切换它时没有 clicked()。
    connect(button, &QCheckBox::toggled, this, [refresh](bool on) {
        const QString problem = platform::setLoginItem(on);
        refresh();
        if (platform::loginItem() == platform::LoginItem::Denied) {
            if (ui::confirm(tr("settings.general.launchDenied"), deniedHint(), tr("alert.openSystemSettings")))
                platform::openLoginItemSettings();
        } else if (!problem.isEmpty()) {
            ui::showWarning(tr("settings.general.launchFailed"), problem);
        }
    });
}

void GeneralPage::addAppearance(Card *card)
{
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
