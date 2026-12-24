#include "platform/windows/Mp4Writer.h"

#include "platform/SoundMixer.h"

#include <codecapi.h>
#include <d3d11_4.h>
#include <mfapi.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace stasis::platform {

namespace {

// 画质从 0 到 100，再高时文件大很多，看不出更清楚。
constexpr UINT32 kVideoQuality = 60;
// 画面不变时关键帧占大部分体积，间隔越长文件越小，拖动进度条时也仍然够快。
constexpr UINT32 kKeyFrameSeconds = 10;
// 显卡的编码器处理不了太小的画面，要到写完时才报错，各家的限制也不一样。这么小时用处理器编码也很快。
constexpr int kMinHardwareSide = 256;
constexpr UINT32 kAacBytesPerSecond = 16000;
constexpr UINT32 kChannels = 2;
constexpr qint64 kSecond = 10'000'000;

// 启动以后不关闭。反复启动和关闭时，每次有三十多个系统句柄不会释放。
void startMediaFoundation()
{
    [[maybe_unused]] static const bool isStarted = [] {
        winrt::check_hresult(MFStartup(MF_VERSION));
        return true;
    }();
}

winrt::com_ptr<IMFMediaType> createType(const GUID &major, const GUID &subtype)
{
    winrt::com_ptr<IMFMediaType> type;
    winrt::check_hresult(MFCreateMediaType(type.put()));
    winrt::check_hresult(type->SetGUID(MF_MT_MAJOR_TYPE, major));
    winrt::check_hresult(type->SetGUID(MF_MT_SUBTYPE, subtype));
    return type;
}

winrt::com_ptr<IMFAttributes> createAttributes(std::initializer_list<std::pair<GUID, UINT32>> values)
{
    winrt::com_ptr<IMFAttributes> attributes;
    winrt::check_hresult(MFCreateAttributes(attributes.put(), UINT32(values.size())));
    for (const auto &[key, value] : values)
        winrt::check_hresult(attributes->SetUINT32(key, value));
    return attributes;
}

void setValues(const winrt::com_ptr<IMFMediaType> &type, std::initializer_list<std::pair<GUID, UINT32>> values)
{
    for (const auto &[key, value] : values)
        winrt::check_hresult(type->SetUINT32(key, value));
}

winrt::com_ptr<IMFMediaType> createVideoType(const GUID &subtype, const QSize &size, int framesPerSecond)
{
    const auto type = createType(MFMediaType_Video, subtype);
    winrt::check_hresult(MFSetAttributeSize(type.get(), MF_MT_FRAME_SIZE, UINT32(size.width()), UINT32(size.height())));
    winrt::check_hresult(MFSetAttributeRatio(type.get(), MF_MT_FRAME_RATE, UINT32(framesPerSecond), 1));
    winrt::check_hresult(MFSetAttributeRatio(type.get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1));
    setValues(type,
              {{MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive},
               {MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709},
               {MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_sRGB}});
    return type;
}

// 让显卡把画面从 RGB 转换成编码用的格式，录整块 5K 屏幕时处理器占用少一半。
// 没有这个功能的显卡（比如虚拟机里的）由处理器转换。
void convertWithGraphicsCard(const winrt::com_ptr<IMFAttributes> &attributes)
{
    winrt::com_ptr<ID3D11Device> device;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT, nullptr, 0,
                                 D3D11_SDK_VERSION, device.put(), nullptr, nullptr)))
        return;
    // 编码时有几个线程同时用它。
    device.as<ID3D11Multithread>()->SetMultithreadProtected(TRUE);
    UINT token = 0;
    winrt::com_ptr<IMFDXGIDeviceManager> manager;
    winrt::check_hresult(MFCreateDXGIDeviceManager(&token, manager.put()));
    winrt::check_hresult(manager->ResetDevice(device.get(), token));
    winrt::check_hresult(attributes->SetUnknown(MF_SINK_WRITER_D3D_MANAGER, manager.get()));
}

} // namespace

Mp4Writer::Mp4Writer(const QString &path, const QSize &size, int framesPerSecond, bool hasSound)
    : m_size(size)
    , m_frameTime(kSecond / framesPerSecond)
{
    startMediaFoundation();
    const auto attributes = createAttributes(
        {{MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, std::min(size.width(), size.height()) >= kMinHardwareSide}});
    // 索引写在文件末尾，有的网站要下载完才能播放。系统把它移到开头的选项会写坏文件。
    winrt::check_hresult(attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4));
    convertWithGraphicsCard(attributes);
    winrt::check_hresult(MFCreateSinkWriterFromURL(reinterpret_cast<const wchar_t *>(path.utf16()), nullptr,
                                                   attributes.get(), m_writer.put()));
    addVideo(framesPerSecond);
    if (hasSound)
        addAudio();
    winrt::check_hresult(m_writer->BeginWriting());
}

void Mp4Writer::addVideo(int framesPerSecond)
{
    const auto output = createVideoType(MFVideoFormat_H264, m_size, framesPerSecond);
    setValues(output,
              {// 固定画质时不用它，但是一定要有。
               {MF_MT_AVG_BITRATE, 20'000'000},
               {MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_High},
               {MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709},
               {MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235}});
    winrt::check_hresult(m_writer->AddStream(output.get(), &m_videoStream));

    const auto input = createVideoType(MFVideoFormat_RGB32, m_size, framesPerSecond);
    // 不写明时，系统认为画面是从最下面一行开始放的。
    setValues(input,
              {{MF_MT_DEFAULT_STRIDE, UINT32(m_size.width() * 4)}, {MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_0_255}});
    const auto encoder = createAttributes({
        {CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality},
        {CODECAPI_AVEncCommonQuality, kVideoQuality},
        {CODECAPI_AVEncMPVGOPSize, kKeyFrameSeconds * UINT32(framesPerSecond)},
        // 每一帧只参考前面的，否则声音和画面会差一帧。
        {CODECAPI_AVEncMPVDefaultBPictureCount, 0},
    });
    winrt::check_hresult(m_writer->SetInputMediaType(m_videoStream, input.get(), encoder.get()));
}

void Mp4Writer::addAudio()
{
    constexpr UINT32 blockSize = kChannels * sizeof(float);
    const auto output = createType(MFMediaType_Audio, MFAudioFormat_AAC);
    setValues(output,
              {{MF_MT_AUDIO_BITS_PER_SAMPLE, 16},
               {MF_MT_AUDIO_SAMPLES_PER_SECOND, SoundMixer::kSampleRate},
               {MF_MT_AUDIO_NUM_CHANNELS, kChannels},
               {MF_MT_AUDIO_AVG_BYTES_PER_SECOND, kAacBytesPerSecond}});
    winrt::check_hresult(m_writer->AddStream(output.get(), &m_audioStream));

    const auto input = createType(MFMediaType_Audio, MFAudioFormat_Float);
    setValues(input,
              {{MF_MT_AUDIO_BITS_PER_SAMPLE, 32},
               {MF_MT_AUDIO_SAMPLES_PER_SECOND, SoundMixer::kSampleRate},
               {MF_MT_AUDIO_NUM_CHANNELS, kChannels},
               {MF_MT_AUDIO_BLOCK_ALIGNMENT, blockSize},
               {MF_MT_AUDIO_AVG_BYTES_PER_SECOND, blockSize * SoundMixer::kSampleRate}});
    winrt::check_hresult(m_writer->SetInputMediaType(m_audioStream, input.get(), nullptr));
}

QImage Mp4Writer::newFrame()
{
    m_frame = nullptr;
    winrt::check_hresult(MFCreateMemoryBuffer(DWORD(m_size.width() * m_size.height() * 4), m_frame.put()));
    BYTE *pixels = nullptr;
    winrt::check_hresult(m_frame->Lock(&pixels, nullptr, nullptr));
    return {pixels, m_size.width(), m_size.height(), qsizetype(m_size.width()) * 4, QImage::Format_RGB32};
}

void Mp4Writer::addFrame(qint64 time)
{
    winrt::check_hresult(m_frame->Unlock());
    write(m_videoStream, m_frame, DWORD(m_size.width() * m_size.height() * 4), time, m_frameTime);
}

void Mp4Writer::addSound(const std::vector<float> &samples, qint64 time)
{
    const auto byteCount = DWORD(samples.size() * sizeof(float));
    winrt::com_ptr<IMFMediaBuffer> buffer;
    winrt::check_hresult(MFCreateMemoryBuffer(byteCount, buffer.put()));
    BYTE *data = nullptr;
    winrt::check_hresult(buffer->Lock(&data, nullptr, nullptr));
    std::memcpy(data, samples.data(), byteCount);
    winrt::check_hresult(buffer->Unlock());
    write(m_audioStream, buffer, byteCount, time,
          qint64(samples.size()) / kChannels * kSecond / SoundMixer::kSampleRate);
}

void Mp4Writer::write(DWORD stream, const winrt::com_ptr<IMFMediaBuffer> &buffer, DWORD byteCount, qint64 time,
                      qint64 duration)
{
    winrt::check_hresult(buffer->SetCurrentLength(byteCount));
    winrt::com_ptr<IMFSample> sample;
    winrt::check_hresult(MFCreateSample(sample.put()));
    winrt::check_hresult(sample->AddBuffer(buffer.get()));
    winrt::check_hresult(sample->SetSampleTime(time));
    winrt::check_hresult(sample->SetSampleDuration(duration));
    winrt::check_hresult(m_writer->WriteSample(stream, sample.get()));
}

void Mp4Writer::finish()
{
    winrt::check_hresult(m_writer->Finalize());
}

} // namespace stasis::platform
