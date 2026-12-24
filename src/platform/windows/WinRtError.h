#pragma once

#include <QString>

#include <winrt/base.h>

namespace stasis::platform {

// 系统给出的原因。
inline QString reasonOf(const winrt::hresult_error &error)
{
    return QString::fromWCharArray(error.message().c_str());
}

} // namespace stasis::platform
