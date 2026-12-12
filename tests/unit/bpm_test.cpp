#include <ohs/audio/wav_loader.hpp>
#include <ohs/library/library_manager.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <cmath>
#include <filesystem>

namespace {

constexpr float kSampleRate = 48000.0F;

// Click-track sintético: ráfagas cortas cada `period_seconds`, amplitud 0.9.
ohs::audio::DecodedAudio make_click_track(double bpm, double seconds)
{
    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    const int period_frames = static_cast<int>(std::lround(60.0 / bpm * kSampleRate));
    const int burst = 60;
    const int frames = static_cast<int>(seconds * kSampleRate);
    audio.samples.reserve(static_cast<size_t>(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        const float s = (i % period_frames) < burst ? 0.9F : 0.0F;
        audio.samples.push_back(s);
        audio.samples.push_back(s);
    }
    return audio;
}

struct DbHarness
{
    std::filesystem::path db_path = std::filesystem::temp_directory_path() / "ohs_test_bpm.db";
    std::unique_ptr<ohs::library::LibraryManager> manager =
        std::make_unique<ohs::library::LibraryManager>(db_path);

    ~DbHarness()
    {
        manager.reset();
        std::error_code ec;
        std::filesystem::remove(db_path, ec);
    }
};

} // namespace

TEST(BpmEstimator, ClickTrackAt120Bpm)
{
    const auto beat = ohs::audio::estimate_bpm(make_click_track(120.0, 8.0));
    EXPECT_NEAR(beat.bpm, 120.0, 2.0);
    // El offset estimado cae sobre la rejilla de clicks (distancia a un click < 50 ms).
    const double offset_in_period = std::fmod(beat.first_beat_offset, 0.5);
    const double distance_to_click = std::min(offset_in_period, 0.5 - offset_in_period);
    EXPECT_LT(distance_to_click, 0.05);
}

TEST(BpmEstimator, ClickTrackAt150Bpm)
{
    const auto beat = ohs::audio::estimate_bpm(make_click_track(150.0, 8.0));
    EXPECT_NEAR(beat.bpm, 150.0, 3.0);
}

TEST(BpmEstimator, TooShortMaterialGivesZero)
{
    ohs::audio::DecodedAudio short_audio;
    short_audio.channels = 2;
    short_audio.sample_rate = 48000;
    short_audio.samples.assign(4800 * 2, 0.5F); // 0.1 s
    EXPECT_FLOAT_EQ(ohs::audio::estimate_bpm(short_audio).bpm, 0.0F);
}

TEST(BpmEstimator, SilenceGivesZero)
{
    ohs::audio::DecodedAudio silence;
    silence.channels = 2;
    silence.sample_rate = 48000;
    silence.samples.assign(48000 * 2 * 8, 0.0F);
    EXPECT_FLOAT_EQ(ohs::audio::estimate_bpm(silence).bpm, 0.0F);
}

TEST(BpmPersistence, RoundTripAndUnanalyzed)
{
    DbHarness h;
    const auto file = ohs::test::write_fixture("ohs_bpm_track.wav", ohs::test::make_wav_bytes(8000));
    ASSERT_TRUE(h.manager->import({file}).has_value());
    const auto track_id = h.manager->track_id_by_path(file);
    ASSERT_TRUE(track_id.has_value());

    // Sin analizar: nullopt.
    const auto missing = h.manager->bpm_info(*track_id);
    ASSERT_TRUE(missing.has_value());
    EXPECT_FALSE(missing->has_value());

    // Analizar y leer.
    ASSERT_TRUE(h.manager->store_bpm(*track_id, {124.5, 0.02}).has_value());
    const auto info = h.manager->bpm_info(*track_id);
    ASSERT_TRUE(info.has_value());
    ASSERT_TRUE(info->has_value());
    EXPECT_DOUBLE_EQ((*info)->bpm, 124.5);
    EXPECT_DOUBLE_EQ((*info)->first_beat_offset, 0.02);

    // BPM no positivo = "sin analizar" (NULL).
    ASSERT_TRUE(h.manager->store_bpm(*track_id, {0.0, 0.0}).has_value());
    const auto cleared = h.manager->bpm_info(*track_id);
    ASSERT_TRUE(cleared.has_value());
    EXPECT_FALSE(cleared->has_value());

    std::filesystem::remove(file);
}
