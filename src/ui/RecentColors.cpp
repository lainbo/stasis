#include "ui/RecentColors.h"

#include <QSettings>

#include <algorithm>

namespace stasis::ui {

namespace {

constexpr auto kRecentColorsKey = "colors/recent";
// 在选色面板里刚好排成一行。
constexpr int kMaxRecentColors = 8;

} // namespace

QList<QColor> recentColors()
{
    QList<QColor> colors;
    for (const QString &name : QSettings().value(kRecentColorsKey).toStringList())
        colors.append(QColor::fromString(name));
    return colors;
}

void addRecentColor(const QColor &color)
{
    QSettings settings;
    QStringList names = settings.value(kRecentColorsKey).toStringList();
    names.removeOne(color.name());
    names.prepend(color.name());
    settings.setValue(kRecentColorsKey, names.first(std::min<qsizetype>(names.size(), kMaxRecentColors)));
}

} // namespace stasis::ui
