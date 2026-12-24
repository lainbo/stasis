#pragma once

#include <QString>

#include <functional>
#include <memory>

class QByteArray;

namespace stasis::platform {

// 现在的程序为什么不能换成新版本，可以换时为空。
QString problemWithUpdating();

// 准备中或准备好的新版本。销毁时清理临时文件，之后不再调用回调。
class UpdateInstaller {
public:
    virtual ~UpdateInstaller() = default;
    // 用准备好的新版本替换现在的程序，返回失败的原因，成功时为空。失败时原来的程序保持不变。
    // 准备好以后只能调用一次。成功以后，重新启动才会运行新版本。
    // Windows 不能替换正在运行的程序，重新启动时先运行安装包，由它替换，失败时也由它告诉用户。
    // 用户正在等着更新时 showsProgress 为 true，安装包显示进度。
    virtual QString install(bool showsProgress) = 0;
};

// 从安装包 package 里取出版本号是 version 的新版本，确认它和现在的程序是用同一张证书签名的。
// Windows 的安装包没有签名，只保存下来。在后台进行，done 在主线程调用，参数是失败的原因，成功时为空。可以在 done
// 里销毁返回的对象。同一时间只能有一个。
std::unique_ptr<UpdateInstaller> prepareUpdate(const QByteArray &package, const QString &version,
                                               std::function<void(const QString &problem)> done);

// 删除上次更新用过的安装包，它还在运行时删不掉，下次启动再删。只有 Windows 版有，在启动时调用。
void removeUsedUpdate();

} // namespace stasis::platform
