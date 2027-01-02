#pragma once

#include "annotation/Style.h"
#include "capture/Tools.h"

#include <QList>
#include <QObject>

#include <map>
#include <optional>

class QAction;
class QActionGroup;

namespace stasis {

// 截图界面里选中的标注工具，以及每种工具的样式。所有显示器上的截图窗口共用一份。
// 样式会保存下来，下次截图沿用。
class ToolState : public QObject {
    Q_OBJECT

public:
    explicit ToolState(QObject *parent = nullptr);

    // 没有选中工具时为空，这时鼠标操作的是选区。
    std::optional<Tool> tool() const { return m_tool; }
    void setTool(std::optional<Tool> tool);

    // 工具栏按钮用的动作：勾选就选中这个工具，再点一次取消。
    QAction *action(Tool tool) const { return m_actions.at(tool); }

    // 能不能用按钮和快捷键打开工具。没有可以画标注的地方时要停用。
    void setEnabled(bool enabled);

    // 全部工具的按钮，格式见 CaptureToolbar。截图和贴图的工具栏都用它。
    QList<QList<QAction *>> toolbarItems() const;
    // 全部工具的动作。
    QList<QAction *> actions() const;

    // 下面这些只在选中了工具时调用，读写的是当前工具的样式。
    const annotation::Style &style() const { return m_styles.at(*m_tool); }
    const ToolVariant &variant() const { return toolSpec(*m_tool).variants[style().variant]; }
    void setStyle(const annotation::Style &style);
    void setColor(const QColor &color);
    // 粗细的范围。文字和序号是字号，马赛克是画笔的笔宽。
    int minWidth() const;
    int maxWidth() const;
    // 超出粗细范围时取最近的边界值。当前样式没有粗细时什么也不做。
    void setWidth(int width);
    // family 为空时用系统默认字体。
    void setFontFamily(const QString &family);
    // 改文字的描边。选的是无描边时换成有描边。
    void setOutlineWidth(int width);
    void setOutlineColor(const QColor &color);
    void setNumbering(int numbering);
    void setCornerRadius(int radius);
    void setVariant(int variant);
    // 能不能用画笔涂抹。条形码要从上到下贯穿矩形，不能涂抹。
    bool canBrush() const;
    bool isBrush() const { return m_tool == Tool::Mosaic && m_brush; }
    // 接下来画的是不是形状。马赛克用画笔涂抹时不是。
    bool drawsShape() const { return toolSpec(*m_tool).isShape && !isBrush(); }
    // 能不能调圆角。条形码总是直角。
    bool hasCornerRadius() const;
    bool hasColor() const;
    bool hasBlockSize() const;
    void setBrush(bool brush);
    void setBlockSize(int size);

    // 聚光灯四周遮罩的深浅，见 annotation::kMaxDimming。所有聚光灯共用一层遮罩，所以不放在标注的样式里。
    int dimming() const { return m_dimming; }
    // 超出范围时取最近的边界值。
    void setDimming(int dimming);

    // 下一次点击放下的序号。只在这次截图里有效，不保存。
    int nextNumber() const { return m_nextNumber; }
    void setNextNumber(int number);

signals:
    void toolChanged();
    // 当前工具的样式变了。
    void styleChanged();
    void dimmingChanged();
    void nextNumberChanged();
    void brushChanged();

private:
    std::optional<Tool> m_tool;
    std::map<Tool, annotation::Style> m_styles;
    std::map<Tool, QAction *> m_actions;
    QActionGroup *m_actionGroup = nullptr;
    int m_dimming = 0;
    int m_nextNumber = 1;
    bool m_brush = false;
};

} // namespace stasis
