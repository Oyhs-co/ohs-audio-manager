#pragma once

#include <ohs/audio/playback_core.hpp>

#include <array>
#include <atomic>

namespace ohs::mix {

inline constexpr std::size_t kMixerChannelCount = ohs::audio::kMaxPlaybackSlots; // 4 (§6.1: preasignado)

// Mezclador de capacidad fija (VS-02.3). Contrato de ruteo:
//   deck → canal (fuente + fader) → suma → master → clamp → salida
// Canal i: fuente = PlaybackState de un deck (puntero atómico); fader = ganancia
// del canal (atómica, clamp [0,1]). Todo atómico: el callback lee, la UI
// escribe, sin locks (§6.1).
class Mixer
{
public:
    Mixer(); // faders a 1.0: los atómicos value-initialized empezarían a 0

    // Vincula una fuente a un canal; false si el canal ya está ocupado.
    [[nodiscard]] bool bind(int channel_index, ohs::audio::PlaybackState& source);

    // Desvincula el canal si su fuente es exactamente `source`.
    void unbind(int channel_index, ohs::audio::PlaybackState& source);

    // Busca y desvincula `source` en cualquier canal (deRegistro por RAII).
    void unbind_source(ohs::audio::PlaybackState& source);

    void set_gain(int channel_index, float gain) noexcept; // clamp [0,1]
    [[nodiscard]] float gain(int channel_index) const noexcept;

    [[nodiscard]] std::span<const ohs::audio::PlaybackSlot> sources() const noexcept;

    [[nodiscard]] ohs::audio::MixPeaks render(float master_gain, float* output, size_t frame_count,
                                              std::uint32_t channels) const;

private:
    [[nodiscard]] bool index_valid(int channel_index) const noexcept;

    std::array<ohs::audio::PlaybackSlot, kMixerChannelCount> sources_{};
    std::array<std::atomic<float>, kMixerChannelCount> gains_{};
};

} // namespace ohs::mix
