#include <ohs/audio/playback_core.hpp>

#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>

namespace {

constexpr std::uint32_t kChannels = 2;

std::vector<float> make_samples(size_t frames)
{
    std::vector<float> samples(frames * kChannels);
    std::ranges::generate(samples, [i = 0]() mutable { return static_cast<float>(i++ % 7) * 0.1F; });
    return samples;
}

} // namespace

TEST(PlaybackCore, IdleOutputsSilenceWithoutTouchingPosition)
{
    ohs::audio::PlaybackState state;
    state.samples = make_samples(4);
    state.status.store(ohs::audio::PlaybackStatus::idle);

    std::vector<float> output(2 * kChannels, 1.0F);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);

    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
    EXPECT_EQ(state.read_frame.load(), 0u);
}

TEST(PlaybackCore, RendersFramesAndAdvancesPosition)
{
    ohs::audio::PlaybackState state;
    state.reset(make_samples(8).data(), 16);

    std::vector<float> output(3 * kChannels);
    ohs::audio::render_playback(state, output.data(), 3, kChannels);

    EXPECT_EQ(output[0], state.samples[0]);
    EXPECT_EQ(output[1], state.samples[1]);
    EXPECT_EQ(output[4], state.samples[4]);
    EXPECT_EQ(state.read_frame.load(), 3u);
    EXPECT_EQ(state.status.load(), ohs::audio::PlaybackStatus::playing);
}

TEST(PlaybackCore, PausedOutputsSilenceWithoutAdvancing)
{
    ohs::audio::PlaybackState state;
    state.reset(make_samples(8).data(), 16);
    state.read_frame.store(2);
    state.status.store(ohs::audio::PlaybackStatus::paused);

    std::vector<float> output(2 * kChannels, 1.0F);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);

    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
    EXPECT_EQ(state.read_frame.load(), 2u);
}

TEST(PlaybackCore, VolumeZeroSilencesWhilePlaying)
{
    ohs::audio::PlaybackState state;
    state.reset(make_samples(8).data(), 16);
    state.gain.store(0.0F);

    std::vector<float> output(2 * kChannels, 1.0F);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);

    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
    EXPECT_EQ(state.read_frame.load(), 2u); // sigue consumiendo aunque suene mudo
}

TEST(PlaybackCore, VolumeHalfScalesSamples)
{
    ohs::audio::PlaybackState state;
    state.samples = {0.5F, -0.5F, 0.5F, -0.5F};
    state.status.store(ohs::audio::PlaybackStatus::playing);
    state.gain.store(0.5F);

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);

    EXPECT_FLOAT_EQ(output[0], 0.25F);
    EXPECT_FLOAT_EQ(output[1], -0.25F);
}

TEST(PlaybackCore, GainChangeAppliesOnNextRender)
{
    ohs::audio::PlaybackState state;
    state.samples = {1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F}; // 4 frames
    state.status.store(ohs::audio::PlaybackStatus::playing);

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);
    EXPECT_FLOAT_EQ(output[0], 1.0F);

    state.gain.store(0.25F);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);
    EXPECT_FLOAT_EQ(output[0], 0.25F);
}

TEST(PlaybackCore, PublishesPerChannelPeaksWithGain)
{
    ohs::audio::PlaybackState state;
    state.samples = {0.5F, -1.0F, 0.25F, 0.0F}; // 2 frames: L/R
    state.status.store(ohs::audio::PlaybackStatus::playing);
    state.gain.store(0.5F);

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);

    EXPECT_FLOAT_EQ(state.level_left.load(), 0.25F);  // pico de |0.5, 0.25| × 0.5
    EXPECT_FLOAT_EQ(state.level_right.load(), 0.5F);  // pico de |−1.0, 0.0| × 0.5
}

TEST(PlaybackCore, LevelsZeroWhenNotPlaying)
{
    ohs::audio::PlaybackState state;
    state.samples = {1.0F, 1.0F, 1.0F, 1.0F};
    state.level_left.store(0.9F);
    state.level_right.store(0.9F);
    state.status.store(ohs::audio::PlaybackStatus::paused);

    std::vector<float> output(2 * kChannels);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);

    EXPECT_FLOAT_EQ(state.level_left.load(), 0.0F);
    EXPECT_FLOAT_EQ(state.level_right.load(), 0.0F);
}

TEST(PlaybackCore, StoppedWhilePlayingMarksDeviceLost)
{
    ohs::audio::PlaybackState state;
    state.status.store(ohs::audio::PlaybackStatus::playing);
    std::atomic<bool> lost{false};

    ohs::audio::process_device_notification(state, lost, ohs::audio::DeviceEventType::stopped);
    EXPECT_TRUE(lost.load());
}

TEST(PlaybackCore, StoppedWhilePausedIsNotDeviceLoss)
{
    ohs::audio::PlaybackState state;
    state.status.store(ohs::audio::PlaybackStatus::paused);
    std::atomic<bool> lost{false};

    ohs::audio::process_device_notification(state, lost, ohs::audio::DeviceEventType::stopped);
    EXPECT_FALSE(lost.load());

    ohs::audio::process_device_notification(state, lost, ohs::audio::DeviceEventType::rerouted);
    EXPECT_FALSE(lost.load());
}

TEST(PlaybackCore, EndOfFileMarksFinishedAndPadsSilence)
{
    ohs::audio::PlaybackState state;
    state.reset(make_samples(4).data(), 8);

    std::vector<float> output(6 * kChannels, 1.0F);
    ohs::audio::render_playback(state, output.data(), 6, kChannels);

    // Los 4 frames con datos y el resto silencio.
    EXPECT_EQ(output[0], state.samples[0]);
    EXPECT_EQ(output[7], state.samples[7]);
    EXPECT_EQ(output[8], 0.0F);
    EXPECT_EQ(output[11], 0.0F);
    EXPECT_EQ(state.status.load(), ohs::audio::PlaybackStatus::finished);
    EXPECT_EQ(state.read_frame.load(), 4u);
}

TEST(PlaybackCore, FinishedStaysSilentOnNextCall)
{
    ohs::audio::PlaybackState state;
    state.reset(make_samples(2).data(), 4);
    std::vector<float> output(2 * kChannels, 1.0F);
    ohs::audio::render_playback(state, output.data(), 2, kChannels);
    // Buffer exacto: el bloque actual entrega datos; finished llega en el siguiente poll.
    ASSERT_EQ(state.status.load(), ohs::audio::PlaybackStatus::playing);
    ASSERT_EQ(state.read_frame.load(), 2u);

    ohs::audio::render_playback(state, output.data(), 2, kChannels);
    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
    EXPECT_EQ(state.status.load(), ohs::audio::PlaybackStatus::finished);
}
