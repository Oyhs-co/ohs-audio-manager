#pragma once

#include <ohs/audio/playback_core.hpp>

#include <array>
#include <atomic>

namespace ohs::dsp {

// Biquad RBJ (direct form I) con estado por canal; solo el callback de audio
// lo usa y actualiza.
struct Biquad
{
    float b0{1.0F}, b1{0.0F}, b2{0.0F}, a1{0.0F}, a2{0.0F};
    float x1{0.0F}, x2{0.0F}, y1{0.0F}, y2{0.0F};
};

// EQ de tres bandas de corte (VS-02.6): graves (shelf 250 Hz), medios (peak 1 kHz),
// agudos (shelf 4 kHz). Ganancia por banda [0,1]: 1 = neutro (identidad), 0 = −24 dB.
// Sin boost: el limitador llega en VS-02.8. Coeficientes RBJ recalculados perezosamente
// desde el propio callback cuando cambian las ganancias (sin swaps no atómicos).
// Diseñado para 48 kHz estéreo (formato fijo del proyecto, §14.2).
class ThreeBandEq final : public ohs::audio::ChannelProcessor
{
public:
    static constexpr int kBandCount = 3; // 0 = graves, 1 = medios, 2 = agudos

    void set_band_gain(int band, float gain) noexcept; // clamp [0,1]
    [[nodiscard]] float band_gain(int band) const noexcept;

    // ChannelProcessor: encadena low → mid → high con estado por canal.
    [[nodiscard]] float process(float sample, std::uint32_t channel) noexcept override;

private:
    void update_coefficients_if_needed() noexcept;

    std::array<std::atomic<float>, kBandCount> gains_{1.0F, 1.0F, 1.0F};
    std::atomic<std::uint32_t> revision_{0};
    std::uint32_t applied_revision_{0xFFFFFFFFu}; // solo el callback lo consulta/escribe
    bool bypass_{true};                           // EQ neutro → identidad bit a bit
    std::array<Biquad, kBandCount> left_{};       // solo el callback toca el estado
    std::array<Biquad, kBandCount> right_{};
};

} // namespace ohs::dsp
