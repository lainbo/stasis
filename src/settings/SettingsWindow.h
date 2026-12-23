#pragma once

#include <QWidget>

class QListWidget;

namespace stasis {
class CaptureHistory;
class GlobalShortcuts;
} // namespace stasis

namespace stasis::update {
class Updater;
}

namespace stasis::settings {

// 设置窗口：左边的菜单选一类设置，右边是它的内容。关闭后自动销毁。
class SettingsWindow : public QWidget {
    Q_OBJECT

public:
    SettingsWindow(GlobalShortcuts *globalShortcuts, CaptureHistory &history, update::Updater *updater);

    // 切换到“更新”。
    void showUpdates();

protected:
    void closeEvent(QCloseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QListWidget *m_menu = nullptr;
};

} // namespace stasis::settings
