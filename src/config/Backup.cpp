#include "config/Backup.h"

#include "config/Setting.h"

#include <QJsonDocument>
#include <QSysInfo>

namespace stasis::config {

namespace {

// 文件里的两项：几个系统共用的设置，和每个系统自己的设置。后一项用系统的名字（QSysInfo::productType()）查，
// 有这个系统的一组就表示它备份过，组里没有的设置是默认的。
// 不写版本号：能恢复哪些由现在的版本决定，和备份是哪个版本存的无关。
constexpr QLatin1StringView kShared("stasisSettings");
constexpr QLatin1StringView kSystems("systemSettings");
#ifdef Q_OS_MACOS
constexpr QLatin1StringView kOtherSystem("windows");
#else
constexpr QLatin1StringView kOtherSystem("macos");
#endif

// 类型不对的值在 JSON 里换成 type 再换回来就不一样了。
std::optional<QVariant> valueOf(const QJsonValue &json, QMetaType type)
{
    QVariant value = json.toVariant();
    return value.convert(type) && QJsonValue::fromVariant(value) == json ? std::optional(value) : std::nullopt;
}

} // namespace

QByteArray exportedSettings(const QJsonObject &previous)
{
    QJsonObject shared;
    QJsonObject own;
    for (const Entry &entry : entries()) {
        for (const QString &key : entry.keys()) {
            if (std::optional<QVariant> value = read(key)) {
                // Windows 的注册表把是和否存成文字。
                value->convert(entry.type);
                (entry.isPerSystem ? own : shared)[key] = QJsonValue::fromVariant(*value);
            }
        }
    }
    QJsonObject systems = previous[kSystems].toObject();
    systems[QSysInfo::productType()] = own;
    return QJsonDocument(QJsonObject{{kShared, shared}, {kSystems, systems}}).toJson();
}

std::optional<QJsonObject> readBackup(const QByteArray &content)
{
    const QJsonObject backup = QJsonDocument::fromJson(content).object();
    return backup[kShared].isObject() ? std::optional(backup) : std::nullopt;
}

bool restoreSettings(const QJsonObject &backup)
{
    const QJsonObject systems = backup[kSystems].toObject();
    const QJsonValue own = systems[QSysInfo::productType()];
    const QJsonValue other = systems[kOtherSystem];
    const bool usesOther = !own.isObject() && other.isObject();
    for (const Entry &entry : entries()) {
        const bool isBorrowed = entry.isPerSystem && usesOther;
        // 没有可以用的一组，保持现有的。
        if (isBorrowed ? !entry.isUsableFromOther : entry.isPerSystem && !own.isObject())
            continue;
        const QJsonObject settings = (!entry.isPerSystem ? backup[kShared] : usesOther ? other : own).toObject();
        for (const QString &key : entry.keys()) {
            const std::optional<QVariant> value = valueOf(settings[key], entry.type);
            if (value && entry.canRestore(*value) && (!isBorrowed || entry.isUsableFromOther(*value)))
                write(key, *value);
            else
                remove(key);
        }
    }
    return usesOther;
}

} // namespace stasis::config
