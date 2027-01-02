#pragma once

#include <QList>
#include <QString>

namespace stasis::ui {

// 一种界面语言，来自 translations/ 里的一个文件。
struct Language {
    // 语言标签，也是文件名，比如 zh-Hans。
    QString tag;
    // 这种语言自己的名字。
    QString name;
};

QList<Language> languages();

// 用户选的语言标签，会保存下来。为空时跟随系统。
QString savedLanguage();
// 保存用户选的语言，马上生效：之后的 tr() 都是新的语言，每个窗口都会收到 QEvent::LanguageChange。
void setLanguage(const QString &tag);
// 换成保存的语言，启动时在显示任何文字之前调用。
void applySavedLanguage();

} // namespace stasis::ui
