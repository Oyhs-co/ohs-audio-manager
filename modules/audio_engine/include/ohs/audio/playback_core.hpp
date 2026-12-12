#pragma once

#include <algorithm>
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

// Estado de reproducción de UN deck.
//
// Contrato de concurrencia (§6.1, VS-06.1) — triple buffer con publicación y
// reclamación por atómicos; sin mutexes, esperas ni asignaciones en el callback:
//   - Hilo de control (prepare/begin_playback, UI/worker): reclama con CAS un
//     slot con refs 0 que no sea el último publicado, lo rellena (asignar aquí
//     es válido: no es la ruta de audio) y lo publica en `latest_slot`
//     (release). Dos prepares encadenados jamás escriben el slot publicado ni
//     uno con lectura activa: la memoria que el callback lee no se muta.
//   - Callback de audio: reclama con CAS (refs 0→1) el slot publicado al
//     empezar el bloque y lo retiene TODO el bloque; el control no puede
//     reclamarlo (su CAS falla con refs 1) hasta que el callback lo libera
//     (refs→0, release) al terminar.
//   - `read_frame` (posición consultada por Deck/telemetría) la reinicia
//     prepare antes de publicar; el callback solo escribe su contabilidad si
//     el slot retenido sigue siendo el publicado, de modo que un prepare a
//     mitad de bloque termina el bloque con los datos viejos y no la corrompe.
// `buffers`, `slot_refs` y `latest_slot` son internos del contrato: el código
// externo carga y cambia pistas solo con prepare/begin_playback.
struct PlaybackState
{
    // Escribe `data` en un slot libre y lo publica; no cambia el status.
    // Llamar solo desde el hilo de control, nunca desde el callback.
    void prepare(const float* data, size_t sample_count);

    // prepare + playing: arranque/reinicio de reproducción.
    void begin_playback(const float* data, size_t sample_count);

    // Tres slots: el publicado (lectura del callback), el en escritura por el
    // control y uno de repuesto; con un único productor siempre hay uno libre.
    static constexpr size_t kSlotCount = 3;
    static constexpr unsigned kRefWriting = 2; // refs de un slot reclamado por el control

    std::array<std::vector<float>, kSlotCount> buffers; // f32 intercalado estéreo
    // 0 = libre, 1 = en lectura por el callback, kRefWriting = en escritura por el control.
    std::array<std::atomic<unsigned>, kSlotCount> slot_refs{};
    std::atomic<int> latest_slot{-1}; // último slot publicado (datos válidos para el callback)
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

// Render por tramos (VS-06.2): procesa `frame_count` frames en tramos de hasta
// `max_segment_frames`. En cada tramo invoca `render_segment(master_tramo, cue,
// frames_tramo)` (debe devolver los picos de ese tramo, p. ej. vía
// render_buses) y aplica `post` (limitador u otro ChannelProcessor; puede ser
// null) muestra a muestra solo sobre el tramo recién renderizado. Los picos
// agregados son el máximo por componente de todos los tramos. `cue_out` debe
// tener capacidad para max_segment_frames × channel_count muestras y se
// reutiliza en cada tramo (el bus cue no tiene salida física: solo telemetría).
// Sin asignaciones dinámicas ni bloqueos: pensado para el callback de audio y
// probable sin dispositivo en pruebas.
template <typename RenderSegment>
[[nodiscard]] BusPeaks render_buses_segmented(RenderSegment&& render_segment, ChannelProcessor* post,
                                              float* master_out, float* cue_out, size_t frame_count,
                                              std::uint32_t channel_count, size_t max_segment_frames)
{
    BusPeaks peaks{};
    size_t offset = 0;
    while (offset < frame_count) {
        const size_t frames = std::min(max_segment_frames, frame_count - offset);
        float* segment_master = master_out + offset * channel_count;
        const BusPeaks segment = render_segment(segment_master, cue_out, frames);
        if (post != nullptr) {
            const size_t samples = frames * channel_count;
            for (size_t i = 0; i < samples; ++i) {
                segment_master[i] = post->process(segment_master[i], static_cast<std::uint32_t>(i % channel_count));
            }
        }
        peaks.master.left = std::max(peaks.master.left, segment.master.left);
        peaks.master.right = std::max(peaks.master.right, segment.master.right);
        peaks.cue.left = std::max(peaks.cue.left, segment.cue.left);
        peaks.cue.right = std::max(peaks.cue.right, segment.cue.right);
        offset += frames;
    }
    return peaks;
}

// Procesa una notificación de dispositivo (VS-01.9). Tiempo-real-seguro: solo
// escrituras atómicas. Regla de pérdida: `stopped` con algún deck `playing`
// significa que el dispositivo se perdió de forma inesperada.
void process_device_notification(std::span<const PlaybackSlot> slots, std::atomic<bool>& device_lost,
                                 DeviceEventType event);

} // namespace ohs::audio
