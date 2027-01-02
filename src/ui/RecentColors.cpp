#include "ui/RecentColors.h"

#include "config/Setting.h"

#include <algorithm>

namespace stasis::ui {

namespace {

const config::Setting<QStringList> kRecentColors("colors/recent");
// 在选色面板里刚好排成一行。
constexpr int kMaxRecentColors = 8;

} // namespace

QList<QColor> recentColors()
{
    QList<QColor> colors;
    for (const QString &name : kRecentColors.saved().value_or(QStringList()))
        colors.append(QColor::fromString(name));
    return colors;
}

void addRecentColor(const QColor &color)
{
    QStringList names = kRecentColors.saved().value_or(QStringList());
    names.removeOne(color.name());
    names.prepend(color.name());
    kRecentColors.save(names.first(std::min<qsizetype>(names.size(), kMaxRecentColors)));
}

} // namespace stasis::ui
