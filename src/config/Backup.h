#pragma once

#include <QByteArray>
#include <QJsonObject>

#include <optional>

namespace stasis::config {

// 备份的文件名。服务器上只有一份，每次都换掉它。
inline constexpr QLatin1StringView kBackupName("stasis-settings.json");

// 用户改过的全部设置，写成备份文件的内容。没有改过的不写，以后改了默认值，恢复时用新的。
// previous 是要换掉的备份，里面别的系统自己的设置原样留下来。
QByteArray exportedSettings(const QJsonObject &previous = {});
// 读出备份文件，content 不是 Stasis 的备份时没有值。
std::optional<QJsonObject> readBackup(const QByteArray &content);
// 换成 backup 里的设置。里面没有的、这个版本或这台电脑不能用的，回到默认值。
// 返回 true 时，里面还没有这个系统自己的设置，能用的沿用了另一个系统的，其余的没有变。
bool restoreSettings(const QJsonObject &backup);

} // namespace stasis::config
