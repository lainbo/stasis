#pragma once

#include <functional>
#include <memory>

namespace stasis::platform {

// 正在进行的监听，销毁时停止，之后不再调用回调。
class ScreenRefreshWatcher {
public:
    virtual ~ScreenRefreshWatcher() = default;
};

// 屏幕每刷新一次，在主线程调用一次 onRefresh，参数是两次刷新相隔多少毫秒，往上取整。
// 几块屏幕的刷新率不同时按最高的。主线程忙的时候跳过中间的，不会攒下来连着调用。可以在回调里销毁返回的对象。
std::unique_ptr<ScreenRefreshWatcher> watchScreenRefresh(std::function<void(int)> onRefresh);

} // namespace stasis::platform
