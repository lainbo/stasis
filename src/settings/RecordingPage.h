#pragma once

#include <QWidget>

namespace stasis::settings {

// 设置里的“录屏”：录好以后保存到哪个文件夹。
class RecordingPage : public QWidget {
    Q_OBJECT

public:
    RecordingPage();
};

} // namespace stasis::settings
