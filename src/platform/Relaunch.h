#pragma once

namespace stasis::platform {

// 启动一个新的 Stasis 进程。用来重启，在本进程即将结束时调用。
void launchNewInstance();

} // namespace stasis::platform
