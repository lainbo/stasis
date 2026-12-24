#pragma once

#include <QString>

namespace stasis::platform {

// 退出以后要安装的更新。
struct PendingUpdate {
    // 安装包的位置，不更新时为空。
    QString package;
    // 安装时显示进度。
    bool showsProgress = false;
};

inline PendingUpdate pendingUpdate;

} // namespace stasis::platform
