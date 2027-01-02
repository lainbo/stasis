#pragma once

#include <QObject>

#include <functional>

namespace stasis::ui {

// 用户选的外观，会保存下来。Unknown 是跟随系统。
Qt::ColorScheme savedColorScheme();
// 保存用户选的外观，马上生效。
void setColorScheme(Qt::ColorScheme scheme);
// 换成保存的外观，启动时调用。
void applySavedColorScheme();

// 现在是不是深色外观。
bool isDark();

// 截图界面里面板的样式。Island 是白色或深灰色的浮岛，圆角更大，选中的按钮是强调色的；Classic 是以前的样子。
enum class PanelTheme { Island, Classic };
// 用户选的样式，会保存下来。
PanelTheme panelTheme();
// 保存用户选的样式，已经打开的面板马上跟着变。
void setPanelTheme(PanelTheme theme);
// 已经打开的面板换成保存的样式。
void applySavedPanelTheme();

// 面板的样式变了时通知各个面板，只在 Appearance.cpp 里用。
class PanelThemeNotifier : public QObject {
    Q_OBJECT

signals:
    void changed();
};

// 外观或面板的样式变了以后调用 update。context 销毁以后不再调用。
void onLookChanged(QObject *context, const std::function<void()> &update);

} // namespace stasis::ui
