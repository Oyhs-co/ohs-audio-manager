#include <ohs/app/playback_service.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <filesystem>

TEST(PlaybackService, SnapshotWithoutTrackIsIdleAndEmpty)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto view = service.snapshot(0);
    EXPECT_EQ(view.status, ohs::audio::PlaybackStatus::idle);
    EXPECT_FALSE(service.has_track(0));
    EXPECT_TRUE(view.track_name.empty());
    EXPECT_EQ(view.deck_id, "A");
    EXPECT_DOUBLE_EQ(view.duration_seconds, 0.0);
}

TEST(PlaybackService, SnapshotDeckBHasOwnId)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);
    EXPECT_EQ(service.snapshot(1).deck_id, "B");
}

TEST(PlaybackService, LoadFillsTrackAndView)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto path = ohs::test::write_fixture("ohs_service_test.wav", ohs::test::make_wav_bytes(100));
    const auto loaded = service.load(path, "tono.wav", 0);
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());

    const auto view = service.snapshot(0);
    EXPECT_TRUE(service.has_track(0));
    EXPECT_EQ(view.track_name, "tono.wav");
    EXPECT_GT(view.duration_seconds, 0.0);
    EXPECT_EQ(view.status, ohs::audio::PlaybackStatus::idle);
}

TEST(PlaybackService, PlayWithoutTrackFails)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);
    const auto result = service.play(0);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::app::PlaybackCommandError::no_track_loaded);
}

TEST(PlaybackService, InvalidTransitionMapsError)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);
    const auto path = ohs::test::write_fixture("ohs_service_test2.wav", ohs::test::make_wav_bytes(100));
    const auto loaded = service.load(path, "tono.wav", 0);
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());

    const auto result = service.pause(0); // pausar sin reproducir → inválida
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::app::PlaybackCommandError::invalid_transition);
}

TEST(PlaybackService, TwoDecksHaveIndependentState)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);

    const auto path_a = ohs::test::write_fixture("ohs_two_deck_a.wav", ohs::test::make_wav_bytes(100));
    const auto path_b = ohs::test::write_fixture("ohs_two_deck_b.wav", ohs::test::make_wav_bytes(200));
    ASSERT_TRUE(service.load(path_a, "a.wav", 0).has_value());
    ASSERT_TRUE(service.load(path_b, "b.wav", 1).has_value());
    std::filesystem::remove(path_a);
    std::filesystem::remove(path_b);

    // A suena; B tiene pista pero sigue idle: estados totalmente independientes.
    ASSERT_TRUE(service.play(0).has_value());
    EXPECT_EQ(service.snapshot(0).status, ohs::audio::PlaybackStatus::playing);
    EXPECT_EQ(service.snapshot(1).status, ohs::audio::PlaybackStatus::idle);
    EXPECT_TRUE(service.has_track(1));

    // Parar A no afecta a B.
    ASSERT_TRUE(service.stop(0).has_value());
    EXPECT_EQ(service.snapshot(0).status, ohs::audio::PlaybackStatus::idle);
    EXPECT_EQ(service.snapshot(1).status, ohs::audio::PlaybackStatus::idle);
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

TEST(PlaybackService, ChannelFaderPassthroughPerDeck)
{
    ohs::audio::AudioEngine engine;
    ohs::app::PlaybackService service(engine);
    service.set_channel_gain(0, 0.4F);
    service.set_channel_gain(1, 0.9F);
    EXPECT_FLOAT_EQ(service.channel_gain(0), 0.4F);
    EXPECT_FLOAT_EQ(service.channel_gain(1), 0.9F);
    // Faders independientes entre decks.
    service.set_channel_gain(0, 1.0F);
    EXPECT_FLOAT_EQ(service.channel_gain(1), 0.9F);
}
