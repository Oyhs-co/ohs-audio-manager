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
        state.level_left.store(0.0F, std::memory_order_relaxed);
        state.level_right.store(0.0F, std::memory_order_relaxed);
        return;
    }

    const size_t stride = channels;
    const size_t total = state.samples.size();
    size_t src = state.read_frame.load(std::memory_order_relaxed) * stride;
    size_t remaining = out_samples;

    float peak_left = 0.0F;
    float peak_right = 0.0F;
    if (src < total) {
        const size_t count = std::min(remaining, total - src);
        const float gain = state.gain.load(std::memory_order_relaxed);
        const float* first = state.samples.data() + src;
        if (channels == 2) {
            // Ruta estéreo: picos por canal para el medidor (VS-01.8).
            for (size_t i = 0; i < count; i += 2) {
                const float left = first[i] * gain;
                const float right = first[i + 1] * gain;
                output[i] = left;
                output[i + 1] = right;
                peak_left = std::max(peak_left, std::abs(left));
                peak_right = std::max(peak_right, std::abs(right));
            }
        } else {
            // Defensa: configuraciones no estéreo publican el pico global en ambos.
            for (size_t i = 0; i < count; ++i) {
                const float sample = first[i] * gain;
                output[i] = sample;
                peak_left = std::max(peak_left, std::abs(sample));
                peak_right = peak_left;
            }
        }
        src += count;
        remaining -= count;
    }
    if (remaining > 0) {
        std::fill_n(output + (out_samples - remaining), remaining, 0.0F);
        state.status.store(PlaybackStatus::finished, std::memory_order_release);
    }
    state.level_left.store(peak_left, std::memory_order_relaxed);
    state.level_right.store(peak_right, std::memory_order_relaxed);
    state.read_frame.store(src / stride, std::memory_order_relaxed);
}

void process_device_notification(PlaybackState& playback, std::atomic<bool>& device_lost, DeviceEventType event)
{
    if (event == DeviceEventType::stopped
        && playback.status.load(std::memory_order_acquire) == PlaybackStatus::playing) {
        device_lost.store(true, std::memory_order_release);
    }
}

} // namespace ohs::audio
