#pragma once

#include "platform/SoundMixer.h"

#include <windows.h>

#include <audioclient.h>
#include <winrt/base.h>

namespace stasis::platform {

// 正在录的一路声音，出错时抛出 winrt::hresult_error。
class SoundCapture {
public:
    enum class Kind {
        // 所有程序播放的声音，和音量大小、用哪个设备播放无关。
        System,
        // 系统现在默认的麦克风，换了以后也跟着换。
        Microphone,
    };

    explicit SoundCapture(Kind kind);

    // 把收到的声音混进 mixer。start 是第一帧画面的时间，见 systemTime()。
    void readInto(SoundMixer &mixer, qint64 start);

private:
    bool m_isMicrophone;
    winrt::com_ptr<IAudioClient> m_client;
    winrt::com_ptr<IAudioCaptureClient> m_capture;
    WORD m_channels = 2;
    SoundMixer::Source m_source;
};

// 系统给声音标时间用的时钟，单位是 100 纳秒。
qint64 systemTime();

} // namespace stasis::platform
