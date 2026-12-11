#pragma once

#include <ohs/audio/audio_engine.hpp>
#include <ohs/audio/wav_loader.hpp>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace ohs::app {

enum class PlaybackCommandError
{
    no_track_loaded,
    not_initialized,
    output_not_open,
    playback_failed,
    invalid_transition,
};

// Vista de presentación: lecturas de atómicos del motor (no snapshot atómico
// consistente entre campos; suficiente para mostrar texto y barras).
struct PlaybackView
{
    ohs::audio::PlaybackStatus status{ohs::audio::PlaybackStatus::idle};
    double position_seconds{0.0};
    double duration_seconds{0.0};
    float level_left{0.0F};
    float level_right{0.0F};
    bool device_lost{false};
    std::string track_name;
};

// Caso de uso de reproducción (§19.2): coordina carga y transporte sobre el
// motor de audio. La presentación solo habla con este servicio para playback.
class PlaybackService
{
public:
    explicit PlaybackService(ohs::audio::AudioEngine& engine);

    // Carga síncrona; llamar desde un worker, no desde el hilo de UI.
    [[nodiscard]] std::expected<void, ohs::audio::LoadError>
    load(const std::filesystem::path& path, std::string display_name);

    [[nodiscard]] std::expected<void, PlaybackCommandError> play();

    // Transporte; solo válidos desde el hilo de UI.
    [[nodiscard]] std::expected<void, PlaybackCommandError> pause();
    [[nodiscard]] std::expected<void, PlaybackCommandError> resume();
    [[nodiscard]] std::expected<void, PlaybackCommandError> stop();

    // Recuperación tras pérdida de dispositivo (VS-01.9). Hilo de UI.
    [[nodiscard]] std::expected<void, PlaybackCommandError> recover(const std::string& hint_id = {});

    // Volumen [0,1]; el motor recorta valores fuera de rango. No puede fallar.
    void set_volume(float gain) noexcept;
    [[nodiscard]] float volume() const noexcept;

    // Telemetría para presentación (VS-01.8): solo lectura de atómicos del motor.
    [[nodiscard]] PlaybackView snapshot() const noexcept;

    void clear_track();
    [[nodiscard]] bool has_track() const noexcept;
    [[nodiscard]] const std::string& track_name() const noexcept;
    [[nodiscard]] ohs::audio::PlaybackStatus playback_status() const noexcept;

private:
    [[nodiscard]] static std::unexpected<PlaybackCommandError>
    map_command_error(ohs::audio::AudioError error);

    ohs::audio::AudioEngine& engine_;
    std::optional<ohs::audio::DecodedAudio> track_;
    std::string track_name_;
};

} // namespace ohs::app
