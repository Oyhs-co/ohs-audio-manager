#include <ohs/mix/mixer.hpp>

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <vector>

namespace {

constexpr std::uint32_t kChannels = 2;

// Estado con samples activos y reproduciéndose (heap: PlaybackState no es copiable).
std::unique_ptr<ohs::audio::PlaybackState> make_playing_state(std::vector<float> samples)
{
    auto state = std::make_unique<ohs::audio::PlaybackState>();
    state->buffers[0] = std::move(samples);
    state->active_buffer.store(0);
    state->status.store(ohs::audio::PlaybackStatus::playing);
    return state;
}

void fill_slots(std::span<ohs::audio::PlaybackSlot> slots,
                std::initializer_list<ohs::audio::PlaybackState*> states)
{
    size_t i = 0;
    for (ohs::audio::PlaybackState* state : states) {
        slots[i++].state.store(state);
    }
}

} // namespace

TEST(MixerRender, EmptyChannelsOutputSilence)
{
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 1.0F, 1.0F, 1.0F};
    std::vector<float> output(3 * kChannels, 1.0F);

    const auto peaks = ohs::audio::render_channels(sources, gains, 1.0F, output.data(), 3, kChannels);

    EXPECT_EQ(output, (std::vector<float>(3 * kChannels, 0.0F)));
    EXPECT_FLOAT_EQ(peaks.left, 0.0F);
}

TEST(MixerRender, ChannelGainScalesItsDeck)
{
    auto a = make_playing_state(std::vector<float>(4, 0.8F));
    auto b = make_playing_state(std::vector<float>(4, 0.8F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    fill_slots(sources, {a.get(), b.get()});
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 0.5F, 1.0F, 1.0F};

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_channels(sources, gains, 1.0F, output.data(), 2, kChannels);

    // Canal 0 a full + canal 1 al 50 %: 0.8 + 0.4 = 1.2 → clamp 1.0.
    EXPECT_FLOAT_EQ(output[0], 1.0F);
}

TEST(MixerRender, MasterGainAppliesAfterSum)
{
    auto a = make_playing_state(std::vector<float>(4, 0.8F));
    auto b = make_playing_state(std::vector<float>(4, 0.8F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    fill_slots(sources, {a.get(), b.get()});
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 1.0F, 1.0F, 1.0F};

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_channels(sources, gains, 0.5F, output.data(), 2, kChannels);

    EXPECT_FLOAT_EQ(output[0], 0.8F); // (0.8+0.8) × 0.5
}

TEST(MixerRender, PeaksPerChannelOfFinalSignal)
{
    auto a = make_playing_state({0.5F, -0.25F, 0.1F, 0.9F});
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    fill_slots(sources, {a.get()});
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 1.0F, 1.0F, 1.0F};

    std::vector<float> output(2 * kChannels);
    const auto peaks = ohs::audio::render_channels(sources, gains, 1.0F, output.data(), 2, kChannels);

    EXPECT_FLOAT_EQ(peaks.left, 0.5F);  // muestras pares
    EXPECT_FLOAT_EQ(peaks.right, 0.9F); // muestras impares
}

TEST(Mixer, BindUnbindAndCapacity)
{
    ohs::mix::Mixer mixer;
    ohs::audio::PlaybackState s1, s2, s3, s4, s5;
    EXPECT_TRUE(mixer.bind(0, s1));
    EXPECT_TRUE(mixer.bind(1, s2));
    EXPECT_TRUE(mixer.bind(2, s3));
    EXPECT_TRUE(mixer.bind(3, s4));
    EXPECT_FALSE(mixer.bind(3, s5)); // canal ocupado
    EXPECT_FALSE(mixer.bind(99, s5)); // índice inválido

    mixer.unbind_source(s2);
    EXPECT_TRUE(mixer.bind(1, s5)); // slot liberado
    mixer.unbind(1, s5);
    mixer.unbind(1, s5); // idempotente
}

TEST(Mixer, RenderThroughBoundChannels)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(4, 0.5F));
    auto b = make_playing_state(std::vector<float>(4, 0.25F));
    ASSERT_TRUE(mixer.bind(0, *a));
    ASSERT_TRUE(mixer.bind(1, *b));
    mixer.set_gain(1, 0.5F); // fader del canal B al 50 %

    std::vector<float> output(2 * kChannels);
    const auto peaks = mixer.render(1.0F, output.data(), 2, kChannels);

    // 0.5 (canal A) + 0.25 × 0.5 (fader B) = 0.625.
    EXPECT_FLOAT_EQ(output[0], 0.625F);
    EXPECT_FLOAT_EQ(peaks.left, 0.625F);
}

TEST(Mixer, ChannelGainClamps)
{
    ohs::mix::Mixer mixer;
    mixer.set_gain(0, 42.0F);
    EXPECT_FLOAT_EQ(mixer.gain(0), 1.0F);
    mixer.set_gain(0, -3.0F);
    EXPECT_FLOAT_EQ(mixer.gain(0), 0.0F);
}

TEST(Mixer, DeviceLossDetectionViaSources)
{
    ohs::mix::Mixer mixer;
    auto playing = make_playing_state(std::vector<float>(4, 0.5F));
    ASSERT_TRUE(mixer.bind(0, *playing));
    std::atomic<bool> lost{false};

    ohs::audio::process_device_notification(mixer.sources(), lost, ohs::audio::DeviceEventType::stopped);
    EXPECT_TRUE(lost.load());

    auto paused = make_playing_state(std::vector<float>(4, 0.5F));
    paused->status.store(ohs::audio::PlaybackStatus::paused);
    ohs::mix::Mixer mixer2;
    ASSERT_TRUE(mixer2.bind(0, *paused));
    std::atomic<bool> lost2{false};
    ohs::audio::process_device_notification(mixer2.sources(), lost2, ohs::audio::DeviceEventType::stopped);
    EXPECT_FALSE(lost2.load());
}

TEST(Mixer, MasterClampWithNaN)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(4, 0.5F));
    ASSERT_TRUE(mixer.bind(0, *a));

    std::vector<float> output(2 * kChannels, 1.0F);
    mixer.render(ohs::audio::clamp_gain(std::numeric_limits<float>::quiet_NaN()), output.data(), 2, kChannels);
    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
}
