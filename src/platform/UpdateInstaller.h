#pragma once

#include <QByteArray>
#include <QString>

#include <functional>
#include <memory>

namespace stasis::platform {

// 现在的程序为什么不能换成新版本，可以换时为空。
QString problemWithUpdating();

// 清空放更新文件的文件夹，返回下载的安装包应该保存在哪里。
QString prepareUpdatePackagePath();

// 删除放更新文件的文件夹。Windows 上次更新用过的安装包还在运行时删不掉，下次启动再删。
void removeUpdateFiles();

// 准备中或准备好的新版本。销毁时清理临时文件，之后不再调用回调。
class UpdateInstaller {
public:
    virtual ~UpdateInstaller() = default;
    // 用准备好的新版本替换现在的程序，返回失败的原因，成功时为空。失败时原来的程序保持不变。
    // 准备好以后只能调用一次。成功以后，重新启动才会运行新版本。
    // Windows 不能替换正在运行的程序，重新启动时先运行安装包，由它替换，失败时也由它告诉用户。
    virtual QString install() = 0;
};

// package 是保存在 prepareUpdatePackagePath() 的安装包，从里面取出版本号是 version 的新版本，确认它和现在的程序是用
// 同一张证书签名的。Windows 的安装包没有签名，安装时再确认它的 SHA-256 校验值仍然是 sha256，等待安装时没有被换掉。
// 在后台进行，done 在主线程调用，参数是失败的原因，成功时为空。可以在 done 里销毁返回的对象。同一时间只能有一个。
std::unique_ptr<UpdateInstaller> prepareUpdate(const QString &package, const QString &version, const QByteArray &sha256,
                                               std::function<void(const QString &problem)> done);

} // namespace stasis::platform
