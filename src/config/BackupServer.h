#pragma once

#include <QCoreApplication>
#include <QDateTime>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>
#include <optional>

namespace stasis::platform {
class HttpRequest;
struct HttpCall;
struct HttpResponse;
} // namespace stasis::platform

namespace stasis::config {

// 用户自己的 WebDAV 服务器。备份放在用户给的地址下面的 Stasis 文件夹里，不会和用户的文件混在一起，只有一份。
// 同一时间只做一件事，开始下一件时上一件停下来，不再回答。
class BackupServer {
    Q_DECLARE_TR_FUNCTIONS(BackupServer)

public:
    struct Account {
        QUrl address;
        QString user;
        QString password;
    };

    // 用户输入的地址，没有写 https:// 时补上。不是网址时没有值。
    static std::optional<QUrl> addressFrom(const QString &text);

    // 连接时存下来的帐户，没有连接时没有值。密码交给系统保管。
    static std::optional<Account> savedAccount();
    // 返回没能保存的原因，成功时为空。
    static QString saveAccount(const Account &account);
    static void forgetAccount();

    // 出错时调用 onProblem，参数是给用户看的原因。
    BackupServer(Account account, std::function<void(const QString &problem)> onProblem);
    ~BackupServer();

    const Account &account() const { return m_account; }
    // 放备份的文件夹。
    QUrl folder() const;

    // 打开放备份的文件夹，没有时新建。onOpened 收到里面的备份是什么时候存的，没有备份时没有值，
    // 服务器没有写时间时是无效的时间。
    void open(std::function<void(const std::optional<QDateTime> &time)> onOpened);
    // 存下 content，换掉原来的备份。
    void upload(const QByteArray &content, std::function<void()> onUploaded);
    void download(std::function<void(const QByteArray &content)> onDownloaded);

private:
    // 服务器回答以后调用 onAnswer。连不上或者不让登录时调用 m_onProblem。
    void send(platform::HttpCall call, std::function<void(const platform::HttpResponse &)> onAnswer);

    Account m_account;
    std::function<void(const QString &)> m_onProblem;
    std::unique_ptr<platform::HttpRequest> m_request;
};

} // namespace stasis::config
