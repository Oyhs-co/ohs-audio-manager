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

// Motor de audio: ciclo de vida, dispositivos y mezcla de decks registrados
// (VS-02.1). El transporte de cada deck vive en ohs::deck::Deck; el motor solo
// renderiza las ranuras registradas y gestiona el volumen master.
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

    // Solo dispositivos de salida (playback) en este hito.
    [[nodiscard]] std::expected<std::vector<AudioDeviceInfo>, AudioError> list_devices() const;

    // Abre e inicia la salida (silencio hasta que un deck suene); id vacío = predeterminado.
    // Abrir una nueva cierra la anterior de forma segura.
    [[nodiscard]] std::expected<void, AudioError> open_output(const std::string& backend_id = {});
    [[nodiscard]] std::expected<void, AudioError> close_output();
    [[nodiscard]] bool is_output_open() const noexcept;
    // Dispositivo de salida abierto actualmente; vacío si no hay ninguno.
    [[nodiscard]] std::optional<AudioDeviceInfo> active_device() const;

    // Recuperación tras pérdida de dispositivo (VS-01.9): intenta el id indicado,
    // luego el último válido y finalmente el predeterminado. Hilo de UI.
    [[nodiscard]] std::expected<void, AudioError> recover_output(const std::string& hint_id = {});

    // Registro de decks (VS-02.1): el callback renderiza hasta kMaxPlaybackSlots.
    // `state` y `processor` (si no es null) deben sobrevivir mientras estén registrados.
    [[nodiscard]] bool register_deck(PlaybackState& state, ChannelProcessor* processor = nullptr);
    void unregister_deck(PlaybackState& state);

    // Volumen master [0,1]; recorta NaN/fuera de rango. Efecto inmediato.
    void set_volume(float gain) noexcept;
    [[nodiscard]] float volume() const noexcept;

    // Fader de canal del mixer (VS-02.4): canal 0 = Deck A, 1 = Deck B.
    // Clamp [0,1]; índice inválido se ignora. Efecto inmediato.
    void set_channel_gain(int channel, float gain) noexcept;
    [[nodiscard]] float channel_gain(int channel) const noexcept;

    // Crossfader (VS-02.5): 0 = solo A, 1 = solo B, con curva equal-power.
    void set_crossfader(float position) noexcept;
    [[nodiscard]] float crossfader_position() const noexcept;

    // Bus cue lógico (VS-02.7): marca decks para preescucha pre-fader (PFL).
    // Sin salida física independiente (§2.3): el bus se computa y mide, pero no
    // se reproduce hasta tener hardware con salidas separadas.
    void set_channel_cue(int channel, bool enabled) noexcept;
    [[nodiscard]] bool channel_cue(int channel) const noexcept;
    [[nodiscard]] float cue_level_left() const noexcept;
    [[nodiscard]] float cue_level_right() const noexcept;

    // Limitador de seguridad del bus master (VS-02.8): techo fijo 0.95, on por defecto.
    void set_limiter_enabled(bool enabled) noexcept;
    [[nodiscard]] bool limiter_enabled() const noexcept;

    [[nodiscard]] bool device_lost() const noexcept;
    [[nodiscard]] float level_left() const noexcept;  // pico de la mezcla master
    [[nodiscard]] float level_right() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ohs::audio
