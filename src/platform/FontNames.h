#pragma once

#include <QString>

namespace stasis::platform {

// 字体 family 在系统语言下的名字，例如系统语言是简体中文时，Songti SC 是“宋体-简”。
// 没有这种语言的名字时返回原来的名字。
QString localizedFontFamily(const QString &family);

} // namespace stasis::platform
