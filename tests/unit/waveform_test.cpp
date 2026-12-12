#include <ohs/audio/wav_loader.hpp>
#include <ohs/library/library_manager.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <filesystem>

namespace {

ohs::audio::DecodedAudio make_audio(int frames, float amplitude)
{
    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    audio.samples.reserve(static_cast<size_t>(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        audio.samples.push_back(amplitude);
        audio.samples.push_back(amplitude);
    }
    return audio;
}

struct DbHarness
{
    std::filesystem::path db_path = std::filesystem::temp_directory_path() / "ohs_test_waveform.db";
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

TEST(Waveform, ConstantAmplitudeGivesFlatBuckets)
{
    const auto buckets = ohs::audio::compute_waveform(make_audio(4800, 0.5F), 100);
    ASSERT_EQ(buckets.size(), 100u * 2);
    for (size_t i = 0; i < 100; ++i) {
        EXPECT_FLOAT_EQ(buckets[i * 2], 0.5F);     // min
        EXPECT_FLOAT_EQ(buckets[i * 2 + 1], 0.5F); // max
    }
}

TEST(Waveform, SilenceGivesZeroBuckets)
{
    const auto buckets = ohs::audio::compute_waveform(make_audio(2400, 0.0F), 10);
    ASSERT_EQ(buckets.size(), 10u * 2);
    for (const float value : buckets) {
        EXPECT_FLOAT_EQ(value, 0.0F);
    }
}

TEST(Waveform, BucketCountRespectedEvenWithLongTrack)
{
    const auto buckets = ohs::audio::compute_waveform(make_audio(96000, 0.3F), 16);
    EXPECT_EQ(buckets.size(), 16u * 2);
}

TEST(Waveform, EmptyAudioGivesEmptyWaveform)
{
    ohs::audio::DecodedAudio empty;
    EXPECT_TRUE(ohs::audio::compute_waveform(empty, 100).empty());
}

TEST(Waveform, ZeroBucketsGivesEmpty)
{
    EXPECT_TRUE(ohs::audio::compute_waveform(make_audio(100, 0.5F), 0).empty());
}

TEST(WaveformCache, RoundTripThroughDatabase)
{
    DbHarness h;
    const auto file = ohs::test::write_fixture("ohs_wf_track.wav", ohs::test::make_wav_bytes(8000));
    ASSERT_TRUE(h.manager->import({file}).has_value());
    const auto track_id = h.manager->track_id_by_path(file);
    ASSERT_TRUE(track_id.has_value());

    // Sin caché: nullopt.
    const auto missing = h.manager->waveform(*track_id);
    ASSERT_TRUE(missing.has_value());
    EXPECT_FALSE(missing->has_value());

    const std::vector<float> buckets{0.1F, -0.2F, 0.3F, -0.4F};
    ASSERT_TRUE(h.manager->store_waveform(*track_id, buckets).has_value());

    const auto loaded = h.manager->waveform(*track_id);
    ASSERT_TRUE(loaded.has_value());
    ASSERT_TRUE(loaded->has_value());
    EXPECT_EQ(**loaded, buckets);

    // Recalcular sobrescribe la caché.
    const std::vector<float> updated{0.5F, 0.5F};
    ASSERT_TRUE(h.manager->store_waveform(*track_id, updated).has_value());
    const auto reloaded = h.manager->waveform(*track_id);
    ASSERT_TRUE(reloaded.has_value());
    EXPECT_EQ(**reloaded, updated);

    std::filesystem::remove(file);
}
