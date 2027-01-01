#include "ui/Appearance.h"

#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

namespace stasis::ui {

namespace {

constexpr auto kColorSchemeKey = "appearance/colorScheme";
constexpr auto kPanelThemeKey = "appearance/panelTheme";

Q_GLOBAL_STATIC(PanelThemeNotifier, panelThemeNotifier)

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

PanelTheme panelTheme()
{
    return PanelTheme(QSettings().value(kPanelThemeKey).toInt());
}

void setPanelTheme(PanelTheme theme)
{
    QSettings().setValue(kPanelThemeKey, int(theme));
    emit panelThemeNotifier->changed();
}

void onLookChanged(QObject *context, const std::function<void()> &update)
{
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, context, update);
    QObject::connect(panelThemeNotifier, &PanelThemeNotifier::changed, context, update);
}

} // namespace stasis::ui
