#pragma once

#include <ohs/audio/playback_core.hpp>

#include <array>
#include <atomic>

namespace ohs::mix {

// Curvas de crossfader (VS-02.5): definen los factores por canal según posición
// [0=A, 1=B]. Equal-power: cos/sin — estándar DJ (centro a −3 dB por canal).
enum class CrossfadeCurve
{
    linear,
    constant_power,
};

inline constexpr std::size_t kMixerChannelCount = ohs::audio::kMaxPlaybackSlots; // 4 (§6.1: preasignado)

// Mezclador de capacidad fija (VS-02.3/02.7). Contrato de ruteo:
//   deck → canal (fuente + fader [+ EQ]) → master → clamp → salida
//   deck → canal marcado como cue → bus cue pre-fader/PFL (sin salida física
//   hasta disponer de hardware con salidas independientes, §2.3)
// Todo atómico: el callback lee, la UI escribe, sin locks (§6.1).
class Mixer
{
public:
    Mixer(); // faders a 1.0 y crossfader al centro (equal-power)

    // Vincula una fuente a un canal; false si el canal ya está ocupado.
    [[nodiscard]] bool bind(int channel_index, ohs::audio::PlaybackState& source);

    // Ídem, con procesador por canal (VS-02.6: EQ del deck). `processor` debe
    // sobrevivir mientras esté vinculado.
    [[nodiscard]] bool bind(int channel_index, ohs::audio::PlaybackState& source,
                            ohs::audio::ChannelProcessor* processor);

    // Desvincula el canal si su fuente es exactamente `source`.
    void unbind(int channel_index, ohs::audio::PlaybackState& source);

    // Busca y desvincula `source` en cualquier canal (deRegistro por RAII).
    void unbind_source(ohs::audio::PlaybackState& source);

    void set_gain(int channel_index, float gain) noexcept; // clamp [0,1]
    [[nodiscard]] float gain(int channel_index) const noexcept;

    // Crossfader (VS-02.5): factor adicional sobre los canales 0 (A) y 1 (B).
    void set_crossfader(float position, CrossfadeCurve curve) noexcept;
    [[nodiscard]] float crossfader_position() const noexcept;
    [[nodiscard]] CrossfadeCurve crossfader_curve() const noexcept;

    // Bus cue (VS-02.7): marca/unmarca el canal para la preescucha lógica.
    void set_cue(int channel_index, bool enabled) noexcept;
    [[nodiscard]] bool cue(int channel_index) const noexcept;
    [[nodiscard]] bool any_cue() const noexcept;

    [[nodiscard]] std::span<const ohs::audio::PlaybackSlot> sources() const noexcept;

    // Render de buses (VS-02.7): master (con faders/crossfader/master) y, si
    // `cue_out` no es null, el bus cue pre-fader. Devuelve los picos de ambos.
    [[nodiscard]] ohs::audio::BusPeaks render(float master_gain, float* master_out, float* cue_out,
                                              size_t frame_count, std::uint32_t channels) const;

private:
    [[nodiscard]] bool index_valid(int channel_index) const noexcept;

    std::array<ohs::audio::PlaybackSlot, kMixerChannelCount> sources_{};
    std::array<std::atomic<float>, kMixerChannelCount> gains_{};
    std::array<std::atomic<ohs::audio::ChannelProcessor*>, kMixerChannelCount> processors_{};
    std::array<std::atomic<bool>, kMixerChannelCount> cue_{};
    std::atomic<float> crossfader_position_{0.5F};
    std::atomic<int> crossfader_curve_{static_cast<int>(CrossfadeCurve::constant_power)};
};

} // namespace ohs::mix
