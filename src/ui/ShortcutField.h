#pragma once

#include <QAbstractButton>
#include <QKeySequence>

namespace stasis::ui {

// 快捷键在这个系统上的写法，比如 ⌃⌥A 或 Ctrl+Alt+A。
QString nativeShortcutText(const QKeySequence &shortcut);

// 同上，macOS 上的符号分开显示，比如 ⌃ ⌥ A。
QString shortcutText(const QKeySequence &shortcut);

// 显示一个快捷键的框。点一下以后等用户按下新的快捷键，按 Esc 或点别处取消。
// 按下的键能不能用由外面判断：能用就调用 setShortcut() 和 stop()，否则继续等用户换一个。
class ShortcutField : public QAbstractButton {
    Q_OBJECT

public:
    explicit ShortcutField(QWidget *parent);

    void setShortcut(const QKeySequence &shortcut);
    // 不再等用户按键。
    void stop();

    QSize sizeHint() const override;

signals:
    // 开始或不再等用户按键。
    void recordingChanged(bool recording);
    // 用户按下了 shortcut，只有一个组合键。
    void entered(const QKeySequence &shortcut);

protected:
    bool event(QEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void start();
    void press(const QKeyEvent *event);
    void updateText();

    QKeySequence m_shortcut;
    bool m_recording = false;
};

} // namespace stasis::ui
