#pragma once

#include <QImage>
#include <QString>

#include <windows.h>

#include <vector>

#include <mfidl.h>
#include <mfreadwrite.h>
#include <winrt/base.h>

namespace stasis::platform {

// 把画面编码成 H.264、声音编码成 AAC，写进 MP4 文件。时间从第一帧算起，单位是 100 纳秒。
// 出错时抛出 winrt::hresult_error。没有调用 finish() 就销毁时，留下的文件不完整。
class Mp4Writer {
public:
    Mp4Writer(const QString &path, const QSize &size, int framesPerSecond, bool hasSound);

    // 放下一帧画面的内存，画好以后调用 addFrame() 写进文件。
    QImage newFrame();
    void addFrame(qint64 time);
    // 左右声道交错的 48 kHz 声音。
    void addSound(const std::vector<float> &samples, qint64 time);
    void finish();

private:
    void addVideo(int framesPerSecond);
    void addAudio();
    void write(DWORD stream, const winrt::com_ptr<IMFMediaBuffer> &buffer, DWORD byteCount, qint64 time,
               qint64 duration);

    QSize m_size;
    qint64 m_frameTime;
    winrt::com_ptr<IMFSinkWriter> m_writer;
    DWORD m_videoStream = 0;
    DWORD m_audioStream = 0;
    winrt::com_ptr<IMFMediaBuffer> m_frame;
};

} // namespace stasis::platform
