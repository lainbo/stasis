#pragma once

#include <QWidget>

namespace stasis {
class GlobalShortcuts;
}

namespace stasis::settings {

// 设置窗口：左边的菜单选一类设置，右边是它的内容。关闭后自动销毁。
class SettingsWindow : public QWidget {
    Q_OBJECT

public:
    explicit SettingsWindow(GlobalShortcuts *globalShortcuts);

protected:
    void closeEvent(QCloseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
};

} // namespace stasis::settings
