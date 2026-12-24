#pragma once

#include <QScrollArea>
#include <QWidget>

class QCheckBox;
class QGridLayout;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace stasis::settings {

// 设置窗口右边各个页面共用的外观。

inline constexpr int kMargin = 20;
inline constexpr int kSpacing = 8;
// 两组内容之间，在 kSpacing 之外再空开的距离。
inline constexpr int kGroupSpacing = 12;
inline constexpr qreal kDetailOpacity = 0.65;

// 一组设置的底板，每两行之间有一条细线。
class Card : public QWidget {
public:
    explicit Card(QWidget *parent);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// 页面里窗口太矮时可以滚动的部分。
class ScrollingContent : public QScrollArea {
public:
    ScrollingContent();

    // 里面的内容加进这个布局。
    QVBoxLayout *contentLayout() const;

    QSize sizeHint() const override;
};

QLabel *createHeading(const QString &text, qreal scale, QWidget *parent);
QLabel *createDetail(const QString &text, QWidget *parent);
// 说明用户输入的内容有什么问题的一行字，平时不显示。
QLabel *createProblem(QWidget *parent);

// Card 里一行设置的布局。
QGridLayout *createRowLayout(QWidget *row);
// 在 card 里加一行勾选框，返回这一行的布局。
QGridLayout *addOption(Card *card, QCheckBox *option);
// 在 card 里加一行“保存到”：directory() 这个文件夹，和用 setDirectory() 更改它的按钮。dialogTitle 是选文件夹的
// 对话框的标题。返回显示文件夹的标签，它在这一行里。
QLabel *addDirectory(Card *card, const QString &dialogTitle, QString (*directory)(),
                     void (*setDirectory)(const QString &));
// 在 page 上面放标题、右边的按钮和一段说明，返回这一部分的布局。没有按钮时 button 为空。
// 其他内容加在 page->layout() 里，排在下面。
QVBoxLayout *createHeader(QWidget *page, const QString &title, QPushButton *button, const QString &detail);

} // namespace stasis::settings
