#pragma once

#include <atomic>
#include <cstdint>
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

// Estado de reproducción compartido entre la UI y el callback de audio.
// Contrato de concurrencia (§6.1): `samples` solo se escribe con el callback
// detenido; mientras suena, solo cambian los atómicos (sin locks ni allocations).
struct PlaybackState
{
    std::vector<float> samples; // f32 intercalado estéreo
    std::atomic_uint64_t read_frame{0};
    std::atomic<PlaybackStatus> status{PlaybackStatus::idle};
    std::atomic<float> gain{1.0F};  // volumen [0,1]; preferencia de usuario, no se toca en reset()
    std::atomic<float> level_left{0.0F};  // pico del último bloque (telemetría VS-01.8)
    std::atomic<float> level_right{0.0F};

    // Llamar solo con el callback de audio detenido.
    void reset(const float* data, size_t sample_count);
};

// Núcleo puro del callback de audio: escribe hasta `frame_count` frames en
// `output`, avanza la posición y marca `finished` al llegar al final del
// buffer (rellenando con silencio). Sin locks, allocations ni syscalls.
void render_playback(PlaybackState& state, float* output, size_t frame_count, std::uint32_t channels);

// Procesa una notificación de dispositivo (VS-01.9). Tiempo-real-seguro: solo
// escrituras atómicas. Regla de pérdida: `stopped` mientras `playing` significa
// que el dispositivo se perdió de forma inesperada.
void process_device_notification(PlaybackState& playback, std::atomic<bool>& device_lost, DeviceEventType event);

} // namespace ohs::audio
