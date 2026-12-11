#include <ohs/audio/wav_loader.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <filesystem>
#include <string>

namespace {

using ohs::test::make_wav_bytes;
using ohs::test::write_fixture;

} // namespace

TEST(WavLoader, ValidMonoWavDecodesToStereo48k)
{
    const auto path = write_fixture("ohs_test_tone.wav", make_wav_bytes(100));
    const auto result = ohs::audio::load_audio_file(path);
    std::filesystem::remove(path);

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result->channels, 2u);
    EXPECT_EQ(result->sample_rate, 48000u);
    // 100 frames a 8 kHz son 12,5 ms → a 48 kHz son 600 frames (ratio ×6, ±margen del resampler).
    EXPECT_GE(result->samples.size(), static_cast<size_t>(580) * 2);
    EXPECT_LE(result->samples.size(), static_cast<size_t>(620) * 2);
    EXPECT_GT(std::ranges::count_if(result->samples, [](float s) { return s != 0.0F; }), 0);
    EXPECT_GT(result->duration_seconds, 0.0);
    EXPECT_LT(result->duration_seconds, 0.05);
}

TEST(WavLoader, MissingFileFails)
{
    const auto result = ohs::audio::load_audio_file("ohs_no_existe_seguro.wav");
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::audio::LoadError::file_not_found);
}

TEST(WavLoader, CorruptBytesFail)
{
    const auto path = write_fixture("ohs_test_corrupt.wav", "esto no es un wav");
    const auto result = ohs::audio::load_audio_file(path);
    std::filesystem::remove(path);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::audio::LoadError::decode_failed);
}

TEST(WavLoader, EmptyFileFails)
{
    const auto path = write_fixture("ohs_test_empty.wav", "");
    const auto result = ohs::audio::load_audio_file(path);
    std::filesystem::remove(path);

    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::audio::LoadError::decode_failed);
}
