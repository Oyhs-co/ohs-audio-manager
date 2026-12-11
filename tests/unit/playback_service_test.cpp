#include <ohs/app/playback_service.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <filesystem>

TEST(PlaybackService, SnapshotWithoutTrackIsIdleAndEmpty)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto view = service.snapshot();
    EXPECT_EQ(view.status, ohs::audio::PlaybackStatus::idle);
    EXPECT_FALSE(service.has_track());
    EXPECT_TRUE(view.track_name.empty());
    EXPECT_EQ(view.deck_id, "A");
    EXPECT_DOUBLE_EQ(view.duration_seconds, 0.0);
}

TEST(PlaybackService, LoadFillsTrackAndView)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto path =
        ohs::test::write_fixture("ohs_service_test.wav", ohs::test::make_wav_bytes(100));
    const auto loaded = service.load(path, "tono.wav");
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());

    const auto view = service.snapshot();
    EXPECT_TRUE(service.has_track());
    EXPECT_EQ(view.track_name, "tono.wav");
    EXPECT_EQ(view.deck_id, "A");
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

TEST(PlaybackService, InvalidTransitionMapsError)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);
    const auto path =
        ohs::test::write_fixture("ohs_service_test2.wav", ohs::test::make_wav_bytes(100));
    const auto loaded = service.load(path, "tono.wav");
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());

    // Pausar sin reproducir → transición inválida mapeada del deck.
    const auto result = service.pause();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::app::PlaybackCommandError::invalid_transition);
}

TEST(PlaybackService, MasterVolumePassthrough)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);
    service.set_volume(0.3F);
    EXPECT_FLOAT_EQ(service.volume(), 0.3F);
    service.set_volume(7.0F);
    EXPECT_FLOAT_EQ(service.volume(), 1.0F); // clamp del motor
}
