#include "platform/ScreenRecording.h"

#include "platform/RecordingClock.h"
#include "platform/Translation.h"
#include "platform/windows/Displays.h"
#include "platform/windows/Mp4Writer.h"
#include "platform/windows/ScreenContent.h"
#include "platform/windows/SoundCapture.h"
#include "platform/windows/WinRtError.h"
#include "platform/windows/WorkerCom.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QStorageInfo>
#include <QUrl>

#include <d2d1_1.h>
#include <dwmapi.h>
#include <opus.h>
#include <winrt/Windows.Devices.Enumeration.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

namespace stasis::platform {

namespace {

// 和 systemTime() 的单位一样。
constexpr qint64 kSecond = 10'000'000;
constexpr qint64 kMillisecond = kSecond / 1000;
// 声音送来得比画面晚，等这么久再混合。
constexpr qint64 kSoundDelay = kSecond / 2;
// 一个 Opus 数据包有 20 毫秒。
constexpr int kOpusPacketFrames = SoundMixer::kSampleRate / 50;
// 官方文档建议的缓冲大小，比实际的数据包大很多。
constexpr int kMaxOpusPacketSize = 4000;

// 从截到的画面里取出录制的范围，缩放成录制的大小。
class FrameReader {
public:
    // source 是显示器里的一块，单位是物理像素。
    FrameReader(const QRectF &source, const QSize &size)
        : m_source(
              D2D1::RectF(float(source.left()), float(source.top()), float(source.right()), float(source.bottom())))
        , m_size(size)
        , m_interpolation(source.size().toSize() == size ? D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR
                                                         : D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC)
    {
        const auto device = graphicsDevice();
        winrt::com_ptr<ID2D1Factory1> factory;
        winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory.put()));
        winrt::com_ptr<ID2D1Device> drawingDevice;
        winrt::check_hresult(factory->CreateDevice(device.as<IDXGIDevice>().get(), drawingDevice.put()));
        winrt::check_hresult(drawingDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, m_context.put()));

        const D3D11_TEXTURE2D_DESC description{
            .Width = UINT(size.width()),
            .Height = UINT(size.height()),
            .MipLevels = 1,
            .ArraySize = 1,
            .Format = DXGI_FORMAT_B8G8R8A8_UNORM,
            .SampleDesc = {.Count = 1},
            .BindFlags = D3D11_BIND_RENDER_TARGET,
        };
        winrt::check_hresult(device->CreateTexture2D(&description, nullptr, m_target.put()));
        m_context->SetTarget(bitmapOf(m_target, D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW).get());
    }

    QImage read(const CapturedFrame &frame)
    {
        const auto bitmap = bitmapOf(textureOf(frame), D2D1_BITMAP_OPTIONS_NONE);
        m_context->BeginDraw();
        m_context->DrawBitmap(bitmap.get(), D2D1::RectF(0, 0, float(m_size.width()), float(m_size.height())), 1,
                              m_interpolation, m_source);
        winrt::check_hresult(m_context->EndDraw());
        return readPixels(m_target, {{}, m_size});
    }

private:
    winrt::com_ptr<ID2D1Bitmap1> bitmapOf(const winrt::com_ptr<ID3D11Texture2D> &texture, D2D1_BITMAP_OPTIONS options)
    {
        const auto properties =
            D2D1::BitmapProperties1(options, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
        winrt::com_ptr<ID2D1Bitmap1> bitmap;
        winrt::check_hresult(
            m_context->CreateBitmapFromDxgiSurface(texture.as<IDXGISurface>().get(), properties, bitmap.put()));
        return bitmap;
    }

    D2D1_RECT_F m_source;
    QSize m_size;
    D2D1_INTERPOLATION_MODE m_interpolation;
    winrt::com_ptr<ID2D1DeviceContext> m_context;
    winrt::com_ptr<ID3D11Texture2D> m_target;
};

// 把声音编码成 Opus 数据包。
class OpusPacketizer {
public:
    explicit OpusPacketizer(std::function<void(const QByteArray &, qint64)> onPacket)
        : m_onPacket(std::move(onPacket))
        // 参数都是固定的，不会失败。
        , m_encoder(opus_encoder_create(SoundMixer::kSampleRate, 2, OPUS_APPLICATION_AUDIO, nullptr))
    {
        opus_encoder_ctl(m_encoder, OPUS_SET_BITRATE(kOpusBitRate));
    }

    ~OpusPacketizer() { opus_encoder_destroy(m_encoder); }

    // 凑不满一个数据包的留到下一次。
    void add(const std::vector<float> &samples)
    {
        m_samples.insert(m_samples.end(), samples.begin(), samples.end());
        constexpr size_t packetSamples = size_t(kOpusPacketFrames) * 2;
        size_t used = 0;
        for (; m_samples.size() - used >= packetSamples; used += packetSamples) {
            QByteArray packet(kMaxOpusPacketSize, Qt::Uninitialized);
            packet.truncate(opus_encode_float(m_encoder, m_samples.data() + used, kOpusPacketFrames,
                                              reinterpret_cast<uchar *>(packet.data()), kMaxOpusPacketSize));
            m_onPacket(packet, m_packetCount++ * kOpusPacketFrames * 1000 / SoundMixer::kSampleRate);
        }
        m_samples.erase(m_samples.begin(), m_samples.begin() + qptrdiff(used));
    }

private:
    std::function<void(const QByteArray &, qint64)> m_onPacket;
    OpusEncoder *m_encoder;
    std::vector<float> m_samples;
    qint64 m_packetCount = 0;
};

// 主线程和录制的线程共用的状态。
struct State {
    RecordingOptions options;
    RecordingHandlers handlers;
    // 停止录制。
    winrt::handle stop{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    // 有新画面。停止截取以后可能还会通知。
    winrt::handle arrived{CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    std::atomic<bool> isCanceled = false;
    std::atomic<bool> isPaused = false;
    // 以下在主线程用。已经调用过 finish() 时不再报告停止。
    bool isEnding = false;
    std::function<void(const QString &)> done;
};

// 录制的过程，都在同一个后台线程里。出错时抛出 winrt::hresult_error。
class Recorder {
public:
    explicit Recorder(const std::shared_ptr<State> &state)
        : m_state(state)
        , m_options(state->options)
    {
    }

    // 一直录到要求停止。
    void record(const Display &display)
    {
        const bool hasSound = m_options.systemAudio || m_options.microphone;
        if (!m_options.mp4Path.isEmpty())
            m_writer.emplace(m_options.mp4Path, m_options.size, m_options.framesPerSecond, hasSound);
        else if (hasSound)
            m_opus.emplace(m_state->handlers.onSound);
        if (m_options.systemAudio)
            m_sounds.emplace_back(SoundCapture::Kind::System);
        if (m_options.microphone)
            m_sounds.emplace_back(SoundCapture::Kind::Microphone);

        const QPointF origin = display.pixels.topLeft();
        FrameReader reader(
            QRectF((m_options.area.topLeft() - origin) * display.scale, m_options.area.size() * display.scale),
            m_options.size);
        // 普通的定时器会晚十几毫秒。
        const winrt::handle timer(
            CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS));
        winrt::check_bool(bool(timer));
        const auto wakeAfter = [&timer](qint64 time) {
            // 负数表示从现在开始过多久。
            LARGE_INTEGER delay;
            delay.QuadPart = -time;
            winrt::check_bool(SetWaitableTimer(timer.get(), &delay, 0, nullptr, nullptr, FALSE));
        };

        // 等桌面重画一次，画面里才没有本程序的窗口。
        DwmFlush();
        MonitorCapture capture(display.handle, true, [state = m_state] { SetEvent(state->arrived.get()); });
        const HANDLE events[]{m_state->stop.get(), timer.get(), m_state->arrived.get()};
        while (true) {
            const DWORD event = WaitForMultipleObjects(DWORD(std::size(events)), events, FALSE, INFINITE);
            if (event == WAIT_OBJECT_0) {
                if (m_lastFrame >= 0)
                    readSounds();
                return;
            }
            capture.update();
            // 第一张画面一到就开始，之后每隔一帧的时间取一次。
            if (event != WAIT_OBJECT_0 + 1 && m_lastFrame >= 0)
                continue;
            if (capture.isClosed())
                throw winrt::hresult_error(E_FAIL, winrt::hstring(tr("screen.missing").toStdWString()));
            // 在该送出画面的时刻暂停和继续，前后两帧的间隔才和平时一样。
            if (m_state->isPaused) {
                if (m_clock.isRunning())
                    m_clock.pause(systemTime());
                // 暂停时声音还在送来，一直丢掉才不会越积越多。
                readSounds();
                wakeAfter(timeOf(1));
                continue;
            }
            if (capture.hasFrame())
                m_screen = reader.read(capture.takeFrame());
            if (m_screen.isNull())
                continue;
            sendFrame();
            // 自动重复的定时器只能隔整数毫秒，画面每隔几秒会卡一下，所以每一帧都重新定时。
            wakeAfter(std::max(timeOf(m_lastFrame + 1) - m_clock.at(systemTime()), qint64(0)));
        }
    }

    // 写完文件，返回失败的原因。
    QString finish()
    {
        if (m_lastFrame < 0)
            return tr("recording.failed.nothing");
        writeSoundUntil(timeOf(m_lastFrame + 1));
        if (m_writer)
            m_writer->finish();
        return {};
    }

private:
    // 第几帧的时间，从第一帧算起。
    qint64 timeOf(qint64 frame) const { return frame * kSecond / m_options.framesPerSecond; }

    // 把现在的画面复制一份，让 onFrame 在上面画，再写进文件。
    void sendFrame()
    {
        const qint64 now = systemTime();
        if (!m_clock.isRunning())
            m_clock.start(now);
        readSounds();
        writeSoundUntil(m_clock.at(now - kSoundDelay));

        // 处理得慢时跳过几帧。
        m_lastFrame = qRound64(double(m_clock.at(now)) * m_options.framesPerSecond / kSecond);
        QImage frame = m_writer ? m_writer->newFrame() : QImage(m_options.size, QImage::Format_RGB32);
        std::memcpy(frame.bits(), m_screen.constBits(), size_t(frame.sizeInBytes()));
        m_state->handlers.onFrame(frame, timeOf(m_lastFrame) / kMillisecond);
        if (m_writer)
            m_writer->addFrame(timeOf(m_lastFrame));
    }

    void readSounds()
    {
        for (SoundCapture &sound : m_sounds)
            sound.readInto(m_mixer, m_clock);
    }

    // 把 time 以前混合好的声音写进文件。
    void writeSoundUntil(qint64 time)
    {
        const qint64 start = m_mixer.start();
        const qint64 frames = time * SoundMixer::kSampleRate / kSecond - start;
        if (m_sounds.empty() || frames <= 0)
            return;
        const std::vector<float> samples = m_mixer.take(frames);
        if (m_writer)
            m_writer->addSound(samples, start * kSecond / SoundMixer::kSampleRate);
        else
            m_opus->add(samples);
    }

    std::shared_ptr<State> m_state;
    const RecordingOptions &m_options;
    // 写 MP4 时才有。
    std::optional<Mp4Writer> m_writer;
    // 不写 MP4、要录声音时才有。
    std::optional<OpusPacketizer> m_opus;
    std::deque<SoundCapture> m_sounds;
    SoundMixer m_mixer;
    // 屏幕现在的画面。
    QImage m_screen;
    // 用 systemTime() 的单位。
    RecordingClock m_clock;
    // 最后一帧是第几帧，还没有画面时是 -1。
    qint64 m_lastFrame = -1;
};

class DisplayRecording : public ScreenRecording {
public:
    DisplayRecording(const Display &display, const RecordingOptions &options, RecordingHandlers handlers)
        : m_state(std::make_shared<State>(options, std::move(handlers)))
        , m_thread([state = m_state, display] { run(state, display); })
    {
    }

    ~DisplayRecording() override
    {
        m_state->isCanceled = true;
        SetEvent(m_state->stop.get());
        m_thread.join();
    }

    void setPaused(bool paused) override { m_state->isPaused = paused; }

    void finish(std::function<void(const QString &)> done) override
    {
        m_state->isEnding = true;
        m_state->done = std::move(done);
        SetEvent(m_state->stop.get());
    }

private:
    static void run(const std::shared_ptr<State> &state, const Display &display)
    {
        prepareWorkerCom();
        Recorder recorder(state);
        try {
            recorder.record(display);
        } catch (const winrt::hresult_error &error) {
            report(state, [state, reason = reasonOf(error)] {
                if (!std::exchange(state->isEnding, true))
                    state->handlers.onStopped(reason);
            });
            WaitForSingleObject(state->stop.get(), INFINITE);
        }
        if (state->isCanceled)
            return;
        QString error;
        try {
            error = recorder.finish();
        } catch (const winrt::hresult_error &failure) {
            error = reasonOf(failure);
        }
        report(state, [state, error] { state->done(error); });
    }

    // 在主线程调用 callback，已经取消时不调用。
    static void report(const std::shared_ptr<State> &state, std::function<void()> callback)
    {
        QMetaObject::invokeMethod(qApp, [state, callback = std::move(callback)] {
            if (!state->isCanceled)
                callback();
        });
    }

    OwnWindowHider m_hider{false};
    std::shared_ptr<State> m_state;
    std::thread m_thread;
};

} // namespace

std::unique_ptr<ScreenRecording> startScreenRecording(const RecordingOptions &options, RecordingHandlers handlers)
{
    const QScreen *screen = QGuiApplication::screenAt(options.area.center().toPoint());
    const Display display = displayOf(screen->nativeInterface<QNativeInterface::QWindowsScreen>()->handle());
    return std::make_unique<DisplayRecording>(display, options, std::move(handlers));
}

bool hasRoomToRecord(const QString &path)
{
    const QStorageInfo disk(QFileInfo(path).path());
    // 查不到时照常录。
    return !disk.isValid() || disk.bytesAvailable() > kReservedSpace;
}

bool hasMicrophoneAccess()
{
    using namespace winrt::Windows::Devices::Enumeration;
    const auto access = DeviceAccessInformation::CreateFromDeviceClass(DeviceClass::AudioCapture).CurrentStatus();
    return access != DeviceAccessStatus::DeniedByUser && access != DeviceAccessStatus::DeniedBySystem;
}

// 系统不会询问，只能由用户自己到设置里打开。
void requestMicrophoneAccess(std::function<void(bool)> done)
{
    done(false);
}

void openMicrophoneSettings()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("ms-settings:privacy-microphone")));
}

} // namespace stasis::platform
