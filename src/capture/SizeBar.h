#pragma once

#include <QSize>
#include <QWidget>

class QActionGroup;
class QLabel;

namespace stasis {

// 选区旁边的尺寸：输入宽和高，选择宽高比。外观和拖动时画出来的尺寸标签一样。
// 输入的数字按回车、Tab 或者点别处才生效。超出范围时留在框里，标成红色，写明能填多少。
class SizeBar : public QWidget {
    Q_OBJECT

public:
    // 菜单里列出 ratios 的动作，按钮上写着勾选的那个。
    SizeBar(const QActionGroup *ratios, QWidget *parent);

    // 选区现在的大小，以及宽和高分别最多能填多少，单位是物理像素。和上次相同时，正在输入的数字留着。
    void setSizes(const QSize &size, const QSize &maximum);
    bool isTyping() const;

signals:
    // 开始输入，按键不再属于别的控件。
    void typingStarted();
    void widthEntered(int width);
    void heightEntered(int height);
    // 自己的大小跟着内容变了。
    void resized();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    class Field;
    class RatioButton;

    Field *otherThan(const Field *field) const;
    // 有数字超出范围时写明能填多少，两个都超出时说明 latest 的。
    void showHint(const Field *latest);
    void fit();

    QSize m_size;
    QSize m_maximum;
    Field *m_width = nullptr;
    Field *m_height = nullptr;
    QLabel *m_hint = nullptr;
};

} // namespace stasis
