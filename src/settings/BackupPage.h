#pragma once

#include "config/BackupServer.h"

#include <QWidget>

#include <memory>
#include <optional>

class QAction;
class QLabel;
class QLineEdit;
class QPushButton;

namespace stasis::settings {

class Card;

// 设置里的“备份”：把设置导出成文件，或者存到用户自己的 WebDAV 服务器，再恢复回来。
class BackupPage : public QWidget {
    Q_OBJECT

public:
    BackupPage();

    // 说明已经换成了备份里的设置。usesOther 见 restored()。
    void showRestored(bool usesOther);

signals:
    // 存着的设置已经换成备份里的，界面还没有变。备份里没有这个系统的快捷键、沿用了另一个系统的时，usesOther 是 true。
    void restored(bool usesOther);

protected:
    // 第一次显示时才连接服务器。
    void showEvent(QShowEvent *event) override;

private:
    void exportFile();
    void importFile();
    // 问用户要不要换成备份 content 里的设置。
    void offer(const QByteArray &content);

    // 在 card 里加上填写帐户的几行。
    void addLogin(Card *card);
    // 在 card 里加上已经连接的服务器和备份的按钮。
    void addAccount(Card *card);
    // 用填写的帐户连接。
    void connectServer();
    void disconnectServer();
    // 用 account 打开服务器上的文件夹，onOpened 收到里面的备份是什么时候存的。
    void openServer(config::BackupServer::Account account,
                    std::function<void(const std::optional<QDateTime> &time)> onOpened);
    void upload();
    // 上传现在的设置，换掉服务器上的备份 previous。服务器上没有时 previous 是空的。
    void replace(const QJsonObject &previous);
    void download();
    // 连接以后显示服务器，没有连接时显示要填写的帐户。
    void showServer(bool isConnected);
    // 服务器上的备份是 time 存的，没有备份时不能恢复。
    void showBackup(const std::optional<QDateTime> &time);
    // 开始等服务器回答，这期间不能再做别的。doing 说明正在做什么。
    void begin(const QString &doing);
    // 做完了。done 说明结果，problem 是出了什么问题，没有时为空。
    void finish(const QString &done, const QString &problem = {});

    QLabel *m_restored = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_problem = nullptr;
    // 和服务器有关的全部内容，等服务器回答时不能点。
    QWidget *m_serverArea = nullptr;
    Card *m_login = nullptr;
    QLineEdit *m_address = nullptr;
    QLineEdit *m_user = nullptr;
    QLineEdit *m_password = nullptr;
    // 密码框里的眼睛，选中时看得到密码。
    QAction *m_showsPassword = nullptr;
    Card *m_account = nullptr;
    QLabel *m_folder = nullptr;
    QLabel *m_time = nullptr;
    QPushButton *m_restoreButton = nullptr;
    // 没有连接过时为空。
    std::unique_ptr<config::BackupServer> m_server;
};

} // namespace stasis::settings
