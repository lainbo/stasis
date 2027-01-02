#include "settings/ComboBox.h"

#include "ui/Panel.h"

#include <QMenu>

namespace stasis::settings {

namespace {

// 列表和下拉框隔开这么远。
constexpr int kListGap = 4;

} // namespace

ComboBox::ComboBox(QWidget *parent)
    : QComboBox(parent)
    , m_list(new QMenu(this))
{
    setCursor(Qt::PointingHandCursor);
    m_list->setCursor(Qt::PointingHandCursor);
    ui::applyPanelMenuStyle(m_list, false);
    // 列表展开时点下拉框是收起，这一下不再交给下拉框，不然会马上又展开。
    m_list->setNoReplayFor(this);
}

void ComboBox::showPopup()
{
    m_list->clear();
    for (int i = 0; i < count(); ++i) {
        QAction *item = m_list->addAction(itemText(i));
        item->setCheckable(true);
        item->setChecked(i == currentIndex());
        connect(item, &QAction::triggered, this, [this, i] {
            setCurrentIndex(i);
            emit activated(i);
        });
    }
    m_list->setMinimumWidth(width());
    // 用键盘时从现在选着的一项开始移动。
    m_list->setActiveAction(m_list->actions().at(currentIndex()));
    m_list->popup(mapToGlobal(QPoint(0, height() + kListGap)));
}

} // namespace stasis::settings
