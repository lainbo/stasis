#include "config/BackupServer.h"

#include "config/Backup.h"
#include "config/Setting.h"
#include "platform/HttpRequest.h"
#include "platform/Password.h"

#include <QXmlStreamReader>

#include <utility>

namespace stasis::config {

namespace {

const Setting<QString> kAddress("backup/address", {.staysHere = true});
const Setting<QString> kUser("backup/user", {.staysHere = true});
// 密码在系统里的名字。
constexpr QLatin1StringView kPasswordName("stasis-webdav");

constexpr QLatin1StringView kDavNamespace("DAV:");

bool isSuccess(int status)
{
    return status >= 200 && status < 300;
}

// 服务器列出的文件里，备份是什么时候存的。没有备份时没有值，服务器没有写时间时是无效的时间。
std::optional<QDateTime> backupTimeIn(const QByteArray &listing)
{
    QXmlStreamReader xml(listing);
    bool isBackup = false;
    std::optional<QDateTime> time;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement() || xml.namespaceUri() != kDavNamespace)
            continue;
        // 每个文件先写地址，再写其他的。地址有的服务器写完整的网址，有的只写路径。
        if (xml.name() == QLatin1StringView("href")) {
            isBackup = QUrl(xml.readElementText()).fileName() == kBackupName;
            if (isBackup)
                time = QDateTime();
        } else if (isBackup && xml.name() == QLatin1StringView("getlastmodified")) {
            // HTTP 里的时间都以 GMT 结尾，Qt 只认识数字写的时区。
            time = QDateTime::fromString(
                       xml.readElementText().replace(QLatin1StringView("GMT"), QLatin1StringView("+0000")),
                       Qt::RFC2822Date)
                       .toLocalTime();
        }
    }
    return time;
}

} // namespace

std::optional<QUrl> BackupServer::addressFrom(const QString &text)
{
    const QString trimmed = text.trimmed();
    QUrl url(trimmed.contains(QLatin1StringView("://")) ? trimmed : QStringLiteral("https://") + trimmed);
    if ((url.scheme() != QLatin1StringView("https") && url.scheme() != QLatin1StringView("http"))
        || url.host().isEmpty())
        return std::nullopt;
    // 地址会显示出来，里面不能有密码。
    return url.adjusted(QUrl::RemoveUserInfo | QUrl::RemoveQuery | QUrl::RemoveFragment);
}

std::optional<BackupServer::Account> BackupServer::savedAccount()
{
    const std::optional<QString> address = kAddress.saved();
    if (!address)
        return std::nullopt;
    return Account{
        .address = QUrl(*address),
        .user = kUser.saved().value_or(QString()),
        .password = platform::savedPassword(kPasswordName),
    };
}

QString BackupServer::saveAccount(const Account &account)
{
    if (const QString reason = platform::savePassword(kPasswordName, account.password); !reason.isEmpty())
        return tr("settings.backup.server.notSaved").arg(reason);
    kAddress.save(account.address.toString());
    kUser.save(account.user);
    return {};
}

void BackupServer::forgetAccount()
{
    kAddress.remove();
    kUser.remove();
    platform::removePassword(kPasswordName);
}

BackupServer::BackupServer(Account account, std::function<void(const QString &)> onProblem)
    : m_account(std::move(account))
    , m_onProblem(std::move(onProblem))
{
}

BackupServer::~BackupServer() = default;

QUrl BackupServer::folder() const
{
    QUrl url = m_account.address;
    QString path = url.path();
    if (!path.endsWith(u'/'))
        path += u'/';
    url.setPath(path + QStringLiteral("Stasis/"));
    return url;
}

void BackupServer::send(platform::HttpCall call, std::function<void(const platform::HttpResponse &)> onAnswer)
{
    call.user = m_account.user;
    call.password = m_account.password;
    m_request = platform::startHttpRequest(
        call, [this, onAnswer = std::move(onAnswer)](const platform::HttpResponse &response) {
            if (!response.error.isEmpty())
                m_onProblem(tr("settings.backup.server.offline").arg(response.error));
            else if (response.status == 401)
                m_onProblem(tr("settings.backup.server.denied"));
            else
                onAnswer(response);
        });
}

void BackupServer::open(std::function<void(const std::optional<QDateTime> &)> onOpened)
{
    send({.url = folder(), .method = "PROPFIND", .depth = "1"},
         [this, onOpened = std::move(onOpened)](const platform::HttpResponse &response) {
             if (response.status == 207) {
                 onOpened(backupTimeIn(response.body));
                 return;
             }
             const auto explain = [this](int status) {
                 m_onProblem(tr("settings.backup.server.wrongAddress").arg(status));
             };
             if (response.status != 404) {
                 explain(response.status);
                 return;
             }
             send({.url = folder(), .method = "MKCOL"}, [onOpened, explain](const platform::HttpResponse &created) {
                 if (isSuccess(created.status))
                     onOpened(std::nullopt);
                 else
                     explain(created.status);
             });
         });
}

void BackupServer::upload(const QByteArray &content, std::function<void()> onUploaded)
{
    send({.url = folder().resolved(QUrl(kBackupName)), .method = "PUT", .body = content},
         [this, onUploaded = std::move(onUploaded)](const platform::HttpResponse &response) {
             if (isSuccess(response.status))
                 onUploaded();
             else
                 m_onProblem(tr("settings.backup.server.uploadFailed").arg(response.status));
         });
}

void BackupServer::download(std::function<void(const QByteArray &)> onDownloaded)
{
    send({.url = folder().resolved(QUrl(kBackupName))},
         [this, onDownloaded = std::move(onDownloaded)](const platform::HttpResponse &response) {
             if (isSuccess(response.status))
                 onDownloaded(response.body);
             else
                 m_onProblem(tr("settings.backup.server.downloadFailed").arg(response.status));
         });
}

} // namespace stasis::config
