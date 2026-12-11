#pragma once

#include <ohs/audio/playback_core.hpp>
#include <ohs/audio/wav_loader.hpp>

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ohs::audio {

enum class Backend
{
    default_device, // auto-selección de miniaudio (WASAPI/ALSA/... según el SO)
    null,           // dispositivo silencioso interno; pruebas sin hardware
};

enum class AudioError
{
    already_initialized,
    not_initialized,
    init_failed,
    enumeration_failed,
    device_not_found,
    output_open_failed,
    output_not_open,
    playback_invalid,
    playback_start_failed,
    invalid_transition,
    recovery_failed,
};

// Capacidades que el backend realmente expone; 0 en canales o sample rates = sin restricción reportada.
struct AudioDeviceInfo
{
    std::string backend_id; // identificador del backend (no índice de enumeración; §7.1)
    std::string name;
    bool is_default{false};
    std::uint32_t max_output_channels{0};
    std::uint32_t min_sample_rate{0};
    std::uint32_t max_sample_rate{0};
};

class AudioEngine
{
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    [[nodiscard]] std::expected<void, AudioError> init(Backend backend = Backend::default_device);
    [[nodiscard]] std::expected<void, AudioError> shutdown();
    [[nodiscard]] bool is_initialized() const noexcept;

    // Solo dispositivos de salida (playback) en este slice.
    [[nodiscard]] std::expected<std::vector<AudioDeviceInfo>, AudioError> list_devices() const;

    // Abre la salida (sin reproducir aún); id vacío = dispositivo predeterminado.
    // Abrir una nueva cierra la anterior de forma segura.
    [[nodiscard]] std::expected<void, AudioError> open_output(const std::string& backend_id = {});
    [[nodiscard]] std::expected<void, AudioError> close_output();
    [[nodiscard]] bool is_output_open() const noexcept;
    // Dispositivo de salida abierto actualmente; vacío si no hay ninguno.
    [[nodiscard]] std::optional<AudioDeviceInfo> active_device() const;

    // Reproduce el audio decodificado (f32 estéreo 48 kHz) hasta el final.
    // Reinicia desde el principio desde cualquier estado.
    [[nodiscard]] std::expected<void, AudioError> play(const DecodedAudio& audio);

    // Transporte (VS-01.6): solo válidos desde el hilo de UI, nunca desde el callback.
    // Transiciones inválidas devuelven invalid_transition (§16.2).
    [[nodiscard]] std::expected<void, AudioError> pause();
    [[nodiscard]] std::expected<void, AudioError> resume();
    [[nodiscard]] std::expected<void, AudioError> stop();

    // Recuperación tras pérdida de dispositivo (VS-01.9): intenta el id indicado,
    // luego el último válido y finalmente el predeterminado. Hilo de UI.
    [[nodiscard]] std::expected<void, AudioError> recover_output(const std::string& hint_id = {});

    [[nodiscard]] PlaybackStatus playback_status() const noexcept;
    [[nodiscard]] bool device_lost() const noexcept;
    [[nodiscard]] std::uint64_t playback_position_frames() const noexcept;
    [[nodiscard]] float level_left() const noexcept;
    [[nodiscard]] float level_right() const noexcept;

    // Volumen [0,1]; valores fuera de rango o NaN se recortan (VS-01.7).
    // Efecto inmediato en el bloque siguiente; válido en cualquier estado.
    void set_volume(float gain) noexcept;
    [[nodiscard]] float volume() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ohs::audio
