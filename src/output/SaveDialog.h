#pragma once

class QString;

namespace stasis::output {

// 弹出保存对话框，从上次保存的文件夹开始。用户取消时返回空。
QString askSavePath(const QString &title, const QString &fileName, const QString &filter);

// 提示没能写入 path。
void showSaveError(const QString &title, const QString &path);

} // namespace stasis::output
