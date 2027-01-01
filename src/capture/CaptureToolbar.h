#pragma once

#include <QList>
#include <QObject>
#include <QPoint>
#include <QWidget>

#include <optional>

class QAction;

namespace stasis {

class ToolbarDrag;

// 选区旁边的工具栏。items 的每一项显示成一个按钮：只有一个动作时是普通按钮；
// 有多个动作时是带下拉菜单的工具按钮，按钮显示最近从菜单里选的工具。空的一项显示成分隔线。
// 没有图标的动作显示文字，优先级是 HighPriority 的同时显示图标和文字。
// primary 属性为 true 的动作是这个工具栏上最主要的操作，浮岛样式下也同时显示图标和文字，并且是强调色的。
class CaptureToolbar : public QWidget {
    Q_OBJECT

public:
    CaptureToolbar(const QList<QList<QAction *>> &items, QWidget *parent);

    // 在最左边加上把手。按住它，或者按住按钮之间的空白和分隔线，都能拖动。只调用一次。
    ToolbarDrag *addDragHandle();
};

// 按住 area 拖动工具栏。area 可以是工具栏上的一个控件，也可以是整个工具栏，这时按在按钮上不算。
class ToolbarDrag : public QObject {
    Q_OBJECT

public:
    ToolbarDrag(QWidget *area, const CaptureToolbar *toolbar);

signals:
    // 工具栏的左上角要移到 position，可能超出屏幕。position 是全局坐标，按工具栏所在的屏幕计算。
    void dragged(const QPoint &position);
    void finished();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QWidget *m_area = nullptr;
    const CaptureToolbar *m_toolbar = nullptr;
    // 按下鼠标的位置，从工具栏的左上角算起。没有在拖动时为空。
    std::optional<QPoint> m_grabPos;
};

// 鼠标停在按钮上时，在名称后面显示第一个快捷键，detail 不为空时显示在下一行。
void showShortcutInToolTip(QAction *action, const QString &detail = {});

} // namespace stasis
