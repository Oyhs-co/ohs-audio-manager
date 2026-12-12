#include <ohs/audio/playback_core.hpp>

#include <algorithm>
#include <cmath>

namespace ohs::audio {

void PlaybackState::prepare(const float* data, size_t sample_count)
{
    // Reclamar un slot libre que no sea el publicado: el callback puede estar
    // leyendo ese u otro con refs activos, nunca este (VS-06.1).
    const int published = latest_slot.load(std::memory_order_acquire);
    int write_slot = -1;
    for (size_t i = 0; i < kSlotCount && write_slot < 0; ++i) {
        const int candidate = static_cast<int>((published + 1 + i) % kSlotCount);
        unsigned expected = 0;
        if (candidate != published
            && slot_refs[static_cast<size_t>(candidate)].compare_exchange_strong(
                expected, kRefWriting, std::memory_order_acq_rel, std::memory_order_acquire)) {
            write_slot = candidate;
        }
    }
    if (write_slot < 0) {
        return; // sin slot libre (no ocurre con un único productor): conservar el publicado
    }
    auto& buffer = buffers[static_cast<size_t>(write_slot)];
    if (sample_count > 0) {
        buffer.assign(data, data + sample_count); // asignar aquí es válido: hilo de control
    } else {
        buffer.clear();
    }
    read_frame.store(0, std::memory_order_relaxed);
    slot_refs[static_cast<size_t>(write_slot)].store(0, std::memory_order_release);
    latest_slot.store(write_slot, std::memory_order_release);
}

void PlaybackState::begin_playback(const float* data, size_t sample_count)
{
    prepare(data, sample_count);
    status.store(PlaybackStatus::playing, std::memory_order_release);
}

namespace {

// Acumula el bloque de UN deck en los buses master y cue (VS-02.7). El EQ se
// procesa una sola vez por muestra y alimenta ambos buses. La señal del deck
// entra al bus master con fader (que ya incluye crossfader) y al bus cue solo
// con su trim (pre-fader/PFL). Marca `finished` al agotarse su buffer; el slot
// se reclama al inicio del bloque, así que un `prepare` a mitad de bloque
// termina este bloque con los datos viejos y no toca read_frame.
void mix_channel_into(const ChannelRender& channel, PlaybackState& state, float* master_out,
                      float* cue_out, bool compute_cue, size_t frame_count, std::uint32_t channel_count)
{
    if (state.status.load(std::memory_order_acquire) != PlaybackStatus::playing) {
        return;
    }
    // Reclamar el último slot publicado y retenerlo todo el bloque (VS-06.1):
    // mientras refs > 0 el control no puede escribirlo, ni siquiera con
    // prepares encadenados dentro del mismo bloque.
    int my_slot = -1;
    for (int attempt = 0; attempt < 2 && my_slot < 0; ++attempt) {
        const int candidate = state.latest_slot.load(std::memory_order_acquire);
        if (candidate < 0) {
            return; // todavía no se ha publicado nada
        }
        unsigned expected = 0;
        if (state.slot_refs[static_cast<size_t>(candidate)].compare_exchange_strong(
                expected, 1u, std::memory_order_acq_rel, std::memory_order_acquire)) {
            my_slot = candidate;
        }
    }
    if (my_slot < 0) {
        return; // inalcanzable con un único productor: silencio en este bloque
    }
    const std::vector<float>& samples = state.buffers[static_cast<size_t>(my_slot)];
    const size_t total = samples.size();
    size_t src = state.read_frame.load(std::memory_order_relaxed) * channel_count;
    size_t remaining = frame_count * channel_count;

    if (src < total) {
        const size_t count = std::min(remaining, total - src);
        const float trim = state.gain.load(std::memory_order_relaxed);
        const float fader = channel.fader * trim;
        const float* first = samples.data() + src;
        const bool to_cue = compute_cue && channel.cue;
        if (channel.processor != nullptr) {
            for (size_t i = 0; i < count; ++i) {
                const auto c = static_cast<std::uint32_t>(i % channel_count);
                const float processed = channel.processor->process(first[i], c);
                master_out[i] += processed * fader;
                if (to_cue) {
                    cue_out[i] += processed * trim;
                }
            }
        } else {
            for (size_t i = 0; i < count; ++i) {
                master_out[i] += first[i] * fader;
                if (to_cue) {
                    cue_out[i] += first[i] * trim;
                }
            }
        }
        src += count;
        remaining -= count;
    }
    if (state.latest_slot.load(std::memory_order_acquire) == my_slot) {
        if (remaining > 0 && src >= total) {
            state.status.store(PlaybackStatus::finished, std::memory_order_release);
        }
        // shortcut: un prepare publicado entre este check y el store puede dejar
        // una posición vieja sobre la pista nueva; sin riesgo de memoria (solo
        // contabilidad), migrar a cursor por slot si se necesita exactitud.
        state.read_frame.store(src / channel_count, std::memory_order_relaxed);
    }
    state.slot_refs[static_cast<size_t>(my_slot)].fetch_sub(1u, std::memory_order_release);
}

MixPeaks measure_peaks(const float* buffer, size_t out_samples, std::uint32_t channel_count)
{
    MixPeaks peaks;
    for (size_t i = 0; i < out_samples; ++i) {
        const float magnitude = std::abs(buffer[i]);
        if (channel_count == 2) {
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

} // namespace

BusPeaks render_buses(std::span<const ChannelRender> bus, float master_gain, float* master_out,
                      float* cue_out, size_t frame_count, std::uint32_t channel_count)
{
    const size_t out_samples = frame_count * channel_count;
    std::fill_n(master_out, out_samples, 0.0F);
    const bool compute_cue = cue_out != nullptr;
    if (compute_cue) {
        std::fill_n(cue_out, out_samples, 0.0F);
    }

    for (const ChannelRender& channel : bus) {
        PlaybackState* state = channel.slot.state.load(std::memory_order_acquire);
        if (state != nullptr) {
            mix_channel_into(channel, *state, master_out, cue_out, compute_cue, frame_count, channel_count);
        }
    }

    // Ganancia master y clamp solo en el bus master; picos por canal de cada bus.
    for (size_t i = 0; i < out_samples; ++i) {
        master_out[i] = std::clamp(master_out[i] * master_gain, -1.0F, 1.0F);
    }

    BusPeaks peaks;
    peaks.master = measure_peaks(master_out, out_samples, channel_count);
    if (compute_cue) {
        peaks.cue = measure_peaks(cue_out, out_samples, channel_count);
    }
    return peaks;
}

MixPeaks render_channels(std::span<const ChannelRender> bus, float master_gain, float* output,
                         size_t frame_count, std::uint32_t channel_count)
{
    return render_buses(bus, master_gain, output, nullptr, frame_count, channel_count).master;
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
