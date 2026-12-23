#pragma once

#include <QSize>
#include <QString>

#include <memory>

class QByteArray;
class QImage;

namespace stasis::recording {

// 把录到的画面和声音边录边写进文件。时间从第一帧算起，单位是毫秒，每一帧都比前一帧晚。
class FrameWriter {
public:
    virtual ~FrameWriter() = default;
    virtual void addFrame(const QImage &frame, qint64 time) = 0;
    // packet 是一个 Opus 数据包，见 platform::RecordingHandlers。
    virtual void addSound(const QByteArray &packet, qint64 time) = 0;
    // 所有画面都到了，写完文件。返回文件是不是完整的。
    virtual bool finish() = 0;
};

// 新建一个循环播放的 GIF 文件。
std::unique_ptr<FrameWriter> createGifWriter(const QString &path, const QSize &size);

// 新建一个 WebM 文件，画面编码成 AV1。hasSound 表示会有声音。
std::unique_ptr<FrameWriter> createWebmWriter(const QString &path, const QSize &size, int framesPerSecond,
                                              bool hasSound);

} // namespace stasis::recording
