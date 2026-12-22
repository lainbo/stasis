#pragma once

#include <QLineEdit>

namespace stasis::ui {

// 按键 event 是不是回车或 Esc。面板里的输入框用它们结束输入。
bool endsInput(const QEvent *event);

// 面板里输入整数的小框，范围从 0 到 maximum。每输入一个数字就生效。
// 点击后才接收键盘输入，按回车、Esc 或者调用 clearFocus() 结束输入，其余时候按键仍然属于截图窗口。
class NumberField : public QLineEdit {
    Q_OBJECT

public:
    NumberField(int maximum, QWidget *parent);

    // 不发出 valueEdited。
    void setValue(int value);

signals:
    // 用户输入了数值。
    void valueEdited(int value);

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    int m_value = 0;
    // 这次点击是不是刚开始输入。
    bool m_starting = false;
};

} // namespace stasis::ui
