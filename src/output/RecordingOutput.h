#pragma once

class QString;

namespace stasis::output {

// 录制时用的文件，suffix 是扩展名。放在系统的临时文件夹里，系统会清理很久没用的文件。
QString newRecordingPath(const QString &suffix);

// 复制 path 这个文件，可以粘贴到聊天软件或访达里。
void copyFile(const QString &path);

// 录好以后保存到哪个文件夹，默认是系统的“影片”文件夹。
QString recordingDirectory();
void setRecordingDirectory(const QString &directory);

// 把录好的 path 移到 recordingDirectory()，返回新的位置。没能写入时提示原因，让用户另选位置，
// 用户取消时返回空。
QString saveRecording(const QString &path);

} // namespace stasis::output
