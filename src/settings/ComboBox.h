#pragma once

#include <QComboBox>

class QMenu;

namespace stasis::settings {

// 设置里的下拉框。展开的列表是一块和截图界面的菜单一样的面板，在下拉框的下面，现在选着的一项是勾选的。
class ComboBox : public QComboBox {
public:
    explicit ComboBox(QWidget *parent);

    void showPopup() override;

private:
    QMenu *m_list;
};

} // namespace stasis::settings
