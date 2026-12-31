#pragma once

#include <QRectF>
#include <QSize>
#include <QString>

#include <functional>
#include <memory>

class QByteArray;
class QImage;

namespace stasis::platform {

// 画面不变时关键帧占大部分体积，间隔越长文件越小，拖动进度条时也仍然够快。
inline constexpr int kKeyFrameSeconds = 10;
// 每秒多少位。Opus 用 AAC 一半的码率就有差不多的音质。
inline constexpr int kOpusBitRate = 64000;

struct RecordingOptions {
    // 要录的范围，全局坐标系里的逻辑像素，不能跨显示器。
    QRectF area;
    // 录出来的画面有多少像素，宽和高都是偶数。
    QSize size;
    int framesPerSecond = 0;
    // 录下电脑播放的声音和麦克风的声音，两个都录时混在一起。
    bool systemAudio = false;
    bool microphone = false;
    // 把画面和声音编码成 MP4，写进这个文件。为空时不写，由 onFrame 和 onSound 处理。
    QString mp4Path;
};

struct RecordingHandlers {
    // 每隔一帧的时间调用一次，画面没有变化时也调用。frame 是现在的画面，不透明，颜色是 sRGB，带有鼠标指针。
    // 在上面画的内容会写进 MP4。time 从第一帧算起，单位是毫秒。
    std::function<void(QImage &frame, qint64 time)> onFrame;
    // 不写 MP4 时，声音编码成 Opus（48 kHz、双声道），每次一个 20 毫秒的数据包。
    std::function<void(const QByteArray &packet, qint64 time)> onSound;
    // 录制被系统停止，参数是原因。之后不再有画面，仍然要调用 finish()。
    std::function<void(const QString &reason)> onStopped;
};

// 正在进行的录屏，销毁时停止，之后不再调用回调。onFrame 和 onSound 在同一个后台线程里调用，其他的在主线程。
class ScreenRecording {
public:
    virtual ~ScreenRecording() = default;
    // 暂停时没有画面和声音，时间也停下，继续以后接着往下走。
    virtual void setPaused(bool paused) = 0;
    // 停止录制，写完 MP4 以后调用 done，参数是失败的原因，成功时为空。没有录到画面也算失败。
    // 调用 done 之前 onFrame 和 onSound 已经停下。可以在 done 里销毁这个对象。
    virtual void finish(std::function<void(const QString &error)> done) = 0;
};

// 录下屏幕上的一块范围，本程序的窗口里只录贴图和设置这类普通窗口。
std::unique_ptr<ScreenRecording> startScreenRecording(const RecordingOptions &options, RecordingHandlers handlers);

// 剩下的空间少于这么多就不再录。每秒检查一次，留出这一秒里要写的。
inline constexpr qint64 kReservedSpace = 200 * 1024 * 1024;

// 磁盘还有没有地方，能把录进 path 的内容接着录下去并写完。
bool hasRoomToRecord(const QString &path);

bool hasMicrophoneAccess();

// 申请使用麦克风，第一次由系统询问用户。done 在主线程调用，参数是有没有得到允许。
void requestMicrophoneAccess(std::function<void(bool granted)> done);

// 打开系统设置里麦克风的权限页面。
void openMicrophoneSettings();

} // namespace stasis::platform
