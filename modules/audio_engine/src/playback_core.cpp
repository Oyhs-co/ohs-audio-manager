#include <ohs/audio/playback_core.hpp>

#include <algorithm>

namespace ohs::audio {

void PlaybackState::prepare(const float* data, size_t sample_count)
{
    const int inactive = 1 - active_buffer.load(std::memory_order_relaxed);
    buffers[static_cast<size_t>(inactive)].assign(data, data + sample_count);
    read_frame.store(0, std::memory_order_relaxed);
    active_buffer.store(inactive, std::memory_order_release);
}

void PlaybackState::begin_playback(const float* data, size_t sample_count)
{
    prepare(data, sample_count);
    status.store(PlaybackStatus::playing, std::memory_order_release);
}

namespace {

// Suma el estado de un deck en output aplicando procesador (EQ) × fader × trim;
// marca `finished` al agotarse su buffer. El callback fija el buffer activo al
// inicio del bloque: si el deck prepara otro track a mitad de bloque, este
// bloque termina con el buffer viejo y no toca read_frame.
void mix_state_into(PlaybackState& state, float fader_gain, ChannelProcessor* processor, float* output,
                    size_t frame_count, std::uint32_t channels)
{
    if (state.status.load(std::memory_order_acquire) != PlaybackStatus::playing) {
        return;
    }
    const int my_index = state.active_buffer.load(std::memory_order_acquire);
    const std::vector<float>& samples = state.buffers[static_cast<size_t>(my_index)];
    const size_t stride = channels;
    const size_t total = samples.size();
    size_t src = state.read_frame.load(std::memory_order_relaxed) * stride;
    size_t remaining = frame_count * channels;

    if (src < total) {
        const size_t count = std::min(remaining, total - src);
        const float gain = state.gain.load(std::memory_order_relaxed) * fader_gain;
        const float* first = samples.data() + src;
        if (processor != nullptr) {
            for (size_t i = 0; i < count; ++i) {
                const auto channel = static_cast<std::uint32_t>(i % channels);
                output[i] += processor->process(first[i], channel) * gain;
            }
        } else {
            for (size_t i = 0; i < count; ++i) {
                output[i] += first[i] * gain;
            }
        }
        src += count;
        remaining -= count;
    }
    if (state.active_buffer.load(std::memory_order_acquire) == my_index) {
        if (remaining > 0 && src >= total) {
            state.status.store(PlaybackStatus::finished, std::memory_order_release);
        }
        state.read_frame.store(src / stride, std::memory_order_relaxed);
    }
}

} // namespace

MixPeaks render_channels(std::span<const PlaybackSlot> sources, std::span<const float> gains,
                         std::span<ChannelProcessor* const> processors, float master_gain, float* output,
                         size_t frame_count, std::uint32_t channels)
{
    const size_t out_samples = frame_count * channels;
    std::fill_n(output, out_samples, 0.0F);

    const size_t channel_count = std::min(sources.size(), gains.size());
    for (size_t c = 0; c < channel_count; ++c) {
        PlaybackState* state = sources[c].state.load(std::memory_order_acquire);
        if (state == nullptr) {
            continue;
        }
        ChannelProcessor* processor = c < processors.size() ? processors[c] : nullptr;
        // Ganancia de canal (fader) acumulada a la del deck (trim) en la suma.
        mix_state_into(*state, gains[c], processor, output, frame_count, channels);
    }

    // Ganancia master y clamp; picos por canal de la señal final.
    MixPeaks peaks;
    for (size_t i = 0; i < out_samples; ++i) {
        float sample = output[i] * master_gain;
        sample = std::clamp(sample, -1.0F, 1.0F);
        output[i] = sample;
        const float magnitude = std::abs(sample);
        if (channels == 2) {
            if (i % 2 == 0) {
                peaks.left = std::max(peaks.left, magnitude);
            } else {
                peaks.right = std::max(peaks.right, magnitude);
            }
        } else {
            peaks.left = std::max(peaks.left, magnitude);
            peaks.right = peaks.left;
        }
    }
    return peaks;
}

void process_device_notification(std::span<const PlaybackSlot> slots, std::atomic<bool>& device_lost,
                                 DeviceEventType event)
{
    if (event != DeviceEventType::stopped) {
        return;
    }
    for (const PlaybackSlot& slot : slots) {
        const PlaybackState* state = slot.state.load(std::memory_order_acquire);
        if (state != nullptr
            && state->status.load(std::memory_order_acquire) == PlaybackStatus::playing) {
            device_lost.store(true, std::memory_order_release);
            return;
        }
    }
}

} // namespace ohs::audio
