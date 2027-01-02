#pragma once

#include <QWidget>

#include <optional>

class QListWidget;
class QListWidgetItem;

namespace stasis {
class CaptureHistory;
class GlobalShortcuts;
class ScreenshotArchive;
} // namespace stasis

namespace stasis::update {
class Updater;
}

namespace stasis::settings {

class BackupPage;
class ShortcutsPage;

// 设置窗口：左边的菜单选一类设置，右边是它的内容。关闭后自动销毁。
class SettingsWindow : public QWidget {
    Q_OBJECT

public:
    // 窗口关闭以前，这些参数都要一直有效。
    SettingsWindow(GlobalShortcuts *globalShortcuts, CaptureHistory &history, ScreenshotArchive &archive,
                   update::Updater *updater);

    // 切换到“快捷键”。
    void showShortcuts();
    // 切换到“更新”。
    void showUpdates();

protected:
    // 换了界面语言，或者恢复了备份时，全部内容按现在的设置重建，窗口的位置、大小和选中的一页不变。
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void createContent();
    // 存着的设置换成了备份里的，马上用上。usesOther 见 BackupPage::restored()。
    void applyRestored(bool usesOther);

    GlobalShortcuts *m_globalShortcuts = nullptr;
    CaptureHistory &m_history;
    ScreenshotArchive &m_archive;
    update::Updater *m_updater = nullptr;
    // 菜单顶上要给标题栏的按钮留多高。
    int m_titleBarHeight = 0;
    QListWidget *m_menu = nullptr;
    // 左边菜单里的“快捷键”和“更新”。
    QListWidgetItem *m_shortcuts = nullptr;
    QListWidgetItem *m_updates = nullptr;
    ShortcutsPage *m_shortcutsPage = nullptr;
    BackupPage *m_backupPage = nullptr;
    // 刚恢复了备份，窗口还没有按新的设置重建时，是 applyRestored() 的 usesOther。
    std::optional<bool> m_restored;
};

} // namespace stasis::settings
