#include "ui/ShortcutField.h"

#include "platform/GlobalHotkey.h"
#include "ui/Colors.h"

#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpression>

namespace stasis::ui {

namespace {

constexpr QSize kSize(128, 26);
constexpr qreal kRadius = 6;

} // namespace

QString nativeShortcutText(const QKeySequence &shortcut)
{
    // Qt 把 Windows 徽标键叫作 Meta。macOS 上的写法里没有这个词。
    return shortcut.toString(QKeySequence::NativeText).replace(QStringLiteral("Meta+"), QStringLiteral("Win+"));
}

QString shortcutText(const QKeySequence &shortcut)
{
    static const QRegularExpression modifier(QStringLiteral("([⌃⌥⇧⌘])(?=.)"));
    return nativeShortcutText(shortcut).replace(modifier, QStringLiteral("\\1 "));
}

ShortcutField::ShortcutField(QWidget *parent)
    : QAbstractButton(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    // 鼠标移进移出时重画。
    setAttribute(Qt::WA_Hover);
    connect(this, &QAbstractButton::clicked, this, &ShortcutField::start);
}

void ShortcutField::setShortcut(const QKeySequence &shortcut)
{
    m_shortcut = shortcut;
    updateText();
}

void ShortcutField::start()
{
    // macOS 上点按钮不会让它接收按键。
    setFocus(Qt::MouseFocusReason);
    m_recording = true;
    updateText();
    emit recordingChanged(true);
}

void ShortcutField::stop()
{
    if (!m_recording)
        return;
    m_recording = false;
    updateText();
    emit recordingChanged(false);
}

QSize ShortcutField::sizeHint() const
{
    return kSize;
}

bool ShortcutField::event(QEvent *event)
{
    if (m_recording && event->type() == QEvent::ShortcutOverride) {
        // ⌘W 这样的键也留给这个框，否则会关闭窗口。
        event->accept();
        return true;
    }
    // Tab 不会传到 keyPressEvent()，所以在这里处理。
    if (m_recording && event->type() == QEvent::KeyPress) {
        press(static_cast<QKeyEvent *>(event));
        return true;
    }
    return QAbstractButton::event(event);
}

void ShortcutField::press(const QKeyEvent *event)
{
    const int key = event->key();
    if (key == Qt::Key_Escape) {
        stop();
        return;
    }
    // 只按了 ⌘ 这样的修饰键，或者系统认不出的键，继续等。
    if ((key >= Qt::Key_Shift && key <= Qt::Key_ScrollLock) || key == Qt::Key_unknown)
        return;
    emit entered(platform::GlobalHotkey::shortcutOf(event));
}

void ShortcutField::focusOutEvent(QFocusEvent *event)
{
    QAbstractButton::focusOutEvent(event);
    stop();
}

void ShortcutField::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor text = palette().color(QPalette::WindowText);
    const bool active = m_recording || hasFocus();
    const qreal border = m_recording ? 2 : 1;
    painter.setPen(QPen(active ? kBlue : withOpacity(text, 0.2), border));
    painter.setBrush(withOpacity(text, underMouse() ? 0.12 : 0.05));
    const qreal inset = border / 2;
    painter.drawRoundedRect(QRectF(rect()).adjusted(inset, inset, -inset, -inset), kRadius, kRadius);
    painter.setPen(withOpacity(text, m_recording || m_shortcut.isEmpty() ? 0.6 : 1));
    painter.drawText(rect(), Qt::AlignCenter, this->text());
}

void ShortcutField::updateText()
{
    if (m_recording)
        setText(tr("按下新的快捷键"));
    else
        setText(m_shortcut.isEmpty() ? tr("未设置") : shortcutText(m_shortcut));
}

} // namespace stasis::ui
