#include "platform/windows/SoundCapture.h"

#include <QCoreApplication>

// 让下面的头文件定义 DEVINTERFACE_AUDIO_CAPTURE，系统的库里没有。
#include <initguid.h>

#include <mmdeviceapi.h>

#include <audioclientactivationparams.h>
#include <mmreg.h>

#include <vector>

namespace stasis::platform {

namespace {

// 编码跟不上时，声音最多在系统里等这么久，单位是 100 纳秒。
constexpr REFERENCE_TIME kBufferTime = 20'000'000;
constexpr qint64 kSecond = 10'000'000;

class ActivationHandler
    : public winrt::implements<ActivationHandler, IActivateAudioInterfaceCompletionHandler, IAgileObject> {
public:
    HRESULT __stdcall ActivateCompleted(IActivateAudioInterfaceAsyncOperation *) noexcept override
    {
        SetEvent(m_done.get());
        return S_OK;
    }
    void wait() const { WaitForSingleObject(m_done.get(), INFINITE); }

private:
    winrt::handle m_done{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
};

winrt::com_ptr<IAudioClient> activate(const wchar_t *device, PROPVARIANT *parameters)
{
    const auto handler = winrt::make_self<ActivationHandler>();
    winrt::com_ptr<IActivateAudioInterfaceAsyncOperation> operation;
    winrt::check_hresult(
        ActivateAudioInterfaceAsync(device, __uuidof(IAudioClient), parameters, handler.get(), operation.put()));
    handler->wait();
    HRESULT result = S_OK;
    winrt::com_ptr<::IUnknown> client;
    winrt::check_hresult(operation->GetActivateResult(&result, client.put()));
    winrt::check_hresult(result);
    return client.as<IAudioClient>();
}

winrt::com_ptr<IAudioClient> activateSystemSound()
{
    AUDIOCLIENT_ACTIVATION_PARAMS parameters{
        .ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK,
        .ProcessLoopbackParams = {GetCurrentProcessId(), PROCESS_LOOPBACK_MODE_EXCLUDE_TARGET_PROCESS_TREE},
    };
    PROPVARIANT variant{};
    variant.vt = VT_BLOB;
    variant.blob = {sizeof(parameters), reinterpret_cast<BYTE *>(&parameters)};
    return activate(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, &variant);
}

winrt::com_ptr<IAudioClient> activateMicrophone()
{
    const auto devices = winrt::create_instance<IMMDeviceEnumerator>(__uuidof(MMDeviceEnumerator));
    winrt::com_ptr<IMMDevice> device;
    if (devices->GetDefaultAudioEndpoint(eCapture, eConsole, device.put()) == E_NOTFOUND) {
        const QString reason =
            QCoreApplication::translate("stasis::platform", "没有找到麦克风，请接上以后再录，或者关掉“麦克风”。");
        throw winrt::hresult_error(E_NOTFOUND, winrt::hstring(reason.toStdWString()));
    }
    return activate(winrt::to_hstring(DEVINTERFACE_AUDIO_CAPTURE).c_str(), nullptr);
}

} // namespace

SoundCapture::SoundCapture(Kind kind)
    : m_isMicrophone(kind == Kind::Microphone)
    , m_client(m_isMicrophone ? activateMicrophone() : activateSystemSound())
{
    if (m_isMicrophone) {
        WAVEFORMATEX *format = nullptr;
        winrt::check_hresult(m_client->GetMixFormat(&format));
        m_channels = format->nChannels;
        CoTaskMemFree(format);
    }
    const auto blockSize = WORD(m_channels * sizeof(float));
    const WAVEFORMATEX format{
        .wFormatTag = WAVE_FORMAT_IEEE_FLOAT,
        .nChannels = m_channels,
        .nSamplesPerSec = SoundMixer::kSampleRate,
        .nAvgBytesPerSec = DWORD(blockSize) * SoundMixer::kSampleRate,
        .nBlockAlign = blockSize,
        .wBitsPerSample = 32,
    };
    const DWORD loopback = m_isMicrophone ? 0 : AUDCLNT_STREAMFLAGS_LOOPBACK;
    // 设备的采样率不是 48 kHz 时，由系统换算。
    winrt::check_hresult(
        m_client->Initialize(AUDCLNT_SHAREMODE_SHARED,
                             loopback | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY,
                             kBufferTime, 0, &format, nullptr));
    winrt::check_hresult(m_client->GetService(IID_PPV_ARGS(m_capture.put())));
    winrt::check_hresult(m_client->Start());
}

void SoundCapture::readInto(SoundMixer &mixer, qint64 start)
{
    UINT32 frames = 0;
    while (true) {
        winrt::check_hresult(m_capture->GetNextPacketSize(&frames));
        if (frames == 0)
            return;
        BYTE *data = nullptr;
        DWORD flags = 0;
        UINT64 time = 0;
        winrt::check_hresult(m_capture->GetBuffer(&data, &frames, &flags, nullptr, &time));
        // 标为静音时，里面的数据没有意义。
        const std::vector<float> silence(flags & AUDCLNT_BUFFERFLAGS_SILENT ? size_t(frames) * m_channels : 0);
        const float *samples = silence.empty() ? reinterpret_cast<const float *>(data) : silence.data();
        // 声卡可能有很多个声道，麦克风接在第一个，左右都放它。
        const float *right = m_isMicrophone ? samples : samples + 1;
        mixer.add(m_source, (qint64(time) - start) * SoundMixer::kSampleRate / kSecond, frames, samples, right,
                  m_channels);
        winrt::check_hresult(m_capture->ReleaseBuffer(frames));
    }
}

qint64 systemTime()
{
    LARGE_INTEGER frequency;
    LARGE_INTEGER count;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&count);
    // 分成整秒和零头，直接相乘会超出范围。
    return count.QuadPart / frequency.QuadPart * kSecond
        + count.QuadPart % frequency.QuadPart * kSecond / frequency.QuadPart;
}

} // namespace stasis::platform
