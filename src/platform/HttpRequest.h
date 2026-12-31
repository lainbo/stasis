#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QString>

#include <functional>
#include <memory>

class QUrl;

namespace stasis::platform {

struct HttpResponse {
    // HTTP 状态码，没有连上服务器时为 0。
    int status = 0;
    QByteArray body;
    // 没有连上服务器，或者中途断开的原因。收到完整的回答时为空，不管状态码是多少。
    QString error;
};

// 正在进行的请求，销毁时停止，之后不再调用回调。
class HttpRequest {
public:
    virtual ~HttpRequest() = default;
};

// 读取 url 的内容，使用系统的代理设置，跟随重定向。结束时调用 done。内容很多时传入 onData，每收到一部分就交给它，
// 不留在内存里，HttpResponse 的 body 为空。两个回调都在主线程调用，可以在里面销毁返回的对象。
std::unique_ptr<HttpRequest> startHttpRequest(const QUrl &url, std::function<void(const HttpResponse &)> done,
                                              std::function<void(QByteArrayView)> onData = {});

} // namespace stasis::platform
