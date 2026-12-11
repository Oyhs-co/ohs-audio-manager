#include <ohs/audio/playback_core.hpp>

#include <algorithm>

namespace ohs::audio {

void PlaybackState::reset(const float* data, size_t sample_count)
{
    samples.assign(data, data + sample_count);
    read_frame.store(0, std::memory_order_relaxed);
    status.store(PlaybackStatus::playing, std::memory_order_release);
}

void render_playback(PlaybackState& state, float* output, size_t frame_count, std::uint32_t channels)
{
    const size_t out_samples = frame_count * channels;
    if (state.status.load(std::memory_order_acquire) != PlaybackStatus::playing) {
        std::fill_n(output, out_samples, 0.0F);
        return;
    }

    const size_t stride = channels;
    const size_t total = state.samples.size();
    size_t src = state.read_frame.load(std::memory_order_relaxed) * stride;
    size_t remaining = out_samples;

    if (src < total) {
        const size_t count = std::min(remaining, total - src);
        const float gain = state.gain.load(std::memory_order_relaxed);
        const float* first = state.samples.data() + src;
        for (size_t i = 0; i < count; ++i) {
            output[i] = first[i] * gain;
        }
        src += count;
        remaining -= count;
    }
    if (remaining > 0) {
        std::fill_n(output + (out_samples - remaining), remaining, 0.0F);
        state.status.store(PlaybackStatus::finished, std::memory_order_release);
    }
    state.read_frame.store(src / stride, std::memory_order_relaxed);
}

} // namespace ohs::audio
