#pragma once

#include <QtGlobal>

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <vector>

namespace stasis::platform {

// 录屏时把电脑播放的声音和麦克风的声音按时间混成一条 48 kHz 的双声道，因为播放器通常只放第一条音轨。
// 位置从第一帧画面算起，单位是样本。
class SoundMixer {
public:
    static constexpr int kSampleRate = 48000;

    // 其中一路声音。
    struct Source {
        // 收到的声音到哪里为止，还没有收到时为空。
        std::optional<qint64> end;
    };

    // 混进从 position 开始的 frames 个样本，每个声道里隔 stride 个数是下一个样本。
    void add(Source &source, qint64 position, qint64 frames, const float *left, const float *right, qint64 stride)
    {
        // 接着上一段，时间的一点误差不会造成断点。
        if (!source.end || std::abs(position - *source.end) > kMaxDrift)
            source.end = position;
        // 画面开始之前的，和已经取走的那部分不要。
        const qint64 offset = *source.end - m_start;
        m_samples.resize(std::max(m_samples.size(), size_t(std::max(offset + frames, qint64(0))) * 2));
        for (qint64 i = std::max(-offset, qint64(0)); i < frames; ++i) {
            const size_t index = size_t(offset + i) * 2;
            m_samples[index] += left[i * stride];
            m_samples[index + 1] += right[i * stride];
        }
        *source.end += frames;
    }

    // 还没有取走的声音从哪里开始。
    qint64 start() const { return m_start; }

    // 取走 frames 个样本，左右声道交错，没有声音的地方是静音。
    std::vector<float> take(qint64 frames)
    {
        const size_t count = size_t(frames) * 2;
        m_samples.resize(std::max(m_samples.size(), count));
        const auto end = m_samples.begin() + qptrdiff(count);
        std::vector<float> taken(m_samples.begin(), end);
        for (float &sample : taken)
            sample = std::clamp(sample, -1.0F, 1.0F);
        m_samples.erase(m_samples.begin(), end);
        m_start += frames;
        return taken;
    }

private:
    // 声音的位置和它的时间差得比 0.05 秒多时，重新对齐。
    static constexpr qint64 kMaxDrift = kSampleRate / 20;

    std::vector<float> m_samples;
    qint64 m_start = 0;
};

} // namespace stasis::platform
