#pragma once

#include "capture/Tools.h"

#include <QList>
#include <QString>
#include <QStringList>

class QAction;

namespace stasis {

// 用户安排的截图工具栏，保存在 QSettings 里。

// 可以放进工具栏的一个按钮。
struct ToolbarButton {
    // 在 QSettings 里保存工具栏时用的名字，不随界面文字变化。按钮的第一个 QAction 用它当 objectName。
    QString id;
    QString name;
    QString icon;
    // 只能换位置，不能移除。
    bool isRequired = false;
    // 是一组工具，右边有下拉菜单。
    bool hasMenu = false;
};

ToolbarButton undoButton();
ToolbarButton redoButton();
ToolbarButton leaveButton();
// 可以放进工具栏的全部按钮。
QList<ToolbarButton> toolbarButtons();

// 全部标注工具，每一组共用一个按钮。
const QList<QList<Tool>> &toolGroups();

// 工具栏从左到右的内容，每一项是 ToolbarButton::id 或者 kToolbarSeparator。
inline const QString kToolbarSeparator = QStringLiteral("separator");
QStringList defaultToolbar();
QStringList savedToolbar();
void saveToolbar(const QStringList &items);

// 从 buttons 里挑出用户放进工具栏的，按用户的安排排列，加上分隔线。格式见 CaptureToolbar。
QList<QList<QAction *>> arrangeToolbar(const QList<QList<QAction *>> &buttons);

} // namespace stasis
