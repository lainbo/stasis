#pragma once

#include "ui/Motion.h"

#include <QScrollArea>
#include <QWidget>

class QCheckBox;
class QGridLayout;
class QLabel;
class QPushButton;
class QVBoxLayout;

namespace stasis::settings {

// 设置窗口右边各个页面共用的外观。文字的大小都是像素，两个系统上一样大。

// 页面最窄的宽度，窗口刚打开时就是这么宽。
inline constexpr int kPageWidth = 572;
inline constexpr int kMargin = 28;
// 标题、说明和底板之间的距离。
inline constexpr int kSpacing = 10;
// 两组内容之间的距离。
inline constexpr int kGroupSpacing = 24;
// 底板里的内容和左右两边的距离。
inline constexpr int kRowMargin = 16;

inline constexpr int kTextSize = 13;
inline constexpr int kTitleSize = 22;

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
    // 滚动到能看见 row 的地方，它可以是刚加进来或刚变高的一行。
    void scrollTo(QWidget *row);

protected:
    void wheelEvent(QWheelEvent *event) override;

private:
    // 滚轮滚动时，页面从现在的位置平滑地走到 m_target。
    ui::Motion m_scroll;
    int m_target = 0;
};

QLabel *createHeading(const QString &text, int size, QWidget *parent);
// 标题下面较淡的一段说明，放不下时换行。
QLabel *createDetail(const QString &text, QWidget *parent);
// 写在底板的一行里、名称下面的说明，字更小。
QLabel *createNote(const QString &text, QWidget *parent);
// 说明用户输入的内容有什么问题的一行字，平时不显示。
QLabel *createProblem(QWidget *parent);
// 页面里写着文字的按钮，鼠标移上去是手形。
QPushButton *createButton(const QString &text, QWidget *parent);

// 在 layout 里开始一组新的内容：标题和下面的说明。返回说明，detail 为空时没有。
QLabel *addGroup(QVBoxLayout *layout, const QString &title, const QString &detail = {});
// 在 layout 里加一块底板。
Card *addCard(QVBoxLayout *layout);

// Card 里一行设置的布局。
QGridLayout *createRowLayout(QWidget *row);
// 在 card 里加一行，返回这一行：左边是 name，下面是 note，右边是 control。没有说明时 note 为空。
QWidget *addRow(Card *card, const QString &name, QLabel *note, QWidget *control);
// 在 card 里加一行开关，点这一行的任何地方都能切换。没有说明时 note 为空。
QCheckBox *addOption(Card *card, const QString &name, const QString &note = {});
// 在 card 里加一行“保存到”：directory() 这个文件夹，和用 setDirectory() 更改它的按钮。dialogTitle 是选文件夹的
// 对话框的标题。返回显示文件夹的标签，它在这一行里。
QLabel *addDirectory(Card *card, const QString &dialogTitle, QString (*directory)(),
                     void (*setDirectory)(const QString &));
// 在 page 上面放标题、右边的按钮和一段说明，返回这一部分的布局。没有按钮时 button 为空，没有说明时 detail 为空。
// 其他内容加在 page->layout() 里，排在下面。
QVBoxLayout *createHeader(QWidget *page, const QString &title, QPushButton *button, const QString &detail = {});

} // namespace stasis::settings
