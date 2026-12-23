#pragma once

class QString;

namespace stasis::output {

// 录制时用的文件，suffix 是扩展名。放在系统的临时文件夹里，系统会清理很久没用的文件。
QString newRecordingPath(const QString &suffix);

// 复制 path 这个文件，可以粘贴到聊天软件或访达里。
void copyFile(const QString &path);

// 弹出保存对话框，把录好的 path 移到用户选的位置。返回有没有保存，没能写入时提示原因。
bool saveRecordingWithDialog(const QString &path);

} // namespace stasis::output
