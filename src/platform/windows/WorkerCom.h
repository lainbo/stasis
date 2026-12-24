#pragma once

#include <combaseapi.h>

namespace stasis::platform {

// 让没有准备过 COM 的后台线程也能用。
inline void prepareWorkerCom()
{
    [[maybe_unused]] static const HRESULT ready = [] {
        CO_MTA_USAGE_COOKIE cookie;
        return CoIncrementMTAUsage(&cookie);
    }();
}

} // namespace stasis::platform
