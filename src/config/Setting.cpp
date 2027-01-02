#include "config/Setting.h"

#include <QDir>
#include <QSettings>

#include <utility>

namespace stasis::config {

namespace {

// 各个文件里的静态变量创建时就要用，先后不一定，所以放在函数里。
QList<Entry> &registered()
{
    static QList<Entry> entries;
    return entries;
}

} // namespace

const QList<Entry> &entries()
{
    return registered();
}

void addEntry(Entry entry)
{
    registered().append(std::move(entry));
}

std::optional<QVariant> read(const QString &key)
{
    const QSettings settings;
    // 存着空的列表时，读出的是无效的值，要和没有存过分开。
    return settings.contains(key) ? std::optional(settings.value(key)) : std::nullopt;
}

void write(const QString &key, const QVariant &value)
{
    QSettings().setValue(key, value);
}

void remove(const QString &key)
{
    QSettings().remove(key);
}

bool isFolderHere(const QString &path)
{
    return QDir(path).exists();
}

QStringList savedNames(const QString &group)
{
    QSettings settings;
    settings.beginGroup(group);
    return settings.childKeys();
}

} // namespace stasis::config
