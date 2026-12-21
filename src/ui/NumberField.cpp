#include "ui/NumberField.h"

#include <QIntValidator>
#include <QKeyEvent>

#include <utility>

namespace stasis::ui {

namespace {

// 样式表给输入框留的左右内边距和边框，加上光标的位置。
constexpr int kHorizontalPadding = 20;

bool endsInput(const QEvent *event)
{
    const int key = static_cast<const QKeyEvent *>(event)->key();
    return key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape;
}

} // namespace

NumberField::NumberField(int maximum, QWidget *parent)
    : QLineEdit(QString::number(0), parent)
{
    setValidator(new QIntValidator(0, maximum, this));
    setFocusPolicy(Qt::NoFocus);
    setAlignment(Qt::AlignRight);
    setFixedWidth(fontMetrics().horizontalAdvance(QString::number(maximum)) + kHorizontalPadding);
    connect(this, &QLineEdit::textEdited, this, [this] {
        // 删空的时候保持原来的数值。
        if (hasAcceptableInput())
            emit valueEdited(text().toInt());
    });
}

void NumberField::setValue(int value)
{
    m_value = value;
    // 输入的数值也会传回到这里，内容没变时不改写，光标留在原处。
    if (text().toInt() != value)
        setText(QString::number(value));
}

bool NumberField::event(QEvent *event)
{
    // 回车和 Esc 也是截图窗口的快捷键，输入时留给输入框。
    if (event->type() == QEvent::ShortcutOverride && endsInput(event)) {
        event->accept();
        return true;
    }
    return QLineEdit::event(event);
}

void NumberField::keyPressEvent(QKeyEvent *event)
{
    if (endsInput(event))
        clearFocus();
    else
        QLineEdit::keyPressEvent(event);
}

void NumberField::mousePressEvent(QMouseEvent *event)
{
    m_starting = !hasFocus();
    setFocus(Qt::MouseFocusReason);
    QLineEdit::mousePressEvent(event);
}

void NumberField::mouseReleaseEvent(QMouseEvent *event)
{
    QLineEdit::mouseReleaseEvent(event);
    // 第一次点击选中原来的数值，直接输入就能替换。
    if (std::exchange(m_starting, false))
        selectAll();
}

void NumberField::focusOutEvent(QFocusEvent *event)
{
    QLineEdit::focusOutEvent(event);
    setText(QString::number(m_value));
}

void NumberField::hideEvent(QHideEvent *event)
{
    QLineEdit::hideEvent(event);
    clearFocus();
}

} // namespace stasis::ui
