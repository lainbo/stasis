#pragma once

#include <QCoreApplication>
#include <QString>

namespace stasis::platform {

// 不在 QObject 里的代码用它包住界面文字。
inline QString tr(const char *text)
{
    return QCoreApplication::translate("stasis", text);
}

} // namespace stasis::platform
