#include <ohs/dsp/three_band_eq.hpp>

#include <cmath>

namespace ohs::dsp {

namespace {
constexpr float kSampleRate = 48000.0F; // §14.2
constexpr float kLowShelfHz = 250.0F;
constexpr float kMidPeakHz = 1000.0F;
constexpr float kMidQ = 0.8F;
constexpr float kHighShelfHz = 4000.0F;
constexpr float kMaxCutDb = 24.0F; // gain 0 → −24 dB ("kill" práctico)
constexpr float kPi = 3.14159265F;

// Biquad RBJ normalizado por a0.
void normalize(Biquad& f, float a0)
{
    f.b0 /= a0;
    f.b1 /= a0;
    f.b2 /= a0;
    f.a1 /= a0;
    f.a2 /= a0;
}

// Shelf RBJ (low: high=false, high: high=true), slope S=1.
Biquad shelf(float fc, float db_gain, bool high)
{
    const float a = std::pow(10.0F, db_gain / 40.0F);
    const float w = 2.0F * kPi * fc / kSampleRate;
    const float cw = std::cos(w);
    const float alpha = std::sin(w) / 2.0F * std::sqrt(2.0F);
    const float sq = 2.0F * std::sqrt(a) * alpha;
    const float plus = (a + 1.0F) + (a - 1.0F) * cw;
    const float minus = (a + 1.0F) - (a - 1.0F) * cw;

    Biquad f;
    if (!high) {
        f.b0 = a * (minus + sq);
        f.b1 = 2.0F * a * ((a - 1.0F) - (a + 1.0F) * cw);
        f.b2 = a * (minus - sq);
        f.a1 = -2.0F * ((a - 1.0F) + (a + 1.0F) * cw);
        f.a2 = plus - sq;
        normalize(f, plus + sq);
    } else {
        f.b0 = a * (plus + sq);
        f.b1 = -2.0F * a * ((a - 1.0F) + (a + 1.0F) * cw);
        f.b2 = a * (plus - sq);
        f.a1 = 2.0F * ((a - 1.0F) - (a + 1.0F) * cw);
        f.a2 = minus - sq;
        normalize(f, minus + sq);
    }
    return f;
}

// Peak RBJ.
Biquad peak(float fc, float db_gain, float q)
{
    const float a = std::pow(10.0F, db_gain / 40.0F);
    const float w = 2.0F * kPi * fc / kSampleRate;
    const float cw = std::cos(w);
    const float alpha = std::sin(w) / (2.0F * q);

    Biquad f;
    f.b0 = 1.0F + alpha * a;
    f.b1 = -2.0F * cw;
    f.b2 = 1.0F - alpha * a;
    const float a0 = 1.0F + alpha / a;
    f.a1 = -2.0F * cw;
    f.a2 = 1.0F - alpha / a;
    normalize(f, a0);
    return f;
}

float process_biquad(Biquad& f, float x) noexcept
{
    const float y = f.b0 * x + f.b1 * f.x1 + f.b2 * f.x2 - f.a1 * f.y1 - f.a2 * f.y2;
    f.x2 = f.x1;
    f.x1 = x;
    f.y2 = f.y1;
    f.y1 = y;
    return y;
}

} // namespace

void ThreeBandEq::set_band_gain(int band, float gain) noexcept
{
    if (band < 0 || band >= kBandCount) {
        return;
    }
    gains_[static_cast<size_t>(band)].store(ohs::audio::clamp_gain(gain), std::memory_order_relaxed);
    revision_.fetch_add(1, std::memory_order_release);
}

float ThreeBandEq::band_gain(int band) const noexcept
{
    if (band < 0 || band >= kBandCount) {
        return 0.0F;
    }
    return gains_[static_cast<size_t>(band)].load(std::memory_order_acquire);
}

void ThreeBandEq::update_coefficients_if_needed() noexcept
{
    const std::uint32_t current = revision_.load(std::memory_order_acquire);
    if (current == applied_revision_) {
        return;
    }
    // dB de corte por banda: gain 1 → 0 dB (neutro), gain 0 → −24 dB.
    const float low_db = (gains_[0].load(std::memory_order_relaxed) - 1.0F) * kMaxCutDb;
    const float mid_db = (gains_[1].load(std::memory_order_relaxed) - 1.0F) * kMaxCutDb;
    const float high_db = (gains_[2].load(std::memory_order_relaxed) - 1.0F) * kMaxCutDb;

    // Con las tres bandas neutras, bypass bit a bit: un biquad "identidad" en
    // DF-I deja residuo numérico (polo cancelado en z=1) que no decae.
    bypass_ = low_db == 0.0F && mid_db == 0.0F && high_db == 0.0F;
    if (!bypass_) {
        left_[0] = shelf(kLowShelfHz, low_db, false);
        left_[1] = peak(kMidPeakHz, mid_db, kMidQ);
        left_[2] = shelf(kHighShelfHz, high_db, true);
        right_ = left_; // coeficientes iguales; el estado de filtro es por canal
        // Reiniciar estado al recalcular evita heredar la señal del ajuste previo.
        for (auto* chain : {&left_, &right_}) {
            for (auto& f : *chain) {
                f.x1 = f.x2 = f.y1 = f.y2 = 0.0F;
            }
        }
    }
    applied_revision_ = current;
}

float ThreeBandEq::process(float sample, std::uint32_t channel) noexcept
{
    update_coefficients_if_needed();
    if (bypass_) {
        return sample;
    }
    if (channel == 0) {
        return process_biquad(left_[2], process_biquad(left_[1], process_biquad(left_[0], sample)));
    }
    if (channel == 1) {
        return process_biquad(right_[2], process_biquad(right_[1], process_biquad(right_[0], sample)));
    }
    return sample; // defensa: formato no estéreo sin EQ
}

} // namespace ohs::dsp
