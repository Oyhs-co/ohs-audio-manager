#include <ohs/dsp/three_band_eq.hpp>

#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace {

constexpr float kSampleRate = 48000.0F;
constexpr float kAmp = 0.5F;

// Sine estéreo intercalado de `seconds` a `freq` Hz.
std::vector<float> make_sine(float freq, float seconds)
{
    const size_t frames = static_cast<size_t>(seconds * kSampleRate);
    std::vector<float> samples(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        const float s = kAmp * std::sin(2.0F * std::numbers::pi_v<float> * freq
                                        * static_cast<float>(i) / kSampleRate);
        samples[i * 2] = s;
        samples[i * 2 + 1] = s;
    }
    return samples;
}

// RMS del canal 0 descartando el transitorio inicial (10 %).
float rms(const std::vector<float>& samples)
{
    const size_t skip = samples.size() / 10;
    double acc = 0.0;
    size_t count = 0;
    for (size_t i = skip; i < samples.size(); i += 2) {
        acc += static_cast<double>(samples[i]) * samples[i];
        ++count;
    }
    return static_cast<float>(std::sqrt(acc / static_cast<double>(count)));
}

float attenuation_db(float rms_in, float rms_out)
{
    return 20.0F * std::log10(rms_out / rms_in);
}

} // namespace

TEST(ThreeBandEq, NeutralIsExactIdentity)
{
    ohs::dsp::ThreeBandEq eq; // todas las bandas a 1.0
    // Señal compleja: dos sines sumadas.
    auto samples = make_sine(50.0F, 0.1F);
    const auto treble = make_sine(5000.0F, 0.1F);
    for (size_t i = 0; i < samples.size(); ++i) {
        samples[i] += treble[i];
    }
    const auto original = samples;

    for (size_t i = 0; i < samples.size(); ++i) {
        samples[i] = eq.process(samples[i], static_cast<std::uint32_t>(i % 2));
    }
    EXPECT_EQ(samples, original); // identidad exacta, muestra a muestra
}

TEST(ThreeBandEq, KillLowAttenuatesBassOnly)
{
    ohs::dsp::ThreeBandEq eq;
    eq.set_band_gain(0, 0.0F); // graves a −24 dB

    auto bass = make_sine(50.0F, 0.1F);
    for (size_t i = 0; i < bass.size(); ++i) {
        bass[i] = eq.process(bass[i], static_cast<std::uint32_t>(i % 2));
    }
    const float bass_in = rms(make_sine(50.0F, 0.1F));
    EXPECT_LT(attenuation_db(bass_in, rms(bass)), -12.0F);

    auto treble = make_sine(5000.0F, 0.1F);
    for (size_t i = 0; i < treble.size(); ++i) {
        treble[i] = eq.process(treble[i], static_cast<std::uint32_t>(i % 2));
    }
    const float treble_in = rms(make_sine(5000.0F, 0.1F));
    EXPECT_GT(attenuation_db(treble_in, rms(treble)), -3.0F); // agudos casi intactos
}

TEST(ThreeBandEq, KillHighAttenuatesTrebleOnly)
{
    ohs::dsp::ThreeBandEq eq;
    eq.set_band_gain(2, 0.0F); // agudos a −24 dB

    auto treble = make_sine(8000.0F, 0.1F);
    for (size_t i = 0; i < treble.size(); ++i) {
        treble[i] = eq.process(treble[i], static_cast<std::uint32_t>(i % 2));
    }
    const float treble_in = rms(make_sine(8000.0F, 0.1F));
    EXPECT_LT(attenuation_db(treble_in, rms(treble)), -12.0F);

    auto bass = make_sine(50.0F, 0.1F);
    for (size_t i = 0; i < bass.size(); ++i) {
        bass[i] = eq.process(bass[i], static_cast<std::uint32_t>(i % 2));
    }
    const float bass_in = rms(make_sine(50.0F, 0.1F));
    EXPECT_GT(attenuation_db(bass_in, rms(bass)), -3.0F);
}

TEST(ThreeBandEq, CutMidAttenuatesMiddleBand)
{
    ohs::dsp::ThreeBandEq eq;
    eq.set_band_gain(1, 0.0F); // medios a −24 dB en 1 kHz

    auto mid = make_sine(1000.0F, 0.1F);
    for (size_t i = 0; i < mid.size(); ++i) {
        mid[i] = eq.process(mid[i], static_cast<std::uint32_t>(i % 2));
    }
    const float mid_in = rms(make_sine(1000.0F, 0.1F));
    EXPECT_LT(attenuation_db(mid_in, rms(mid)), -12.0F);
}

TEST(ThreeBandEq, BandGainClamps)
{
    ohs::dsp::ThreeBandEq eq;
    eq.set_band_gain(0, 42.0F);
    EXPECT_FLOAT_EQ(eq.band_gain(0), 1.0F);
    eq.set_band_gain(0, -3.0F);
    EXPECT_FLOAT_EQ(eq.band_gain(0), 0.0F);
    eq.set_band_gain(9, 0.5F); // banda inválida: ignorada
    EXPECT_FLOAT_EQ(eq.band_gain(0), 0.0F);
}
