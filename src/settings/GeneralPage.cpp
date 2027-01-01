#include "settings/GeneralPage.h"

#include "platform/LoginItem.h"
#include "settings/ComboBox.h"
#include "settings/PageLayout.h"
#include "ui/Alerts.h"
#include "ui/Language.h"

#include <QCheckBox>
#include <QGuiApplication>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>

namespace stasis::settings {

namespace {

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
    Card *card = addCard(content->contentLayout());
    content->contentLayout()->addStretch();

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

} // namespace stasis::settings
