#pragma once

#include <QLineEdit>
#include <QPointer>

class QListWidget;

namespace stasis::ui {

// 选字体的输入框。点开后列出系统默认字体和已经安装的字体，输入几个字母就能筛选。
// parent 是所在的面板，列表在面板下面展开，放不下时在上面。
class FontBox : public QLineEdit {
    Q_OBJECT

public:
    explicit FontBox(QWidget *parent);

    // 空的表示系统默认字体。不发出 familyChosen。
    void setFamily(const QString &family);

signals:
    // 展开了列表。
    void opened();
    // 用户选了一种字体。
    void familyChosen(const QString &family);

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    class List;
    struct Font {
        // 空的表示系统默认字体。
        QString family;
        // 显示的名字，有中文名时是中文名。
        QString name;
    };

    static QString shownName(const QString &family);
    void open();
    // 收起列表，恢复显示现在的字体，按键交还给展开之前接收按键的控件。
    void close();
    // 列出和 query 匹配的字体，最接近的排在最前面。
    void showMatches(const QString &query);
    // 选中列表里标出的那一项。
    void chooseCurrent();

    QString m_family;
    // 可以选的全部字体，展开列表时读取。
    QList<Font> m_fonts;
    QListWidget *m_list = nullptr;
    QPointer<QWidget> m_previousFocus;
    // 这次点击是不是刚展开列表。
    bool m_starting = false;
};

} // namespace stasis::ui
