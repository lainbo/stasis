#pragma once

class QString;

namespace stasis::platform {

// 打开系统设置的“隐私与安全性”里的 page，比如 Privacy_Microphone。
void openPrivacyPage(const QString &page);

} // namespace stasis::platform
