// Windows 版还没有做的功能，做好一个就从这里移走一个。

#include "platform/ImageWriting.h"

namespace stasis::platform {

// 保存时的格式里没有列出 AVIF，不会用到。
bool writeAvif(const QImage &, const QString &)
{
    return false;
}

} // namespace stasis::platform
