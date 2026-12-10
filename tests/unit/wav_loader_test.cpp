#include <ohs/audio/wav_loader.hpp>

#include <gtest/gtest.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

void append_u16(std::string& out, std::uint16_t value)
{
    out.push_back(static_cast<char>(value & 0xFF));
    out.push_back(static_cast<char>((value >> 8) & 0xFF));
}

void append_u32(std::string& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<char>((value >> (i * 8)) & 0xFF));
    }
}

// WAV PCM16 mono 8 kHz con amplitud reconocible.
std::string make_wav_bytes(int frames)
{
    const std::uint32_t data_size = static_cast<std::uint32_t>(frames) * 2;
    std::string bytes;
    bytes += "RIFF";
    append_u32(bytes, 36 + data_size);
    bytes += "WAVE";
    bytes += "fmt ";
    append_u32(bytes, 16);
    append_u16(bytes, 1);  // PCM
    append_u16(bytes, 1);  // mono
    append_u32(bytes, 8000);
    append_u32(bytes, 16000);
    append_u16(bytes, 2);
    append_u16(bytes, 16);
    bytes += "data";
    append_u32(bytes, data_size);
    for (int i = 0; i < frames; ++i) {
        append_u16(bytes, static_cast<std::uint16_t>((i % 100) * 300));
    }
    return bytes;
}

std::filesystem::path write_fixture(const std::string& filename, const std::string& bytes)
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() / filename;
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return path;
}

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
