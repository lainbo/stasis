#pragma once

class QString;

namespace stasis::output {

// 弹出保存对话框，从上次保存的文件夹开始。用户取消时返回空。filter 里可以有几种格式，用“;;”隔开，
// 这时 selectedFilter 是先选中的一种，返回时是用户选的。
QString askSavePath(const QString &title, const QString &fileName, const QString &filter,
                    QString *selectedFilter = nullptr);

// 提示没能写入 path。
void showSaveError(const QString &title, const QString &path);

} // namespace stasis::output
