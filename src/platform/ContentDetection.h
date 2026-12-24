#pragma once

#include <QList>
#include <QString>

namespace stasis::platform {

// 一段文字里从第 from 个字符开始的 length 个字符。
struct TextRange {
    qsizetype from;
    qsizetype length;
};

// 找出 text 里的电话号码和地址。可以在任何线程调用。
// 不找人名，因为 macOS 的接口会把“高亮”“Redo”这样的普通词当成人名。
QList<TextRange> findContacts(const QString &text);

} // namespace stasis::platform
