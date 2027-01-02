#pragma once

#include <QString>

namespace stasis::platform {

// 交给系统保管的密码：macOS 上在钥匙串里，Windows 上在凭据管理器里。name 是用户在那里看到的名字，每个名字只存一个。

// 没有存过，或者用户不让读时为空。
QString savedPassword(const QString &name);
// 存下密码，换掉原来的。返回失败的原因，成功时为空。
QString savePassword(const QString &name, const QString &password);
void removePassword(const QString &name);

} // namespace stasis::platform
