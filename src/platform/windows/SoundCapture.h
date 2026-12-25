#pragma once

#include "platform/RecordingClock.h"
#include "platform/SoundMixer.h"

#include <windows.h>

#include <audioclient.h>
#include <winrt/base.h>

#include <mutex>
#include <thread>
#include <vector>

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
    ~SoundCapture();

    // 把上次调用以后收到的声音混进 mixer，开始之前和暂停期间的丢掉。clock 用 systemTime() 的单位。
    void readInto(SoundMixer &mixer, const RecordingClock &clock);

private:
    // 系统一次送来的声音。
    struct Packet {
        qint64 time;
        std::vector<float> samples;
    };

    // 一直取走系统送来的声音，在 m_thread 里运行。
    void collect();

    bool m_isMicrophone;
    winrt::com_ptr<IAudioClient> m_client;
    winrt::com_ptr<IAudioCaptureClient> m_capture;
    WORD m_channels = 2;
    SoundMixer::Source m_source;
    // 停止取声音。
    winrt::handle m_stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    // 保护下面两项。
    std::mutex m_mutex;
    std::vector<Packet> m_packets;
    // 取声音时出的错，之后不再有声音。
    HRESULT m_error = S_OK;
    std::thread m_thread;
};

// 系统给声音标时间用的时钟，单位是 100 纳秒。
qint64 systemTime();

} // namespace stasis::platform
