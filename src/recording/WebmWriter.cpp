#include "recording/FrameWriter.h"

#include <QFile>
#include <QImage>
#include <QSemaphore>
#include <QThreadPool>
#include <QtMath>

#include <EbSvtAv1Enc.h>
#include <mkvmuxer/mkvmuxer.h>

#include <map>
#include <vector>

namespace stasis::recording {

namespace {

// 数字越小越清楚，文件也越大。范围是 0 到 63。
constexpr uint32_t kQuality = 42;
// 数字越小压缩得越好，编码越慢。从 9 开始，编码器不用针对文字和重复图案的压缩方法，滚动的文字会大好几倍。
constexpr int8_t kSpeed = 8;
constexpr int kKeyFrameSeconds = 10;
constexpr qint64 kNanoseconds = 1'000'000;
// 声音比画面到得晚，等这么久再按时间先后写进文件，单位是毫秒。
constexpr qint64 kReorderTime = 1000;

// 关键帧编码要花好几帧的时间，这期间的画面先排队，最多这么多张。其他帧编码得快，很快能追上。
constexpr int kMaxQueuedFrames = 10;

constexpr int kSampleRate = 48000;
constexpr int kChannels = 2;
// 解码 Opus 时开头要丢掉的样本数，和跳转后要提前解码的时间。
constexpr int kOpusPreSkip = 312;
constexpr uint64_t kOpusSeekPreRoll = 80 * kNanoseconds;

class FileWriter : public mkvmuxer::IMkvWriter {
public:
    explicit FileWriter(const QString &path)
        : m_file(path)
        , m_isOpen(m_file.open(QFile::WriteOnly))
    {
    }

    mkvmuxer::int32 Write(const void *data, mkvmuxer::uint32 size) override
    {
        return m_isOpen && m_file.write(static_cast<const char *>(data), size) == qint64(size) ? 0 : -1;
    }
    mkvmuxer::int64 Position() const override { return m_file.pos(); }
    // 文件没有打开时，写入会报告失败。
    mkvmuxer::int32 Position(mkvmuxer::int64 position) override
    {
        m_file.seek(position);
        return 0;
    }
    bool Seekable() const override { return true; }
    void ElementStartNotify(mkvmuxer::uint64, mkvmuxer::int64) override { }

private:
    QFile m_file;
    bool m_isOpen;
};

// 编码器要的 YUV 4:2:0 画面，亮度每个像素一个值，颜色每 2×2 个像素一个值。用 BT.709 的系数，亮度从 16 到 235。
class YuvFrame {
public:
    explicit YuvFrame(const QSize &size)
        : m_width(size.width())
        , m_height(size.height())
        , m_luma(size_t(m_width) * size_t(m_height))
        , m_blue(m_luma.size() / 4)
        , m_red(m_luma.size() / 4)
        , m_format{
              .luma = m_luma.data(),
              .cb = m_blue.data(),
              .cr = m_red.data(),
              .y_stride = uint32_t(m_width),
              .cr_stride = uint32_t(m_width / 2),
              .cb_stride = uint32_t(m_width / 2),
          }
    {
    }

    EbSvtIOFormat *format() { return &m_format; }
    uint32_t byteCount() const { return uint32_t(m_luma.size() * 3 / 2); }

    void fill(const QImage &image)
    {
        for (int y = 0; y < m_height; ++y) {
            const uchar *line = image.constScanLine(y);
            uint8_t *luma = m_luma.data() + size_t(y) * size_t(m_width);
            for (int x = 0; x < m_width; ++x) {
                const uchar *pixel = line + x * 4;
                luma[x] = uint8_t((11966 * pixel[2] + 40254 * pixel[1] + 4064 * pixel[0] + 1081344) >> 16);
            }
        }
        for (int y = 0; y < m_height / 2; ++y) {
            const uchar *upper = image.constScanLine(y * 2);
            const uchar *lower = image.constScanLine(y * 2 + 1);
            uint8_t *blue = m_blue.data() + size_t(y) * size_t(m_width / 2);
            uint8_t *red = m_red.data() + size_t(y) * size_t(m_width / 2);
            for (int x = 0; x < m_width / 2; ++x) {
                const int left = x * 8;
                const int b = upper[left] + upper[left + 4] + lower[left] + lower[left + 4];
                const int g = upper[left + 1] + upper[left + 5] + lower[left + 1] + lower[left + 5];
                const int r = upper[left + 2] + upper[left + 6] + lower[left + 2] + lower[left + 6];
                blue[x] = uint8_t((-6596 * r - 22189 * g + 28784 * b + 33685504) >> 18);
                red[x] = uint8_t((28784 * r - 26145 * g - 2639 * b + 33685504) >> 18);
            }
        }
    }

private:
    int m_width;
    int m_height;
    std::vector<uint8_t> m_luma;
    std::vector<uint8_t> m_blue;
    std::vector<uint8_t> m_red;
    EbSvtIOFormat m_format;
};

// 一次编码一帧，马上得到结果。
class Av1Encoder {
public:
    Av1Encoder(const QSize &size, int framesPerSecond)
        : m_frame(size)
    {
        EbSvtAv1EncConfiguration config;
        // 参数都是固定的，不会失败。
        [[maybe_unused]] EbErrorType error = svt_av1_enc_init_handle(&m_handle, &config);
        Q_ASSERT(error == EB_ErrorNone);
        config.source_width = uint32_t(size.width());
        config.source_height = uint32_t(size.height());
        config.frame_rate_numerator = uint32_t(framesPerSecond);
        config.frame_rate_denominator = 1;
        config.encoder_bit_depth = 8;
        config.enc_mode = kSpeed;
        config.qp = kQuality;
        config.intra_period_length = kKeyFrameSeconds * framesPerSecond - 1;
        // 只参考前面的画面，边录边编码；屏幕上有很多文字和重复的图案。
        config.pred_structure = LOW_DELAY;
        config.rtc = true;
        config.screen_content_mode = 1;
        // 录制的画面是 sRGB。
        config.color_primaries = EB_CICP_CP_BT_709;
        config.transfer_characteristics = EB_CICP_TC_SRGB;
        config.matrix_coefficients = EB_CICP_MC_BT_709;
        config.color_range = EB_CR_STUDIO_RANGE;
        error = svt_av1_enc_set_parameter(m_handle, &config);
        Q_ASSERT(error == EB_ErrorNone);
        error = svt_av1_enc_init(m_handle);
        Q_ASSERT(error == EB_ErrorNone);
    }

    ~Av1Encoder()
    {
        svt_av1_enc_deinit(m_handle);
        svt_av1_enc_deinit_handle(m_handle);
    }

    // WebM 的 CodecPrivate：四个字节说明编码的参数，后面是序列头。
    QByteArray description() const
    {
        EbBufferHeaderType *header = nullptr;
        svt_av1_enc_stream_header(m_handle, &header);
        const QByteArray sequence(reinterpret_cast<const char *>(header->p_buffer), header->n_filled_len);
        svt_av1_enc_stream_header_release(header);
        // 序列头的前两个字节是类型和长度，接着是 3 位的规格，第 24 位开始是 5 位的级别和 1 位的层。
        const uchar profile = uchar(sequence[2]) >> 5;
        const uchar level = uchar(sequence[5]) >> 3;
        const uchar tier = level > 7 ? uchar(sequence[5]) >> 2 & 1 : 0;
        // 最后一个 0x0c 表示 8 位、4:2:0。
        return QByteArray()
            .append(char(0x81))
            .append(char(profile << 5 | level))
            .append(char(tier << 7 | 0x0c))
            .append('\0')
            .append(sequence);
    }

    struct Packet {
        QByteArray data;
        bool isKey;
    };

    Packet encode(const QImage &image, qint64 time)
    {
        m_frame.fill(image);
        EbBufferHeaderType input{};
        input.size = sizeof(input);
        input.p_buffer = reinterpret_cast<uint8_t *>(m_frame.format());
        input.n_filled_len = m_frame.byteCount();
        input.pts = time;
        input.pic_type = EB_AV1_INVALID_PICTURE;
        svt_av1_enc_send_picture(m_handle, &input);
        EbBufferHeaderType *output = nullptr;
        svt_av1_enc_get_packet(m_handle, &output, 0);
        QByteArray data(reinterpret_cast<const char *>(output->p_buffer), output->n_filled_len);
        const bool isKey = output->pic_type == EB_AV1_KEY_PICTURE;
        svt_av1_enc_release_out_buffer(&output);
        // 每一帧开头的分隔标记在 WebM 里不需要。
        data.remove(0, 2);
        return {data, isKey};
    }

private:
    YuvFrame m_frame;
    EbComponentType *m_handle = nullptr;
};

QByteArray opusDescription()
{
    QByteArray head("OpusHead");
    const auto append = [&](quint32 value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            head.append(char(value >> (i * 8)));
    };
    // 格式的版本。
    append(1, 1);
    append(kChannels, 1);
    append(kOpusPreSkip, 2);
    append(kSampleRate, 4);
    // 音量和声道的排列都用默认的。
    append(0, 3);
    return head;
}

class WebmWriter : public FrameWriter {
public:
    WebmWriter(const QString &path, const QSize &size, int framesPerSecond, bool hasSound)
        : m_file(path)
        , m_encoder(size, framesPerSecond)
        , m_frameTime(qCeil(1000.0 / framesPerSecond))
    {
        m_segment.Init(&m_file);
        m_segment.GetSegmentInfo()->set_writing_app("Stasis");
        m_videoTrack = m_segment.AddVideoTrack(size.width(), size.height(), 0);
        auto *video = m_segment.GetTrackByNumber(m_videoTrack);
        video->set_codec_id(mkvmuxer::Tracks::kAv1CodecId);
        setDescription(video, m_encoder.description());
        // 只有一个线程，按加入的顺序处理。
        m_worker.setMaxThreadCount(1);
        m_segment.CuesTrack(m_videoTrack);
        if (!hasSound)
            return;
        m_soundTrack = m_segment.AddAudioTrack(kSampleRate, kChannels, 0);
        auto *sound = m_segment.GetTrackByNumber(m_soundTrack);
        sound->set_codec_id(mkvmuxer::Tracks::kOpusCodecId);
        sound->set_codec_delay(uint64_t(kOpusPreSkip) * 1000 * kNanoseconds / kSampleRate);
        sound->set_seek_pre_roll(kOpusSeekPreRoll);
        setDescription(sound, opusDescription());
    }

    void addFrame(const QImage &frame, qint64 time) override
    {
        m_freeSlots.acquire();
        m_worker.start([this, frame = frame.copy(), time] {
            const Av1Encoder::Packet packet = m_encoder.encode(frame, time);
            m_waiting.emplace(time, Block{packet.data, m_videoTrack, packet.isKey});
            m_end = time + m_frameTime;
            writeUntil(time - kReorderTime);
            m_freeSlots.release();
        });
    }

    void addSound(const QByteArray &packet, qint64 time) override
    {
        m_worker.start([this, packet, time] { m_waiting.emplace(time, Block{packet, m_soundTrack, true}); });
    }

    bool finish() override
    {
        m_worker.waitForDone();
        writeUntil(m_end);
        m_segment.set_duration(double(m_end));
        return m_segment.Finalize() && m_isComplete;
    }

private:
    struct Block {
        QByteArray data;
        uint64_t track;
        bool isKey;
    };

    static void setDescription(mkvmuxer::Track *track, const QByteArray &description)
    {
        track->SetCodecPrivate(reinterpret_cast<const uint8_t *>(description.constData()),
                               uint64_t(description.size()));
    }

    // 按时间先后写下 time 以前的内容。
    void writeUntil(qint64 time)
    {
        const auto end = m_waiting.lower_bound(time);
        for (auto it = m_waiting.begin(); it != end; it = m_waiting.erase(it)) {
            const auto &[start, block] = *it;
            m_isComplete = m_segment.AddFrame(reinterpret_cast<const uint8_t *>(block.data.constData()),
                                              uint64_t(block.data.size()), block.track, uint64_t(start * kNanoseconds),
                                              block.isKey)
                && m_isComplete;
        }
    }

    // 录制时以下的成员只在 m_worker 里用。
    FileWriter m_file;
    Av1Encoder m_encoder;
    mkvmuxer::Segment m_segment;
    // 每一帧显示多久，单位是毫秒。
    qint64 m_frameTime;
    uint64_t m_videoTrack = 0;
    uint64_t m_soundTrack = 0;
    std::multimap<qint64, Block> m_waiting;
    // 最后一帧显示完的时间。
    qint64 m_end = 0;
    bool m_isComplete = true;

    QSemaphore m_freeSlots{kMaxQueuedFrames};
    // 销毁时等正在编码的画面结束，所以放在最后，最先销毁。
    QThreadPool m_worker;
};

} // namespace

std::unique_ptr<FrameWriter> createWebmWriter(const QString &path, const QSize &size, int framesPerSecond,
                                              bool hasSound)
{
    return std::make_unique<WebmWriter>(path, size, framesPerSecond, hasSound);
}

} // namespace stasis::recording
