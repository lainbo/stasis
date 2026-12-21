#pragma once

#include "annotation/Style.h"
#include "capture/Tools.h"

#include <QObject>

#include <map>
#include <optional>

class QAction;
class QActionGroup;

namespace stasis {

// 截图界面里选中的标注工具，以及每种工具的样式。所有显示器上的截图窗口共用一份。
// 样式保存在 QSettings 里，下次截图沿用。
class ToolState : public QObject {
    Q_OBJECT

public:
    explicit ToolState(QObject *parent = nullptr);

    // 没有选中工具时为空，这时鼠标操作的是选区。
    std::optional<Tool> tool() const { return m_tool; }
    void setTool(std::optional<Tool> tool);

    // 工具栏按钮用的动作：勾选就选中这个工具，再点一次取消。
    QAction *action(Tool tool) const { return m_actions.at(tool); }

    // 下面这些只在选中了工具时调用，读写的是当前工具的样式。
    const annotation::Style &style() const { return m_styles.at(*m_tool); }
    void setColor(const QColor &color);
    // 超出粗细范围时取最近的边界值。
    void setWidth(int width);
    void setVariant(int variant);

signals:
    void toolChanged();
    // 当前工具的样式变了。
    void styleChanged();

private:
    void updateStyle(const annotation::Style &style);

    std::optional<Tool> m_tool;
    std::map<Tool, annotation::Style> m_styles;
    std::map<Tool, QAction *> m_actions;
    QActionGroup *m_actionGroup = nullptr;
};

} // namespace stasis
