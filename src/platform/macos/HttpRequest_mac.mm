#include "platform/HttpRequest.h"

#include <QUrl>

#import <Foundation/Foundation.h>

#include <utility>

using stasis::platform::HttpResponse;

// 所有方法都在主线程调用。
@interface StasisHttpRequest : NSObject <NSURLSessionDataDelegate>
- (instancetype)initWithDone:(std::function<void(const HttpResponse &)>)done
                      onData:(std::function<void(QByteArrayView)>)onData;
- (void)start:(NSURL *)url;
- (void)cancel;
@end

@implementation StasisHttpRequest {
    std::function<void(const HttpResponse &)> _done;
    std::function<void(QByteArrayView)> _onData;
    NSURLSession *_session;
    HttpResponse _response;
    BOOL _isCanceled;
}

- (instancetype)initWithDone:(std::function<void(const HttpResponse &)>)done
                      onData:(std::function<void(QByteArrayView)>)onData
{
    self = [super init];
    _done = std::move(done);
    _onData = std::move(onData);
    return self;
}

- (void)start:(NSURL *)url
{
    // 不在磁盘上留下缓存。代理默认用系统设置里的。
    _session = [NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.ephemeralSessionConfiguration
                                             delegate:self
                                        delegateQueue:NSOperationQueue.mainQueue];
    [[_session dataTaskWithURL:url] resume];
}

- (void)cancel
{
    _isCanceled = YES;
    [_session invalidateAndCancel];
}

- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)task didReceiveData:(NSData *)data
{
    if (_isCanceled)
        return;
    const QByteArrayView part(static_cast<const char *>(data.bytes), qsizetype(data.length));
    if (_onData)
        _onData(part);
    else
        _response.body.append(part);
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error
{
    // session 一直持有它的 delegate，直到作废。
    [session finishTasksAndInvalidate];
    if (_isCanceled)
        return;
    _response.status = int(static_cast<NSHTTPURLResponse *>(task.response).statusCode);
    _response.error = QString::fromNSString(error.localizedDescription);
    // 调用时可能销毁请求，不能再用成员。
    const auto done = std::move(_done);
    const HttpResponse response = std::move(_response);
    done(response);
}

@end

namespace stasis::platform {

namespace {

class SessionRequest : public HttpRequest {
public:
    explicit SessionRequest(StasisHttpRequest *request)
        : m_request(request)
    {
    }

    ~SessionRequest() override { [m_request cancel]; }

private:
    StasisHttpRequest *m_request;
};

} // namespace

std::unique_ptr<HttpRequest> startHttpRequest(const QUrl &url, std::function<void(const HttpResponse &)> done,
                                              std::function<void(QByteArrayView)> onData)
{
    StasisHttpRequest *request = [[StasisHttpRequest alloc] initWithDone:std::move(done) onData:std::move(onData)];
    [request start:url.toNSURL()];
    return std::make_unique<SessionRequest>(request);
}

} // namespace stasis::platform
