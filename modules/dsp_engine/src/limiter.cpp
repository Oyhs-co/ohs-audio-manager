#include <ohs/dsp/limiter.hpp>

#include <cmath>

namespace ohs::dsp {

namespace {
// Recovery por muestra a 48 kHz: ~125 ms para recuperar el 95 % del rango.
constexpr float kReleaseCoefficient = 0.0005F;
} // namespace

void Limiter::set_enabled(bool enabled) noexcept
{
    enabled_.store(enabled, std::memory_order_relaxed);
}

bool Limiter::enabled() const noexcept
{
    return enabled_.load(std::memory_order_acquire);
}

float Limiter::process(float sample, std::uint32_t channel) noexcept
{
    if (!enabled_.load(std::memory_order_relaxed)) {
        return sample;
    }
    auto& gain = gain_[channel < 2 ? channel : 0]; // defensa: >2 canales comparten estado
    const float magnitude = std::abs(sample);
    const float target = magnitude > kCeiling ? kCeiling / magnitude : 1.0F;
    if (target <= gain) {
        gain = target; // ataque inmediato; con target == gain se mantiene el techo
    } else {
        gain += (1.0F - gain) * kReleaseCoefficient; // release exponencial
    }
    return sample * gain;
}

} // namespace ohs::dsp
