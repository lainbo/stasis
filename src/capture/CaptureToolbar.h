#pragma once

#include <QList>
#include <QWidget>

class QAction;

namespace stasis {

// 选区旁边的工具栏。items 的每一项显示成一个按钮：只有一个动作时是普通按钮；
// 有多个动作时是带下拉菜单的工具按钮，按钮显示最近从菜单里选的工具。空的一项显示成分隔线。
// 没有图标的动作显示文字，优先级是 HighPriority 的同时显示图标和文字。
class CaptureToolbar : public QWidget {
    Q_OBJECT

public:
    CaptureToolbar(const QList<QList<QAction *>> &items, QWidget *parent);
};

// 鼠标停在按钮上时，在名称后面显示第一个快捷键，detail 不为空时显示在下一行。
void showShortcutInToolTip(QAction *action, const QString &detail = {});

} // namespace stasis
