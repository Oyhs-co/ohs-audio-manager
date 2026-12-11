#pragma once

#include <ohs/audio/playback_core.hpp>

#include <array>
#include <atomic>

namespace ohs::dsp {

// Limitador de seguridad del bus master (VS-02.8): techo fijo (0.95), ataque
// inmediato y release exponencial (~125 ms a 48 kHz). Por muestra, sin locks ni
// allocations (§6.1). Ganancia independiente por canal: al limitar puede mover
// levemente la imagen estéreo; aceptable para un limitador de protección.
class Limiter final : public ohs::audio::ChannelProcessor
{
public:
    static constexpr float kCeiling = 0.95F;

    void set_enabled(bool enabled) noexcept;
    [[nodiscard]] bool enabled() const noexcept;

    // ChannelProcessor: aplica techo con release suave; transparente bajo el techo.
    [[nodiscard]] float process(float sample, std::uint32_t channel) noexcept override;

private:
    std::atomic<bool> enabled_{true};
    std::array<float, 2> gain_{1.0F, 1.0F}; // solo el callback toca el estado
};

} // namespace ohs::dsp
