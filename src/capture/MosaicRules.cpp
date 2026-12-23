#include "capture/MosaicRules.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSettings>

#include <algorithm>

namespace stasis {

namespace {

constexpr auto kRulesKey = "smartMosaic/rules";

QString tr(const char *text)
{
    return QCoreApplication::translate("stasis::MosaicRules", text);
}

QRegularExpression patternOf(const QString &rule)
{
    return QRegularExpression(rule, QRegularExpression::CaseInsensitiveOption);
}

} // namespace

const QString &exampleMosaicRule()
{
    static const QString rule = QStringLiteral(R"(工号[:：]\s*(\w+))");
    return rule;
}

QStringList mosaicRules()
{
    return QSettings().value(kRulesKey, QStringList{exampleMosaicRule()}).toStringList();
}

void setMosaicRules(const QStringList &rules)
{
    QSettings().setValue(kRulesKey, rules);
}

QList<QRegularExpression> mosaicPatterns()
{
    QList<QRegularExpression> patterns;
    for (const QString &rule : mosaicRules()) {
        if (const QRegularExpression pattern = patternOf(rule); pattern.isValid())
            patterns.append(pattern);
    }
    return patterns;
}

QString problemWithMosaicRule(const QString &rule)
{
    if (rule.startsWith(u'*'))
        return tr("不起作用：开头不能是 *，任意内容要写成 .*");
    if (const QRegularExpression pattern = patternOf(rule); !pattern.isValid()) {
        const qsizetype position = std::max<qsizetype>(pattern.patternErrorOffset(), 1);
        return tr("不起作用：第 %1 个字附近写错了，看看括号是否成对").arg(position);
    }
    // JavaScript 的写法 /…/gi。中间还有斜杠的是路径，可以这样写。
    static const QRegularExpression slashes(QStringLiteral(R"(^/(?:[^/\\]|\\.)+/[gimu]*$)"));
    if (slashes.match(rule).hasMatch())
        return tr("两边不用加 /，只写中间的部分");
    return {};
}

} // namespace stasis
