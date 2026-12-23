#include "ui/Appearance.h"

#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

namespace stasis::ui {

namespace {

constexpr auto kColorSchemeKey = "appearance/colorScheme";

} // namespace

Qt::ColorScheme savedColorScheme()
{
    return Qt::ColorScheme(QSettings().value(kColorSchemeKey).toInt());
}

void setColorScheme(Qt::ColorScheme scheme)
{
    QSettings().setValue(kColorSchemeKey, int(scheme));
    applySavedColorScheme();
}

void applySavedColorScheme()
{
    QGuiApplication::styleHints()->setColorScheme(savedColorScheme());
}

bool isDark()
{
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
}

} // namespace stasis::ui
