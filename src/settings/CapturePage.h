#pragma once

#include <QWidget>

namespace stasis {
class CaptureHistory;
class ScreenshotArchive;
} // namespace stasis

namespace stasis::settings {

// 设置里的“截图”：保存时要不要弹出对话框，默认用哪种格式，历史截图保留多久，截图时最多能回到前几张接着改。
class CapturePage : public QWidget {
    Q_OBJECT

public:
    CapturePage(CaptureHistory &history, ScreenshotArchive &archive);
};

} // namespace stasis::settings
