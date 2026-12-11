#include <ohs/audio/playback_core.hpp>

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <vector>

namespace {

constexpr std::uint32_t kChannels = 2;

// Harness: un estado con samples ya activos y reproduciéndose, registrado en un slot.
struct MixHarness
{
    ohs::audio::PlaybackState state;
    ohs::audio::PlaybackSlot slot;

    explicit MixHarness(std::vector<float> samples)
    {
        state.buffers[0] = std::move(samples);
        state.active_buffer.store(0);
        state.status.store(ohs::audio::PlaybackStatus::playing);
        slot.state.store(&state);
    }
};

} // namespace

TEST(PlaybackMix, EmptySlotsOutputSilence)
{
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    std::vector<float> output(3 * kChannels, 1.0F);

    const auto peaks = ohs::audio::render_mix(slots, 1.0F, output.data(), 3, kChannels);

    EXPECT_EQ(output, (std::vector<float>(3 * kChannels, 0.0F)));
    EXPECT_FLOAT_EQ(peaks.left, 0.0F);
    EXPECT_FLOAT_EQ(peaks.right, 0.0F);
}

TEST(PlaybackMix, RendersDeckAndAdvancesPosition)
{
    MixHarness harness({0.1F, 0.2F, 0.3F, 0.4F, 0.5F, 0.6F, 0.7F, 0.8F}); // 4 frames
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&harness.state);

    std::vector<float> output(3 * kChannels);
    ohs::audio::render_mix(slots, 1.0F, output.data(), 3, kChannels);

    EXPECT_FLOAT_EQ(output[0], 0.1F);
    EXPECT_FLOAT_EQ(output[5], 0.6F);
    EXPECT_EQ(harness.state.read_frame.load(), 3u);
    EXPECT_EQ(harness.state.status.load(), ohs::audio::PlaybackStatus::playing);
}

TEST(PlaybackMix, SumsTwoDecksWithClamp)
{
    MixHarness a(std::vector<float>(4, 0.8F));
    MixHarness b(std::vector<float>(4, 0.8F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&a.state);
    slots[1].state.store(&b.state);

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_mix(slots, 1.0F, output.data(), 2, kChannels);

    // 0.8 + 0.8 = 1.6 → clamp a 1.0 sin desbordar.
    EXPECT_FLOAT_EQ(output[0], 1.0F);
    EXPECT_FLOAT_EQ(output[1], 1.0F);
}

TEST(PlaybackMix, MasterGainAppliesAfterSum)
{
    MixHarness a(std::vector<float>(4, 0.8F));
    MixHarness b(std::vector<float>(4, 0.8F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&a.state);
    slots[1].state.store(&b.state);

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_mix(slots, 0.5F, output.data(), 2, kChannels);

    EXPECT_FLOAT_EQ(output[0], 0.8F); // (0.8+0.8) × 0.5
}

TEST(PlaybackMix, FinishedDeckMarksStatusAndPadsSilence)
{
    MixHarness harness({0.5F, 0.5F, 0.5F, 0.5F}); // 2 frames
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&harness.state);

    std::vector<float> output(6 * kChannels);
    ohs::audio::render_mix(slots, 1.0F, output.data(), 6, kChannels);

    // 2 frames de datos (muestras 0-3) y el resto silencio.
    EXPECT_FLOAT_EQ(output[0], 0.5F);
    EXPECT_FLOAT_EQ(output[3], 0.5F);
    EXPECT_FLOAT_EQ(output[4], 0.0F);
    EXPECT_EQ(harness.state.status.load(), ohs::audio::PlaybackStatus::finished);
    EXPECT_EQ(harness.state.read_frame.load(), 2u);
}

TEST(PlaybackMix, PausedDeckContributesNothing)
{
    MixHarness harness(std::vector<float>(8, 0.5F));
    harness.state.status.store(ohs::audio::PlaybackStatus::paused);
    harness.state.read_frame.store(2);
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&harness.state);

    std::vector<float> output(2 * kChannels, 1.0F);
    ohs::audio::render_mix(slots, 1.0F, output.data(), 2, kChannels);

    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
    EXPECT_EQ(harness.state.read_frame.load(), 2u); // no avanza
}

TEST(PlaybackMix, PrepareSwapsTrackForNextBlock)
{
    MixHarness harness(std::vector<float>(8, 0.25F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&harness.state);

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_mix(slots, 1.0F, output.data(), 2, kChannels);
    ASSERT_FLOAT_EQ(output[0], 0.25F);

    // El deck prepara otro track (como al cargar/reproducir): flip de buffer.
    const std::vector<float> new_track(8, 0.75F);
    harness.state.prepare(new_track.data(), new_track.size());
    harness.state.status.store(ohs::audio::PlaybackStatus::playing);

    ohs::audio::render_mix(slots, 1.0F, output.data(), 2, kChannels);
    EXPECT_FLOAT_EQ(output[0], 0.75F);
    EXPECT_EQ(harness.state.read_frame.load(), 2u);
}

TEST(PlaybackMix, StoppedWithPlayingDeckMarksDeviceLost)
{
    MixHarness harness(std::vector<float>(4, 0.5F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&harness.state);
    std::atomic<bool> lost{false};

    ohs::audio::process_device_notification(slots, lost, ohs::audio::DeviceEventType::stopped);
    EXPECT_TRUE(lost.load());
}

TEST(PlaybackMix, StoppedWithPausedDeckIsNotLoss)
{
    MixHarness harness(std::vector<float>(4, 0.5F));
    harness.state.status.store(ohs::audio::PlaybackStatus::paused);
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&harness.state);
    std::atomic<bool> lost{false};

    ohs::audio::process_device_notification(slots, lost, ohs::audio::DeviceEventType::stopped);
    EXPECT_FALSE(lost.load());
}

TEST(PlaybackMix, MasterClampsNaNToSilence)
{
    MixHarness harness(std::vector<float>(4, 0.5F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
    slots[0].state.store(&harness.state);

    std::vector<float> output(2 * kChannels);
    const auto peaks = ohs::audio::render_mix(
        slots, ohs::audio::clamp_gain(std::numeric_limits<float>::quiet_NaN()), output.data(), 2, kChannels);

    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
    EXPECT_FLOAT_EQ(peaks.left, 0.0F);
}
