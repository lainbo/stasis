#include "settings/AppearancePage.h"

#include "settings/PageLayout.h"
#include "ui/Appearance.h"

#include <QButtonGroup>
#include <QGridLayout>
#include <QRadioButton>

#include <utility>

namespace stasis::settings {

AppearancePage::AppearancePage()
{
    createHeader(this, tr("外观"), nullptr, tr("选好后马上生效，截图时的工具栏和菜单也一起变。"));
    auto *content = new ScrollingContent;
    layout()->addWidget(content);
    auto *card = new Card(content->widget());
    content->contentLayout()->addWidget(card);
    content->contentLayout()->addStretch();

    auto *schemes = new QButtonGroup(this);
    for (const auto &[scheme, name] : {
             std::pair(Qt::ColorScheme::Unknown, tr("跟随系统")),
             std::pair(Qt::ColorScheme::Light, tr("浅色")),
             std::pair(Qt::ColorScheme::Dark, tr("深色")),
         }) {
        auto *row = new QWidget(card);
        auto *button = new QRadioButton(name, row);
        button->setChecked(scheme == ui::savedColorScheme());
        // macOS 的样式会让布局把按钮四周的空白算在外面，和别的页面相比行太矮。
        button->setAttribute(Qt::WA_LayoutUsesWidgetRect);
        schemes->addButton(button, int(scheme));
        createRowLayout(row)->addWidget(button);
        card->layout()->addWidget(row);
    }
    connect(schemes, &QButtonGroup::idClicked, this, [](int id) { ui::setColorScheme(Qt::ColorScheme(id)); });
}

} // namespace stasis::settings
