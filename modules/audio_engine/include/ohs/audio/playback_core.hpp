#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <span>
#include <vector>

namespace ohs::audio {

enum class PlaybackStatus
{
    idle,
    playing,
    paused,
    finished,
};

// Eventos de dispositivo (mapeados desde las notificaciones de miniaudio).
enum class DeviceEventType
{
    started,
    stopped,
    rerouted,
    other,
};

// Estado de reproducción de UN deck. Contrato de concurrencia (§6.1):
// doble buffer con flip atómico — el callback lee siempre el buffer activo
// (válido aunque se prepare otro track a mitad de bloque) y solo cambian
// atómicos mientras suena. Sin locks ni allocations en la ruta de audio.
struct PlaybackState
{
    // Escribe `data` en el buffer inactivo y lo activa; no cambia el status.
    // Llamar solo desde el hilo del deck (UI/worker), nunca desde el callback.
    void prepare(const float* data, size_t sample_count);

    // prepare + playing: arranque/reinicio de reproducción.
    void begin_playback(const float* data, size_t sample_count);

    std::array<std::vector<float>, 2> buffers; // f32 intercalado estéreo
    std::atomic<int> active_buffer{0};
    std::atomic_uint64_t read_frame{0};
    std::atomic<PlaybackStatus> status{PlaybackStatus::idle};
    std::atomic<float> gain{1.0F}; // volumen del deck [0,1]; preferencia, no se toca en prepare
};

// Ranura fija del mezclador (§6.1: preasignada, sin allocations en callback).
struct PlaybackSlot
{
    std::atomic<PlaybackState*> state{nullptr}; // nullptr = slot libre
};

inline constexpr std::size_t kMaxPlaybackSlots = 4;

// Límite de ganancia compartido por master y decks (§VS-01.7: [0,1], sin boost).
inline float clamp_gain(float gain) noexcept
{
    if (!(gain >= 0.0F)) {
        return 0.0F; // NaN o negativo
    }
    return gain > 1.0F ? 1.0F : gain;
}

// Procesador por canal en la ruta de un deck (VS-02.6: EQ). Implementado por
// dsp_engine; el núcleo solo conoce la interfaz. El procesador es dueño de su
// estado de filtro (solo el callback lo toca) y debe ser tiempo-real-seguro:
// sin locks ni allocations en process().
struct ChannelProcessor
{
    virtual ~ChannelProcessor() = default;
    [[nodiscard]] virtual float process(float sample, std::uint32_t channel) noexcept = 0;
};

struct MixPeaks
{
    float left{0.0F};
    float right{0.0F};
};

// Descripción de un canal para el render de buses (VS-02.7).
struct ChannelRender
{
    PlaybackSlot slot;         // fuente (estado del deck)
    float fader{1.0F};         // ganancia de canal (con crossfader ya aplicado) — solo master
    bool cue{false};           // el canal participa en el bus cue (pre-fader)
    ChannelProcessor* processor{nullptr}; // EQ del deck (puede ser null)
};

struct BusPeaks
{
    MixPeaks master;
    MixPeaks cue;
};

// Render de buses (VS-02.7): por canal, señal del deck (con EQ) hacia el bus
// master (× fader) y, si cue está activo, hacia el bus cue (pre-fader, sin
// crossfader ni master). El EQ se procesa UNA vez por muestra y alimenta ambos
// buses. `cue_out` puede ser null (no se computa cue). Sin locks ni allocations.
[[nodiscard]] BusPeaks render_buses(std::span<const ChannelRender> bus, float master_gain,
                                    float* master_out, float* cue_out, size_t frame_count,
                                    std::uint32_t channel_count);

// Wrapper de compatibilidad: solo bus master (VS-02.3).
[[nodiscard]] MixPeaks render_channels(std::span<const ChannelRender> bus, float master_gain,
                                       float* output, size_t frame_count, std::uint32_t channel_count);

// Procesa una notificación de dispositivo (VS-01.9). Tiempo-real-seguro: solo
// escrituras atómicas. Regla de pérdida: `stopped` con algún deck `playing`
// significa que el dispositivo se perdió de forma inesperada.
void process_device_notification(std::span<const PlaybackSlot> slots, std::atomic<bool>& device_lost,
                                 DeviceEventType event);

} // namespace ohs::audio
