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
    float cue_level_left{0.0F};
    float cue_level_right{0.0F};
    bool cue_active{false};
    bool device_lost{false};
    std::string deck_id;
    std::string track_name;
};

// Caso de uso de reproducción (§19.2) sobre dos decks (VS-02.2). La presentación
// solo habla con este servicio. Índice de deck: 0 = "A", 1 = "B"; cualquier otro
// valor cae en "A" por defensa.
class PlaybackService
{
public:
    explicit PlaybackService(ohs::audio::AudioEngine& engine);

    // Carga síncrona en el deck indicado; llamar desde un worker, no desde el hilo de UI.
    [[nodiscard]] std::expected<void, ohs::audio::LoadError>
    load(const std::filesystem::path& path, std::string display_name, int deck_index);

    [[nodiscard]] std::expected<void, PlaybackCommandError> play(int deck_index);
    [[nodiscard]] std::expected<void, PlaybackCommandError> pause(int deck_index);
    [[nodiscard]] std::expected<void, PlaybackCommandError> resume(int deck_index);
    [[nodiscard]] std::expected<void, PlaybackCommandError> stop(int deck_index);

    // Recuperación tras pérdida de dispositivo (VS-01.9). Hilo de UI.
    [[nodiscard]] std::expected<void, PlaybackCommandError> recover(const std::string& hint_id = {});

    // Volumen master [0,1]; el motor recorta valores fuera de rango. No puede fallar.
    void set_volume(float gain) noexcept;
    [[nodiscard]] float volume() const noexcept;

    // Fader de canal por deck (VS-02.4): índice 0/1. Clamp en el motor. No puede fallar.
    void set_channel_gain(int deck_index, float gain) noexcept;
    [[nodiscard]] float channel_gain(int deck_index) const noexcept;

    // Crossfader (VS-02.5): 0 = solo A, 1 = solo B. No puede fallar.
    void set_crossfader(float position) noexcept;
    [[nodiscard]] float crossfader_position() const noexcept;

    // EQ de tres bandas por deck (VS-02.6): banda 0 = graves, 1 = medios, 2 = agudos.
    void set_eq_gain(int deck_index, int band, float gain) noexcept;
    [[nodiscard]] float eq_gain(int deck_index, int band) const noexcept;

    // Bus cue lógico (VS-02.7): preescucha pre-fader del deck; sin salida física (§2.3).
    void set_channel_cue(int deck_index, bool enabled) noexcept;
    [[nodiscard]] bool channel_cue(int deck_index) const noexcept;

    // Ruta del archivo cargado en el deck (VS-03.4); vacía si no hay pista.
    [[nodiscard]] const std::filesystem::path& loaded_track_path(int deck_index) const noexcept;

    // Limitador de seguridad del master (VS-02.8): techo fijo 0.95.
    void set_limiter_enabled(bool enabled) noexcept;
    [[nodiscard]] bool limiter_enabled() const noexcept;

    // Telemetría para presentación (VS-01.8): solo lectura de atómicos.
    [[nodiscard]] PlaybackView snapshot(int deck_index) const noexcept;

    [[nodiscard]] bool has_track(int deck_index) const noexcept;

private:
    [[nodiscard]] ohs::deck::Deck& deck(int index) noexcept;
    [[nodiscard]] const ohs::deck::Deck& deck(int index) const noexcept;
    [[nodiscard]] static PlaybackCommandError map_transport_error(ohs::deck::TransportError error);

    ohs::audio::AudioEngine& engine_;
    ohs::deck::Deck deck_a_;
    ohs::deck::Deck deck_b_;
};

} // namespace ohs::app
