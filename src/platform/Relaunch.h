#pragma once

namespace stasis::platform {

// 启动一个新的 Stasis 进程。用来重启，在本进程即将结束时调用。
void launchNewInstance();

// 没有别的 Stasis 在运行时返回 true，之后再启动的会得到 false。只有 Windows 版有，macOS 自己保证同一个程序只运行一份。
bool claimSingleInstance();

} // namespace stasis::platform
