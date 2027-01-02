#include "ui/ShortcutField.h"

#include "platform/GlobalHotkey.h"
#include "ui/Colors.h"
#include "ui/Style.h"

#include <QKeyEvent>
#include <QPainter>

#include <algorithm>

namespace stasis::ui {

namespace {

constexpr QSize kSize(128, 28);
constexpr int kPadding = 6;

} // namespace

QString shortcutText(const QKeySequence &shortcut)
{
#ifdef Q_OS_MACOS
    // Qt 按 Windows 的键盘起名：Command 键叫 Ctrl，Control 键叫 Meta，印着 delete 的键叫 Backspace。
    // 换的顺序不能变，否则换好的名字会再换一次。
    return shortcut.toString(QKeySequence::PortableText)
        .replace(QStringLiteral("Ctrl+"), QStringLiteral("Cmd+"))
        .replace(QStringLiteral("Meta+"), QStringLiteral("Ctrl+"))
        .replace(QStringLiteral("Alt+"), QStringLiteral("Opt+"))
        .replace(QStringLiteral("Del"), QStringLiteral("Fwd Del"))
        .replace(QStringLiteral("Backspace"), QStringLiteral("Delete"));
#else
    // Qt 把 Windows 徽标键叫作 Meta。
    return shortcut.toString(QKeySequence::NativeText).replace(QStringLiteral("Meta+"), QStringLiteral("Win+"));
#endif
}

ShortcutField::ShortcutField(QWidget *parent)
    : QAbstractButton(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    // 鼠标移进移出时重画。
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    connect(this, &QAbstractButton::clicked, this, &ShortcutField::start);
}

void ShortcutField::setShown(const QString &shortcut)
{
    m_shown = shortcut;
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
    painter.setPen(Qt::NoPen);
    painter.setBrush(underMouse() ? withOpacity(text, 0.12) : controlColor(palette()));
    painter.drawRoundedRect(rect(), kWindowControlRadius, kWindowControlRadius);
    if (m_recording || hasFocus())
        drawFocus(&painter, rect(), kWindowControlRadius, palette());
    painter.setPen(withOpacity(text, m_recording || m_shown.isEmpty() ? 0.6 : 1));
    // 按着三四个修饰键的快捷键太长，缩小到放得下。字号越小字距越宽，只改字号仍然可能超出，所以整个缩小。
    const qreal textWidth = QFontMetricsF(font()).horizontalAdvance(this->text());
    const qreal scale = std::min((width() - 2 * kPadding) / textWidth, 1.0);
    painter.scale(scale, scale);
    painter.drawText(QRectF(0, 0, width() / scale, height() / scale), Qt::AlignCenter, this->text());
}

void ShortcutField::updateText()
{
    if (m_recording)
        setText(tr("settings.shortcuts.press"));
    else
        setText(m_shown.isEmpty() ? tr("settings.shortcuts.none") : m_shown);
}

} // namespace stasis::ui
