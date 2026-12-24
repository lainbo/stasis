#include "platform/HttpRequest.h"

#include "platform/windows/WinRtError.h"

#include <QCoreApplication>
#include <QUrl>

#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.Web.Http.Filters.h>
#include <winrt/Windows.Web.Http.Headers.h>
#include <winrt/Windows.Web.Http.h>

#include <utility>

namespace stasis::platform {

namespace {

namespace http = winrt::Windows::Web::Http;
using winrt::Windows::Foundation::AsyncStatus;

http::HttpClient createClient()
{
    http::Filters::HttpBaseProtocolFilter filter;
    // 不弹出要求登录的窗口。
    filter.AllowUI(false);
    filter.CacheControl().ReadBehavior(http::Filters::HttpCacheReadBehavior::NoCache);
    filter.CacheControl().WriteBehavior(http::Filters::HttpCacheWriteBehavior::NoCache);
    http::HttpClient client(filter);
    // GitHub 不回答没有写明程序名字的请求。
    client.DefaultRequestHeaders().UserAgent().Append(
        http::Headers::HttpProductInfoHeaderValue(L"Stasis", QCoreApplication::applicationVersion().toStdWString()));
    return client;
}

HttpResponse readResponse(const http::HttpResponseMessage &message)
{
    // 内容已经收完了，不用等。
    const auto body = message.Content().ReadAsBufferAsync().get();
    return {.status = int(message.StatusCode()),
            .body = QByteArray(reinterpret_cast<const char *>(body.data()), qsizetype(body.Length())),
            .error = {}};
}

class ClientRequest : public HttpRequest {
public:
    ClientRequest(const QUrl &url, std::function<void(const HttpResponse &)> done,
                  std::function<void(qint64)> onProgress)
        : m_callbacks(std::make_shared<Callbacks>(std::move(done), std::move(onProgress)))
        , m_operation(
              createClient().GetAsync(winrt::Windows::Foundation::Uri(url.toString(QUrl::FullyEncoded).toStdWString())))
    {
        const std::weak_ptr<Callbacks> callbacks = m_callbacks;
        if (m_callbacks->onProgress) {
            m_operation.Progress([callbacks](const auto &, const http::HttpProgress &progress) {
                report(callbacks,
                       [received = qint64(progress.BytesReceived)](const Callbacks &to) { to.onProgress(received); });
            });
        }
        m_operation.Completed([callbacks](const auto &operation, AsyncStatus status) {
            if (status == AsyncStatus::Canceled)
                return;
            HttpResponse response;
            try {
                response = readResponse(operation.GetResults());
            } catch (const winrt::hresult_error &error) {
                response.error = reasonOf(error);
            }
            report(callbacks, [response](const Callbacks &to) { to.done(response); });
        });
    }

    ~ClientRequest() override { m_operation.Cancel(); }

private:
    struct Callbacks {
        std::function<void(const HttpResponse &)> done;
        std::function<void(qint64)> onProgress;
    };

    // 在主线程调用 call，请求已经销毁时不调用。
    template <typename Call> static void report(const std::weak_ptr<Callbacks> &callbacks, Call call)
    {
        QMetaObject::invokeMethod(
            qApp,
            [callbacks, call] {
                if (const auto alive = callbacks.lock())
                    call(*alive);
            },
            Qt::QueuedConnection);
    }

    std::shared_ptr<Callbacks> m_callbacks;
    winrt::Windows::Foundation::IAsyncOperationWithProgress<http::HttpResponseMessage, http::HttpProgress> m_operation;
};

} // namespace

std::unique_ptr<HttpRequest> startHttpRequest(const QUrl &url, std::function<void(const HttpResponse &)> done,
                                              std::function<void(qint64)> onProgress)
{
    return std::make_unique<ClientRequest>(url, std::move(done), std::move(onProgress));
}

} // namespace stasis::platform
