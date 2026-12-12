#pragma once

#include <ohs/audio/audio_engine.hpp>
#include <ohs/audio/playback_core.hpp>
#include <ohs/audio/wav_loader.hpp>
#include <ohs/dsp/three_band_eq.hpp>

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace ohs::deck {

enum class TransportError
{
    no_track_loaded,
    invalid_transition,
};

// Un reproductor independiente (glosario §22): pista propia, transporte
// completo y volumen propio. No sabe de wx ni de la UI. Debe sobrevivir
// mientras esté registrado en el motor (el callback referencia su estado).
class Deck
{
public:
    // Se registra en el motor al construir y se quita al destruir.
    Deck(std::string id, ohs::audio::AudioEngine& engine);
    ~Deck();

    Deck(const Deck&) = delete;
    Deck& operator=(const Deck&) = delete;

    // Carga síncrona; llamar desde un worker, no desde el hilo de UI.
    [[nodiscard]] std::expected<void, ohs::audio::LoadError>
    load(const std::filesystem::path& path, std::string display_name);

    [[nodiscard]] std::expected<void, TransportError> play();   // desde cualquier estado: reinicia
    [[nodiscard]] std::expected<void, TransportError> pause();  // solo desde playing
    [[nodiscard]] std::expected<void, TransportError> resume(); // solo desde paused
    [[nodiscard]] std::expected<void, TransportError> stop();   // playing/paused/finished → idle

    void set_volume(float gain) noexcept; // clamp [0,1]; volumen del deck, no del master
    [[nodiscard]] float volume() const noexcept;

    // EQ de tres bandas del deck (VS-02.6): banda 0 = graves, 1 = medios, 2 = agudos.
    // Ganancia [0,1]: 1 = neutro, 0 = banda a −24 dB. Clamp en el EQ.
    void set_band_gain(int band, float gain) noexcept;
    [[nodiscard]] float band_gain(int band) const noexcept;

    [[nodiscard]] const std::string& id() const noexcept;
    [[nodiscard]] bool has_track() const noexcept;
    [[nodiscard]] const std::string& track_name() const noexcept;
    // Ruta del archivo cargado (para vincular con la biblioteca); vacía si no hay pista.
    [[nodiscard]] const std::filesystem::path& track_path() const noexcept;
    [[nodiscard]] ohs::audio::PlaybackStatus status() const noexcept;
    [[nodiscard]] std::uint64_t position_frames() const noexcept;
    [[nodiscard]] double duration_seconds() const noexcept;

    [[nodiscard]] ohs::audio::PlaybackState& state() noexcept;

private:
    std::string id_;
    ohs::audio::AudioEngine& engine_;
    ohs::audio::PlaybackState state_;
    ohs::dsp::ThreeBandEq eq_;
    std::optional<ohs::audio::DecodedAudio> track_;
    std::string track_name_;
    std::filesystem::path track_path_;
};

} // namespace ohs::deck
