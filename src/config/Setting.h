#pragma once

#include <QJsonValue>
#include <QMetaType>
#include <QStringList>
#include <QVariant>

#include <functional>
#include <optional>

// 存在这台电脑上的设置。只有这里用 QSettings，别处都声明成 Setting 或 SettingGroup 的静态变量：
//
//     const config::Setting<bool> kDirect("output/savesDirectly");
//
// 声明时就登记下来，备份和恢复只认登记过的，所以不需要为旧版本的设置留代码：
// - 下线一项设置，删掉它的声明和用到它的代码。以前存下的值、旧备份里的值没有人登记，不会读，也不会再备份。
// - 一项设置少了一种选择，isValid 不再接受那个值，读的时候当作没有设置过，用默认值。
// - 一项设置换了名字、类型或含义，用一个新的 key，不要让同一个 key 前后有两种意思。
namespace stasis::config {

template <typename T> struct SettingOptions {
    // 存着的值能不能用，不能用时当作没有设置过。为空时都能用。
    std::function<bool(const T &)> isValid = {};
    // 备份里的值换到这台电脑上还能不能用，只在恢复时检查。为空时都能用。
    std::function<bool(const T &)> isUsableHere = {};
    // Mac 和 Windows 在备份里各存一份，不共用。
    bool isPerSystem = false;
    // 各存一份、备份里又只有另一个系统的时，它的值在这里能不能用，不能用的回到默认。为空时不用它的，保持现有的。
    std::function<bool(const T &)> isUsableFromOther = {};
    // 只和这台电脑有关，不放进备份。
    bool staysHere = false;
};

// 登记过的设置，给备份用。
struct Entry {
    // 现在的版本里有哪些 key。
    std::function<QStringList()> keys;
    QMetaType type;
    // 备份里的值能不能存到这台电脑上。
    std::function<bool(const QVariant &)> canRestore;
    // 见 SettingOptions。
    bool isPerSystem = false;
    std::function<bool(const QVariant &)> isUsableFromOther;
};

// 全部登记过、要放进备份的设置。
const QList<Entry> &entries();
void addEntry(Entry entry);

// key 存着的值，没有存过时没有值。
std::optional<QVariant> read(const QString &key);
void write(const QString &key, const QVariant &value);
// key 是一组的名字时，整组都删掉。
void remove(const QString &key);
// 这台电脑上有没有 path 这个文件夹，给 SettingOptions::isUsableHere 用。
bool isFolderHere(const QString &path);
// 一组里存过值的名字。
QStringList savedNames(const QString &group);

// 一组类型相同、名字要运行时才知道的设置，比如每个功能的快捷键。pattern 里的 %1 换成名字就是 key。
template <typename T> class SettingGroup {
public:
    // names 列出现在的版本里有的名字。
    SettingGroup(const char *pattern, std::function<QStringList()> names, SettingOptions<T> options = {})
        : m_pattern(QString::fromLatin1(pattern))
        , m_isValid(options.isValid)
    {
        if (options.staysHere)
            return;
        addEntry({
            .keys =
                [pattern = m_pattern, names = std::move(names)] {
                    QStringList keys;
                    for (const QString &name : names())
                        keys.append(pattern.arg(name));
                    return keys;
                },
            .type = QMetaType::fromType<T>(),
            .canRestore =
                [options](const QVariant &value) {
                    const T restored = value.value<T>();
                    return (!options.isValid || options.isValid(restored))
                        && (!options.isUsableHere || options.isUsableHere(restored));
                },
            .isPerSystem = options.isPerSystem,
            .isUsableFromOther = options.isUsableFromOther
                ? [isUsable = options.isUsableFromOther](const QVariant &value) { return isUsable(value.value<T>()); }
                : std::function<bool(const QVariant &)>(),
        });
    }

    // 用户设置的值，没有设置过或者不能用时没有值。
    std::optional<T> saved(const QString &name) const
    {
        const std::optional<QVariant> value = read(m_pattern.arg(name));
        if (!value || (m_isValid && !m_isValid(value->value<T>())))
            return std::nullopt;
        return value->value<T>();
    }
    void save(const QString &name, const T &value) const { write(m_pattern.arg(name), QVariant::fromValue(value)); }
    void remove(const QString &name) const { config::remove(m_pattern.arg(name)); }

private:
    QString m_pattern;
    std::function<bool(const T &)> m_isValid;
};

// 一项设置。
template <typename T> class Setting {
public:
    explicit Setting(const char *key, SettingOptions<T> options = {})
        : m_key(QString::fromLatin1(key))
        , m_group("%1", [key = m_key] { return QStringList{key}; }, std::move(options))
    {
    }

    // 用户设置的值，没有设置过或者不能用时没有值。
    std::optional<T> saved() const { return m_group.saved(m_key); }
    void save(const T &value) const { m_group.save(m_key, value); }
    void remove() const { m_group.remove(m_key); }

private:
    QString m_key;
    SettingGroup<T> m_group;
};

} // namespace stasis::config
