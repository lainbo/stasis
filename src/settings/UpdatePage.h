#pragma once

#include <QWidget>

class QCheckBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTextBrowser;

namespace stasis::update {
class Updater;
}

namespace stasis::settings {

// 设置里的“更新”：检查新版本，显示它的更新说明，下载并安装，选择要不要自动下载和安装。
class UpdatePage : public QWidget {
    Q_OBJECT

public:
    explicit UpdatePage(update::Updater *updater);

private:
    void refresh();
    QString statusText() const;

    update::Updater *m_updater = nullptr;
    QPushButton *m_checkButton = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_updateButton = nullptr;
    // 更新会有什么影响。
    QLabel *m_effect = nullptr;
    QProgressBar *m_progress = nullptr;
    QLabel *m_problem = nullptr;
    QCheckBox *m_downloadOption = nullptr;
    QCheckBox *m_installOption = nullptr;
    // 更新说明连同上面的标题，没有说明时隐藏。
    QWidget *m_notesArea = nullptr;
    QTextBrowser *m_notes = nullptr;
    // m_notes 里正在显示的内容，Markdown 格式。
    QString m_shownNotes;
};

} // namespace stasis::settings
