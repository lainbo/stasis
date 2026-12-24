// Windows 版还没有做的功能。用到时说明原因，做好一个就从这里移走一个。

#include "platform/HttpRequest.h"
#include "platform/ImageWriting.h"
#include "platform/UpdateInstaller.h"

#include <QCoreApplication>
#include <QTimer>

namespace stasis::platform {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::platform", text);
}

// 回到事件循环以后报告失败，销毁以后不再报告。
class FailedRequest : public HttpRequest {
public:
    explicit FailedRequest(std::function<void()> report) { QTimer::singleShot(0, &m_context, std::move(report)); }

private:
    QObject m_context;
};

} // namespace

// 保存时的格式里没有列出 AVIF，不会用到。
bool writeAvif(const QImage &, const QString &)
{
    return false;
}

std::unique_ptr<HttpRequest> startHttpRequest(const QUrl &, std::function<void(const HttpResponse &)> done,
                                              std::function<void(qint64)>)
{
    return std::make_unique<FailedRequest>(
        [done = std::move(done)] { done({.status = 0, .body = {}, .error = tr("Windows 版还不能在线更新")}); });
}

QString problemWithUpdating()
{
    return tr("Windows 版还不能在线更新");
}

std::unique_ptr<UpdateInstaller> prepareUpdate(const QByteArray &, const QString &,
                                               std::function<void(const QString &)>)
{
    return nullptr;
}

} // namespace stasis::platform
