#include "platform/windows/KeyCodes.h"

namespace stasis::platform {

const QHash<Qt::Key, UINT> &keyCodes()
{
    static const QHash<Qt::Key, UINT> codes = [] {
        QHash<Qt::Key, UINT> all{
            {Qt::Key_Tab, VK_TAB},       {Qt::Key_Return, VK_RETURN}, {Qt::Key_Backspace, VK_BACK},
            {Qt::Key_Delete, VK_DELETE}, {Qt::Key_Insert, VK_INSERT}, {Qt::Key_Print, VK_SNAPSHOT},
            {Qt::Key_Left, VK_LEFT},     {Qt::Key_Right, VK_RIGHT},   {Qt::Key_Up, VK_UP},
            {Qt::Key_Down, VK_DOWN},     {Qt::Key_Home, VK_HOME},     {Qt::Key_End, VK_END},
            {Qt::Key_PageUp, VK_PRIOR},  {Qt::Key_PageDown, VK_NEXT},
        };
        for (int i = 0; i < 24; ++i)
            all.insert(Qt::Key(Qt::Key_F1 + i), UINT(VK_F1 + i));
        return all;
    }();
    return codes;
}

} // namespace stasis::platform
