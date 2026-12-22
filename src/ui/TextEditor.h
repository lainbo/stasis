#pragma once

#include <QTextEdit>
#include <QTransform>

#include <optional>

namespace stasis::ui {

// 盖在截图上的透明输入框，处理光标、选中文字、复制粘贴和输入法。只画光标和选中的范围，文字由别处画。
class TextEditor : public QTextEdit {
    Q_OBJECT

public:
    explicit TextEditor(QWidget *parent);

    // 显示出来并开始编辑 document。
    void start(QTextDocument *document);
    // 放开 document 并收起来。只在编辑时调用。
    void stop();
    bool isActive() const { return !isHidden(); }
    void setCaretColor(const QColor &color);
    // 放在文字上面。textRect 是文字的位置，toParent 从 textRect 的坐标换算到父窗口。
    // 贴图翻转、旋转或缩放过时，光标、选中的范围和鼠标点击的位置都跟着文字变。
    void place(const QRect &textRect, const QTransform &toParent);
    // 光标的位置也跟着文字变，输入法的窗口按它摆放。
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

signals:
    // 内容变了，包括输入法里还没上屏的文字。
    void edited();
    // 按了 Esc。
    void finishRequested();

protected:
    bool event(QEvent *event) override;
    bool viewportEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    // 没有在编辑时用的空文档。
    QTextDocument *m_blank = nullptr;
    // 从文档的坐标换算到这个控件。文字没有翻转、旋转或缩放时不变。
    QTransform m_toWidget;
    // 光标在还没上屏的文字里的位置，没有这样的文字时为空。
    std::optional<int> m_composingCaret;
};

} // namespace stasis::ui
