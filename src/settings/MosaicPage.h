#pragma once

#include <QList>
#include <QWidget>

class QLineEdit;

namespace stasis::settings {

class Card;
class ScrollingContent;

// 设置里的“智能打码”：列出用户自己写的规则，下面说明怎么写。
class MosaicPage : public QWidget {
    Q_OBJECT

public:
    MosaicPage();

private:
    // 点了“添加规则”。
    void addRule();
    QLineEdit *addRow(const QString &rule);
    void save() const;

    ScrollingContent *m_content = nullptr;
    Card *m_card = nullptr;
    // 每条规则的输入框，从上到下。至少有一个，没有规则时是空的。
    QList<QLineEdit *> m_fields;
};

} // namespace stasis::settings
