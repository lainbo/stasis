#pragma once

#include <QList>
#include <QStringList>

class QRegularExpression;

namespace stasis {

// 用户自己写的智能打码规则，保存在 QSettings 里。每条是一个 PCRE 正则表达式，不区分大小写。

// 告诉用户怎么写的例子，没有改过规则时用的也是它。
const QString &exampleMosaicRule();

QStringList mosaicRules();
void setMosaicRules(const QStringList &rules);

// 用来匹配文字的规则，写错的不算。
QList<QRegularExpression> mosaicPatterns();

// 说明 rule 哪里写错了，或者哪里多半不是用户想要的。没有问题时为空。
QString problemWithMosaicRule(const QString &rule);

} // namespace stasis
