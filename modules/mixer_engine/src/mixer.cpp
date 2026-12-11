#include <ohs/mix/mixer.hpp>

#include <cmath>

namespace ohs::mix {

namespace {

// Factores del crossfader por posición y curva (VS-02.5).
void crossfade_factors(float position, CrossfadeCurve curve, float& factor_a, float& factor_b)
{
    position = ohs::audio::clamp_gain(position);
    if (curve == CrossfadeCurve::linear) {
        factor_a = 1.0F - position;
        factor_b = position;
        return;
    }
    const float angle = position * 1.57079637F; // π/2
    factor_a = std::cos(angle);
    factor_b = std::sin(angle);
}

} // namespace

Mixer::Mixer()
{
    for (auto& gain : gains_) {
        gain.store(1.0F, std::memory_order_relaxed);
    }
}

bool Mixer::index_valid(int channel_index) const noexcept
{
    return channel_index >= 0 && static_cast<size_t>(channel_index) < sources_.size();
}

bool Mixer::bind(int channel_index, ohs::audio::PlaybackState& source)
{
    return bind(channel_index, source, nullptr);
}

bool Mixer::bind(int channel_index, ohs::audio::PlaybackState& source,
                 ohs::audio::ChannelProcessor* processor)
{
    if (!index_valid(channel_index)) {
        return false;
    }
    const size_t index = static_cast<size_t>(channel_index);
    ohs::audio::PlaybackState* expected = nullptr;
    if (!sources_[index].state.compare_exchange_strong(expected, &source, std::memory_order_release,
                                                       std::memory_order_acquire)) {
        return false;
    }
    processors_[index].store(processor, std::memory_order_release);
    return true;
}

void Mixer::unbind(int channel_index, ohs::audio::PlaybackState& source)
{
    if (!index_valid(channel_index)) {
        return;
    }
    auto& slot = sources_[static_cast<size_t>(channel_index)];
    if (slot.state.load(std::memory_order_acquire) == &source) {
        slot.state.store(nullptr, std::memory_order_release);
        processors_[static_cast<size_t>(channel_index)].store(nullptr, std::memory_order_release);
        cue_[static_cast<size_t>(channel_index)].store(false, std::memory_order_release);
    }
}

void Mixer::unbind_source(ohs::audio::PlaybackState& source)
{
    for (size_t i = 0; i < sources_.size(); ++i) {
        if (sources_[i].state.load(std::memory_order_acquire) == &source) {
            sources_[i].state.store(nullptr, std::memory_order_release);
            processors_[i].store(nullptr, std::memory_order_release);
            cue_[i].store(false, std::memory_order_release);
        }
    }
}

void Mixer::set_gain(int channel_index, float gain) noexcept
{
    if (index_valid(channel_index)) {
        gains_[static_cast<size_t>(channel_index)].store(ohs::audio::clamp_gain(gain),
                                                         std::memory_order_relaxed);
    }
}

float Mixer::gain(int channel_index) const noexcept
{
    if (!index_valid(channel_index)) {
        return 0.0F;
    }
    return gains_[static_cast<size_t>(channel_index)].load(std::memory_order_acquire);
}

void Mixer::set_crossfader(float position, CrossfadeCurve curve) noexcept
{
    crossfader_position_.store(ohs::audio::clamp_gain(position), std::memory_order_relaxed);
    crossfader_curve_.store(static_cast<int>(curve), std::memory_order_relaxed);
}

float Mixer::crossfader_position() const noexcept
{
    return crossfader_position_.load(std::memory_order_acquire);
}

CrossfadeCurve Mixer::crossfader_curve() const noexcept
{
    return static_cast<CrossfadeCurve>(crossfader_curve_.load(std::memory_order_acquire));
}

void Mixer::set_cue(int channel_index, bool enabled) noexcept
{
    if (index_valid(channel_index)) {
        cue_[static_cast<size_t>(channel_index)].store(enabled, std::memory_order_relaxed);
    }
}

bool Mixer::cue(int channel_index) const noexcept
{
    return index_valid(channel_index) && cue_[static_cast<size_t>(channel_index)].load(std::memory_order_acquire);
}

bool Mixer::any_cue() const noexcept
{
    for (const auto& flag : cue_) {
        if (flag.load(std::memory_order_acquire)) {
            return true;
        }
    }
    return false;
}

std::span<const ohs::audio::PlaybackSlot> Mixer::sources() const noexcept
{
    return sources_;
}

ohs::audio::BusPeaks Mixer::render(float master_gain, float* master_out, float* cue_out,
                                   size_t frame_count, std::uint32_t channels) const
{
    std::array<ohs::audio::ChannelRender, kMixerChannelCount> bus{};
    float factor_a = 1.0F;
    float factor_b = 1.0F;
    crossfade_factors(crossfader_position_.load(std::memory_order_relaxed),
                      static_cast<CrossfadeCurve>(crossfader_curve_.load(std::memory_order_relaxed)),
                      factor_a, factor_b);
    for (size_t i = 0; i < bus.size(); ++i) {
        bus[i].slot.state.store(sources_[i].state.load(std::memory_order_acquire),
                                std::memory_order_release);
        bus[i].fader = gains_[i].load(std::memory_order_relaxed);
        bus[i].cue = cue_[i].load(std::memory_order_relaxed);
        bus[i].processor = processors_[i].load(std::memory_order_relaxed);
    }
    bus[0].fader *= factor_a;
    bus[1].fader *= factor_b;
    return ohs::audio::render_buses(bus, master_gain, master_out, cue_out, frame_count, channels);
}

} // namespace ohs::mix
