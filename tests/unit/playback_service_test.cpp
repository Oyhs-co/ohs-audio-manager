#include <ohs/app/playback_service.hpp>

#include <gtest/gtest.h>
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

std::filesystem::path write_tone_wav(const std::string& filename, int frames)
{
    const std::uint32_t data_size = static_cast<std::uint32_t>(frames) * 2;
    std::string bytes;
    bytes += "RIFF";
    append_u32(bytes, 36 + data_size);
    bytes += "WAVEfmt ";
    append_u32(bytes, 16);
    append_u16(bytes, 1);
    append_u16(bytes, 1);
    append_u32(bytes, 8000);
    append_u32(bytes, 16000);
    append_u16(bytes, 2);
    append_u16(bytes, 16);
    bytes += "data";
    append_u32(bytes, data_size);
    for (int i = 0; i < frames; ++i) {
        append_u16(bytes, static_cast<std::uint16_t>((i % 100) * 300));
    }
    const std::filesystem::path path = std::filesystem::temp_directory_path() / filename;
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return path;
}

} // namespace

TEST(PlaybackService, SnapshotWithoutTrackIsIdleAndEmpty)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto view = service.snapshot();
    EXPECT_EQ(view.status, ohs::audio::PlaybackStatus::idle);
    EXPECT_FALSE(service.has_track());
    EXPECT_TRUE(view.track_name.empty());
    EXPECT_DOUBLE_EQ(view.duration_seconds, 0.0);
}

TEST(PlaybackService, LoadFillsTrackAndView)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto path = write_tone_wav("ohs_service_test.wav", 100);
    const auto loaded = service.load(path, "tono.wav");
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());

    const auto view = service.snapshot();
    EXPECT_TRUE(service.has_track());
    EXPECT_EQ(view.track_name, "tono.wav");
    EXPECT_GT(view.duration_seconds, 0.0);
    EXPECT_EQ(view.status, ohs::audio::PlaybackStatus::idle);
}

TEST(PlaybackService, PlayWithoutTrackFails)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto result = service.play();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::app::PlaybackCommandError::no_track_loaded);
}
