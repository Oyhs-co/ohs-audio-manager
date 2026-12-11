#pragma once

#include <ohs/audio/audio_engine.hpp>
#include <ohs/deck/deck.hpp>

#include <expected>
#include <filesystem>
#include <string>

namespace ohs::app {

enum class PlaybackCommandError
{
    no_track_loaded,
    invalid_transition,
    playback_failed,
};

// Vista de presentación: lecturas de atómicos del motor/deck (no snapshot
// atómico consistente entre campos; suficiente para texto y barras).
struct PlaybackView
{
    ohs::audio::PlaybackStatus status{ohs::audio::PlaybackStatus::idle};
    double position_seconds{0.0};
    double duration_seconds{0.0};
    float level_left{0.0F};
    float level_right{0.0F};
    bool device_lost{false};
    std::string deck_id;
    std::string track_name;
};

// Caso de uso de reproducción (§19.2) sobre decks (Fase 02). La presentación
// solo habla con este servicio. VS-02.1 gestiona el Deck "A"; VS-02.2 añade "B".
class PlaybackService
{
public:
    explicit PlaybackService(ohs::audio::AudioEngine& engine);

    // Carga síncrona en el deck A; llamar desde un worker, no desde el hilo de UI.
    [[nodiscard]] std::expected<void, ohs::audio::LoadError>
    load(const std::filesystem::path& path, std::string display_name);

    [[nodiscard]] std::expected<void, PlaybackCommandError> play();
    [[nodiscard]] std::expected<void, PlaybackCommandError> pause();
    [[nodiscard]] std::expected<void, PlaybackCommandError> resume();
    [[nodiscard]] std::expected<void, PlaybackCommandError> stop();

    // Recuperación tras pérdida de dispositivo (VS-01.9). Hilo de UI.
    [[nodiscard]] std::expected<void, PlaybackCommandError> recover(const std::string& hint_id = {});

    // Volumen master [0,1]; el motor recorta valores fuera de rango. No puede fallar.
    void set_volume(float gain) noexcept;
    [[nodiscard]] float volume() const noexcept;

    // Telemetría para presentación (VS-01.8): solo lectura de atómicos.
    [[nodiscard]] PlaybackView snapshot() const noexcept;

    [[nodiscard]] bool has_track() const noexcept;

private:
    [[nodiscard]] static PlaybackCommandError map_transport_error(ohs::deck::TransportError error);

    ohs::audio::AudioEngine& engine_;
    ohs::deck::Deck deck_;
};

} // namespace ohs::app
