#include "capture/MosaicRules.h"

#include "config/Setting.h"
#include "platform/Translation.h"

#include <QRegularExpression>

#include <algorithm>

namespace stasis {

namespace {

const config::Setting<QStringList> kRules("smartMosaic/rules");

using platform::tr;

QRegularExpression patternOf(const QString &rule)
{
    return QRegularExpression(rule, QRegularExpression::CaseInsensitiveOption);
}

} // namespace

QString exampleMosaicRule()
{
    return tr("settings.mosaic.example.group");
}

QStringList mosaicRules()
{
    return kRules.saved().value_or(QStringList{exampleMosaicRule()});
}

void setMosaicRules(const QStringList &rules)
{
    kRules.save(rules);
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
        return tr("settings.mosaic.leadingStar");
    if (const QRegularExpression pattern = patternOf(rule); !pattern.isValid()) {
        const qsizetype position = std::max<qsizetype>(pattern.patternErrorOffset(), 1);
        return tr("settings.mosaic.invalid").arg(position);
    }
    // JavaScript 的写法 /…/gi。中间还有斜杠的是路径，可以这样写。
    static const QRegularExpression slashes(QStringLiteral(R"(^/(?:[^/\\]|\\.)+/[gimu]*$)"));
    if (slashes.match(rule).hasMatch())
        return tr("settings.mosaic.slashes");
    return {};
}

} // namespace stasis
