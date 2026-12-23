#pragma once

#include <QTimer>
#include <QWidget>

class QLabel;

namespace stasis::ui {

// 鼠标停在控件上时显示的提示，外观和截图界面的面板一样。
// 创建以后，程序里所有控件的 QWidget::toolTip() 都用它显示，什么时候显示仍然由 Qt 决定。
// 提示的第一行是名称，后面可以用制表符隔开写上快捷键；其余的行是说明。
class ToolTip : public QWidget {
    Q_OBJECT

public:
    ToolTip();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void showFor(const QWidget *widget);
    // 在 widget 所在的面板下面，和 widget 的中间对齐。下面放不下，或者会挡住另一个面板时，放在上面。
    QPoint positionFor(const QWidget *widget) const;

    QLabel *m_name = nullptr;
    QLabel *m_shortcut = nullptr;
    QLabel *m_detail = nullptr;
    // 正在显示谁的提示，只用来比较。
    const QObject *m_widget = nullptr;
    QTimer m_hideTimer;
};

} // namespace stasis::ui
