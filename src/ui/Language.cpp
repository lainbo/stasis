#include "ui/Language.h"

#include "config/Setting.h"

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QResource>
#include <QTranslator>
#include <QVariantHash>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <map>

namespace stasis::ui {

namespace {

const config::Setting<QString> kLanguage("language");
// 系统的语言没有翻译时，和某种语言缺了几条文字时，都用英文。
const QString kFallback = QStringLiteral("en");

QVariantHash readTexts(const QString &tag)
{
    const QResource file(QStringLiteral(":/translations/%1.json").arg(tag));
    return QJsonDocument::fromJson(file.uncompressedData()).object().toVariantHash();
}

// 每种语言的全部文字，用语言标签查。读好以后不再变，在哪个线程里都能查。
const std::map<QString, QVariantHash> &allTexts()
{
    static const std::map<QString, QVariantHash> all = [] {
        std::map<QString, QVariantHash> languages;
        for (const QString &file : QDir(QStringLiteral(":/translations")).entryList()) {
            const QString tag = QFileInfo(file).completeBaseName();
            QVariantHash texts = readTexts(kFallback);
            texts.insert(readTexts(tag));
            languages.emplace(tag, texts);
        }
        return languages;
    }();
    return all;
}

// 跟随系统时用哪种语言。用户在系统里排在前面的先找，每一种都先找完全一样的，
// 再找文字也一样的（zh-SG 用 zh-Hans），最后找只有语言一样的。
QString systemLanguage()
{
    for (const QString &tag : QLocale::system().uiLanguages()) {
        const auto closeness = [wanted = QLocale(tag)](const auto &texts) {
            // Qt 会把系统给的标签补全，例如 zh-CN 补成 zh-Hans-CN，所以不直接比较标签。
            const QLocale locale(texts.first);
            if (locale.language() != wanted.language())
                return 0;
            if (locale.script() != wanted.script())
                return 1;
            return locale.territory() == wanted.territory() ? 3 : 2;
        };
        const auto closest = std::ranges::max_element(allTexts(), {}, closeness);
        if (closeness(*closest) > 0)
            return closest->first;
    }
    return kFallback;
}

// 用键查现在的语言里的文字。截屏和录屏的后台线程也会查。
class Translator : public QTranslator {
public:
    using QTranslator::QTranslator;

    bool isEmpty() const override { return false; }

    // Qt 自己的文字这里没有，返回空，Qt 会用原来的。
    QString translate(const char *, const char *key, const char *, int) const override
    {
        return texts.load()->value(QString::fromUtf8(key)).toString();
    }

    std::atomic<const QVariantHash *> texts = &allTexts().at(kFallback);
};

} // namespace

QList<Language> languages()
{
    QList<Language> languages;
    std::ranges::transform(allTexts(), std::back_inserter(languages), [](const auto &texts) {
        return Language{texts.first, texts.second["language.name"].toString()};
    });
    return languages;
}

QString savedLanguage()
{
    return kLanguage.saved().value_or(QString());
}

void setLanguage(const QString &tag)
{
    kLanguage.save(tag);
    applySavedLanguage();
}

void applySavedLanguage()
{
    static Translator *translator = [] {
        auto *created = new Translator(qApp);
        QCoreApplication::installTranslator(created);
        return created;
    }();
    // 换回旧版本时，可能没有保存的那种语言。
    const QString saved = savedLanguage();
    translator->texts = &allTexts().at(allTexts().contains(saved) ? saved : systemLanguage());
    QEvent change(QEvent::LanguageChange);
    QCoreApplication::sendEvent(qApp, &change);
}

} // namespace stasis::ui
