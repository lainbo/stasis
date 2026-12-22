#pragma once

#include <QTextEdit>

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

signals:
    // 内容变了，包括输入法里还没上屏的文字。
    void edited();
    // 按了 Esc。
    void finishRequested();

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void inputMethodEvent(QInputMethodEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    // 没有在编辑时用的空文档。
    QTextDocument *m_blank = nullptr;
};

} // namespace stasis::ui
