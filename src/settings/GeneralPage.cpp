#include "settings/GeneralPage.h"

#include "platform/LoginItem.h"
#include "settings/PageLayout.h"
#include "ui/Alerts.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QGuiApplication>

namespace stasis::settings {

namespace {

QString startupHint()
{
#ifdef Q_OS_MACOS
    return GeneralPage::tr("自动启动时不弹出窗口，只在菜单栏里显示图标。");
#else
    return GeneralPage::tr("自动启动时不弹出窗口，只在任务栏右边显示图标。");
#endif
}

// 自动启动在系统设置里关掉以后，怎样重新打开。
QString deniedHint()
{
#ifdef Q_OS_MACOS
    return GeneralPage::tr(
        "Stasis 的自动启动在系统设置里关掉了。点“打开系统设置”，在“登录项与扩展”里打开 Stasis 的开关。");
#else
    return GeneralPage::tr("Stasis 的自动启动在系统设置里关掉了。点“打开系统设置”，在“启动”里打开 Stasis 的开关。");
#endif
}

} // namespace

GeneralPage::GeneralPage()
{
    createHeader(this, tr("通用"), nullptr, startupHint());
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    auto *card = new Card(content->widget());
    content->contentLayout()->addWidget(card);
    content->contentLayout()->addStretch();

    auto *row = new QWidget(card);
    auto *button = new QCheckBox(tr("开机时自动启动"), row);
    // 和“外观”里的一样，布局不把按钮四周的空白算在外面。
    button->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    createRowLayout(row)->addWidget(button);
    card->layout()->addWidget(row);

    const auto refresh = [button] { button->setChecked(platform::loginItem() == platform::LoginItem::On); };
    refresh();
    // 用户可能刚在系统设置里改过。
    connect(qApp, &QGuiApplication::applicationStateChanged, button, refresh);
    connect(button, &QCheckBox::clicked, this, [refresh](bool on) {
        const QString problem = platform::setLoginItem(on);
        refresh();
        if (platform::loginItem() == platform::LoginItem::Denied) {
            if (ui::confirm(tr("要在系统设置里允许"), deniedHint(), tr("打开系统设置")))
                platform::openLoginItemSettings();
        } else if (!problem.isEmpty()) {
            ui::showWarning(tr("没能更改自动启动"), problem);
        }
    });
}

} // namespace stasis::settings
