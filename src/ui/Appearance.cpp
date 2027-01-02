#include "ui/Appearance.h"

#include "config/Setting.h"

#include <QGuiApplication>
#include <QStyleHints>

namespace stasis::ui {

namespace {

const config::Setting<int> kColorScheme("appearance/colorScheme", {.isValid = [](int scheme) {
                                            return scheme >= int(Qt::ColorScheme::Unknown)
                                                && scheme <= int(Qt::ColorScheme::Dark);
                                        }});
const config::Setting<int> kPanelTheme("appearance/panelTheme", {.isValid = [](int theme) {
                                           return theme >= int(PanelTheme::Island) && theme <= int(PanelTheme::Classic);
                                       }});

Q_GLOBAL_STATIC(PanelThemeNotifier, panelThemeNotifier)

} // namespace

Qt::ColorScheme savedColorScheme()
{
    return Qt::ColorScheme(kColorScheme.saved().value_or(int(Qt::ColorScheme::Unknown)));
}

void setColorScheme(Qt::ColorScheme scheme)
{
    kColorScheme.save(int(scheme));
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
    return PanelTheme(kPanelTheme.saved().value_or(int(PanelTheme::Island)));
}

void setPanelTheme(PanelTheme theme)
{
    kPanelTheme.save(int(theme));
    applySavedPanelTheme();
}

void applySavedPanelTheme()
{
    emit panelThemeNotifier->changed();
}

void onLookChanged(QObject *context, const std::function<void()> &update)
{
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, context, update);
    QObject::connect(panelThemeNotifier, &PanelThemeNotifier::changed, context, update);
}

} // namespace stasis::ui
