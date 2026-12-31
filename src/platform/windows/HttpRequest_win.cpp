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

#include <cstdint>
#include <utility>

namespace stasis::platform {

namespace {

namespace http = winrt::Windows::Web::Http;
namespace streams = winrt::Windows::Storage::Streams;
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

class ClientRequest : public HttpRequest {
public:
    ClientRequest(const QUrl &url, std::function<void(const HttpResponse &)> done,
                  std::function<void(QByteArrayView)> onData)
        : m_transfer(std::make_shared<Transfer>(std::move(done), std::move(onData)))
    {
        // 收到标题就开始读取，内容不全部留在内存里。
        waitFor(m_transfer,
                m_transfer->client.GetAsync(
                    winrt::Windows::Foundation::Uri(url.toString(QUrl::FullyEncoded).toStdWString()),
                    http::HttpCompletionOption::ResponseHeadersRead),
                [](const std::shared_ptr<Transfer> &transfer, const http::HttpResponseMessage &message) {
                    transfer->message = message;
                    transfer->response.status = int(message.StatusCode());
                    waitFor(transfer, message.Content().ReadAsInputStreamAsync(),
                            [](const std::shared_ptr<Transfer> &receiver, const streams::IInputStream &content) {
                                receiver->content = content;
                                readNext(receiver);
                            });
                });
    }

    ~ClientRequest() override
    {
        m_transfer->isCanceled = true;
        m_transfer->operation.Cancel();
    }

private:
    struct Transfer {
        std::function<void(const HttpResponse &)> done;
        std::function<void(QByteArrayView)> onData;
        HttpResponse response;
        http::HttpClient client = createClient();
        http::HttpResponseMessage message{nullptr};
        streams::IInputStream content{nullptr};
        // 正在等待的操作。
        winrt::Windows::Foundation::IAsyncInfo operation{nullptr};
        bool isCanceled = false;
    };

    // operation 完成以后，在主线程把结果交给 next。失败时结束请求，请求已经销毁时不再调用。
    template <typename Operation, typename Next>
    static void waitFor(const std::shared_ptr<Transfer> &transfer, const Operation &operation, Next next)
    {
        transfer->operation = operation;
        const std::weak_ptr<Transfer> receiver = transfer;
        operation.Completed([receiver, next](const Operation &completed, AsyncStatus status) {
            if (status == AsyncStatus::Canceled)
                return;
            QMetaObject::invokeMethod(
                qApp,
                [receiver, next, completed] {
                    const auto alive = receiver.lock();
                    if (!alive)
                        return;
                    try {
                        next(alive, completed.GetResults());
                    } catch (const winrt::hresult_error &error) {
                        alive->response.error = reasonOf(error);
                        alive->done(alive->response);
                    }
                },
                Qt::QueuedConnection);
        });
    }

    // 读取下一部分。处理完才读再下一部分，来不及处理时不会在内存里越积越多。
    static void readNext(const std::shared_ptr<Transfer> &transfer)
    {
        constexpr uint32_t size = 1 << 16;
        waitFor(transfer,
                transfer->content.ReadAsync(streams::Buffer(size), size, streams::InputStreamOptions::Partial),
                [](const std::shared_ptr<Transfer> &receiver, const streams::IBuffer &buffer) {
                    const QByteArrayView data(buffer.data(), qsizetype(buffer.Length()));
                    // 读完了。
                    if (data.isEmpty()) {
                        receiver->done(receiver->response);
                        return;
                    }
                    if (receiver->onData)
                        receiver->onData(data);
                    else
                        receiver->response.body.append(data);
                    // 可能刚刚在 onData 里销毁了请求。
                    if (!receiver->isCanceled)
                        readNext(receiver);
                });
    }

    std::shared_ptr<Transfer> m_transfer;
};

} // namespace

std::unique_ptr<HttpRequest> startHttpRequest(const QUrl &url, std::function<void(const HttpResponse &)> done,
                                              std::function<void(QByteArrayView)> onData)
{
    return std::make_unique<ClientRequest>(url, std::move(done), std::move(onData));
}

} // namespace stasis::platform
