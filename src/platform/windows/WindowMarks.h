#pragma once

namespace stasis::platform {

// 截图时本程序的窗口里只截取带有这两个属性的：贴图，和设置这类普通窗口。
inline constexpr auto kPinnedProperty = L"StasisPinned";
inline constexpr auto kNormalProperty = L"StasisNormal";

} // namespace stasis::platform
