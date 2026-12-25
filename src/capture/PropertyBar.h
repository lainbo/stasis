#pragma once

#include <QWidget>

class QButtonGroup;
class QColorTransform;
class QHBoxLayout;
class QLabel;
class QSlider;
class QToolButton;

namespace stasis {

namespace ui {
class ColorControl;
class FontBox;
class NumberField;
} // namespace ui

class ToolState;

// 标注工具的二级菜单：当前工具的样式、字体、数字类型、粗细、圆角、颜色，或者聚光灯的遮罩。
// 改动写回 ToolState，作用于选中的标注和之后画的标注。
// 选中工具后显示在工具栏下面，按当前工具的样式选项换按钮。
class PropertyBar : public QWidget {
    Q_OBJECT

public:
    // toDisplay 把 sRGB 颜色换算到所在显示器的色彩空间。
    PropertyBar(ToolState *tools, const QColorTransform &toDisplay, QWidget *parent);

    // 让当前工具的滑杆接收方向键。只在选中了工具时调用。
    void focusSlider();
    // 正在编辑文字时，点粗细和描边的滑杆后按键仍然交给 editor。为空时恢复。
    void setEditor(QWidget *editor);
    // 能不能点“智能打码”。
    void setSmartMosaicEnabled(bool enabled);
    // 智能打码的结果，或者正在识别的提示。为空时不显示。菜单的大小会变，要重新摆放。
    void setSmartMosaicStatus(const QString &status);
    QString smartMosaicStatus() const;

signals:
    void smartMosaicRequested();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    class OutlineMenu;

    void createNumberGroup();
    void rebuildVariants();
    void syncWithStyle();
    void syncWithDimming();

    ToolState *m_tools = nullptr;
    QHBoxLayout *m_variantLayout = nullptr;
    QButtonGroup *m_variantButtons = nullptr;
    QWidget *m_variantSeparator = nullptr;
    QWidget *m_modes = nullptr;
    QButtonGroup *m_modeButtons = nullptr;
    QToolButton *m_smartMosaic = nullptr;
    QLabel *m_smartMosaicStatus = nullptr;
    ui::FontBox *m_font = nullptr;
    // 数字类型和下一个序号，只在选中序号工具时显示。
    QWidget *m_numberGroup = nullptr;
    QToolButton *m_numbering = nullptr;
    ui::NumberField *m_nextNumber = nullptr;
    // 调描边的三级菜单，平时收起。
    OutlineMenu *m_outline = nullptr;
    // 滑杆调的是画笔粗细或字号时，写在它左边。
    QLabel *m_widthName = nullptr;
    QSlider *m_width = nullptr;
    QLabel *m_widthLabel = nullptr;
    // 圆角的名称和输入框，只在工具能调圆角时显示。
    QWidget *m_cornerRadiusGroup = nullptr;
    ui::NumberField *m_cornerRadius = nullptr;
    QWidget *m_colorSeparator = nullptr;
    ui::ColorControl *m_color = nullptr;
    QWidget *m_blockGroup = nullptr;
    QSlider *m_blockSize = nullptr;
    QLabel *m_blockLabel = nullptr;
    // 暗度的名称、滑块和数值，只在选中聚光灯工具时显示。
    QWidget *m_dimmingGroup = nullptr;
    QSlider *m_dimming = nullptr;
    QLabel *m_dimmingLabel = nullptr;
};

} // namespace stasis
