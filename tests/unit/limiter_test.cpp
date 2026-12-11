#include <ohs/dsp/limiter.hpp>

#include <gtest/gtest.h>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

constexpr float kSampleRate = 48000.0F;
constexpr float kAmp = 0.5F;

std::vector<float> make_sine(float freq, int frames)
{
    std::vector<float> samples;
    samples.reserve(static_cast<size_t>(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        const float s = kAmp * std::sin(2.0F * std::numbers::pi_v<float> * freq
                                        * static_cast<float>(i) / kSampleRate);
        samples.push_back(s);
        samples.push_back(s);
    }
    return samples;
}

void process_in_place(ohs::dsp::Limiter& limiter, std::vector<float>& samples)
{
    for (size_t i = 0; i < samples.size(); ++i) {
        samples[i] = limiter.process(samples[i], static_cast<std::uint32_t>(i % 2));
    }
}

} // namespace

TEST(Limiter, TransparentBelowCeiling)
{
    ohs::dsp::Limiter limiter;
    auto samples = make_sine(440.0F, 4800); // amplitud 0.5 < techo 0.95
    const auto original = samples;
    process_in_place(limiter, samples);
    EXPECT_EQ(samples, original); // bit a bit: el limitador no toca nada bajo el techo
}

TEST(Limiter, BrickwallCapsEverySample)
{
    ohs::dsp::Limiter limiter;
    // Señal por encima del techo en todo momento.
    std::vector<float> samples(static_cast<size_t>(4800) * 2, 1.0F);
    process_in_place(limiter, samples);
    for (const float sample : samples) {
        EXPECT_LE(std::abs(sample), ohs::dsp::Limiter::kCeiling);
    }
    // El primer sample ya está limitado (ataque inmediato).
    EXPECT_FLOAT_EQ(samples[0], ohs::dsp::Limiter::kCeiling);
}

TEST(Limiter, ReleaseRecoversAfterBurst)
{
    ohs::dsp::Limiter limiter;
    // Ráfaga saturada y luego señal baja: la ganancia debe recuperar ~1.0.
    std::vector<float> samples(static_cast<size_t>(2400) * 2, 1.0F); // 50 ms de ráfaga
    auto tail = make_sine(440.0F, 4800);
    samples.insert(samples.end(), tail.begin(), tail.end());
    process_in_place(limiter, samples);

    // Al final del release la señal debe volver a ser transparente (±1 %).
    const size_t n = samples.size();
    for (size_t i = n - 960; i < n; ++i) {
        EXPECT_NEAR(samples[i], tail[i - (n - tail.size())], 0.01F);
    }
}

TEST(Limiter, DisabledIsExactBypass)
{
    ohs::dsp::Limiter limiter;
    limiter.set_enabled(false);
    auto samples = make_sine(440.0F, 480);
    samples.insert(samples.end(), 100, 1.0F); // saturación explícita
    const auto original = samples;
    process_in_place(limiter, samples);
    EXPECT_EQ(samples, original);
}

TEST(Limiter, ChannelsLimitIndependently)
{
    ohs::dsp::Limiter limiter;
    // L saturado, R bajo: el estado de ganancia de R no hereda el recorte de L.
    std::vector<float> samples;
    for (int i = 0; i < 10; ++i) {
        samples.push_back(1.0F);
        samples.push_back(0.4F);
    }
    process_in_place(limiter, samples);
    EXPECT_FLOAT_EQ(samples[1], 0.4F); // R intacto desde el primer frame
}
