#pragma once

#include <QWidget>

namespace stasis {
class CaptureHistory;
}

namespace stasis::settings {

// 设置里的“截图”：最多记住几张以前的截图，保存时默认用哪种格式。
class CapturePage : public QWidget {
    Q_OBJECT

public:
    explicit CapturePage(CaptureHistory &history);
};

} // namespace stasis::settings
