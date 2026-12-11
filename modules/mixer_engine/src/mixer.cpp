#include <ohs/mix/mixer.hpp>

namespace ohs::mix {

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
    if (!index_valid(channel_index)) {
        return false;
    }
    ohs::audio::PlaybackState* expected = nullptr;
    return sources_[static_cast<size_t>(channel_index)].state.compare_exchange_strong(
        expected, &source, std::memory_order_release, std::memory_order_acquire);
}

void Mixer::unbind(int channel_index, ohs::audio::PlaybackState& source)
{
    if (!index_valid(channel_index)) {
        return;
    }
    auto& slot = sources_[static_cast<size_t>(channel_index)];
    if (slot.state.load(std::memory_order_acquire) == &source) {
        slot.state.store(nullptr, std::memory_order_release);
    }
}

void Mixer::unbind_source(ohs::audio::PlaybackState& source)
{
    for (auto& slot : sources_) {
        if (slot.state.load(std::memory_order_acquire) == &source) {
            slot.state.store(nullptr, std::memory_order_release);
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

std::span<const ohs::audio::PlaybackSlot> Mixer::sources() const noexcept
{
    return sources_;
}

ohs::audio::MixPeaks Mixer::render(float master_gain, float* output, size_t frame_count,
                                   std::uint32_t channels) const
{
    std::array<float, kMixerChannelCount> gains{};
    for (size_t i = 0; i < gains.size(); ++i) {
        gains[i] = gains_[i].load(std::memory_order_relaxed);
    }
    return ohs::audio::render_channels(sources(), gains, master_gain, output, frame_count, channels);
}

} // namespace ohs::mix
