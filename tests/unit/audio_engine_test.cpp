#include <ohs/audio/audio_engine.hpp>
#include <ohs/deck/deck.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <limits>
#include <thread>

using ohs::audio::AudioEngine;
using ohs::audio::AudioError;
using ohs::audio::Backend;

TEST(AudioEngine, InitWithNullBackendSucceeds)
{
    AudioEngine engine;
    const auto result = engine.init(Backend::null);
    ASSERT_TRUE(result.has_value());
    EXPECT_TRUE(engine.is_initialized());
}

TEST(AudioEngine, ShutdownThenReinitWorks)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.shutdown().has_value());
    EXPECT_FALSE(engine.is_initialized());
    EXPECT_TRUE(engine.init(Backend::null).has_value());
}

TEST(AudioEngine, DoubleInitFailsWithoutLosingState)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    const auto second = engine.init(Backend::null);
    ASSERT_FALSE(second.has_value());
    EXPECT_EQ(second.error(), AudioError::already_initialized);
    EXPECT_TRUE(engine.is_initialized());
}

TEST(AudioEngine, ShutdownWithoutInitFails)
{
    AudioEngine engine;
    const auto result = engine.shutdown();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), AudioError::not_initialized);
}

TEST(AudioEngine, DestructorClosesCleanly)
{
    {
        AudioEngine engine;
        ASSERT_TRUE(engine.init(Backend::null).has_value());
    }
    AudioEngine fresh;
    EXPECT_TRUE(fresh.init(Backend::null).has_value());
}

TEST(AudioEngine, ListDevicesWithoutInitFails)
{
    AudioEngine engine;
    const auto result = engine.list_devices();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), AudioError::not_initialized);
}

TEST(AudioEngine, ListDevicesWithNullBackendReturnsDevices)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    const auto devices = engine.list_devices();
    ASSERT_TRUE(devices.has_value());
    EXPECT_GE(devices->size(), 1u);
    for (const auto& device : *devices) {
        EXPECT_FALSE(device.name.empty());
        EXPECT_FALSE(device.backend_id.empty());
    }
}

TEST(AudioEngine, OpenOutputWithNullBackendWorks)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());
    EXPECT_TRUE(engine.is_output_open());
    ASSERT_TRUE(engine.active_device().has_value());
    EXPECT_FALSE(engine.active_device()->name.empty());

    ASSERT_TRUE(engine.close_output().has_value());
    EXPECT_FALSE(engine.is_output_open());
}

TEST(AudioEngine, OpenOutputWithoutInitFails)
{
    AudioEngine engine;
    const auto result = engine.open_output();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), AudioError::not_initialized);
}

TEST(AudioEngine, OpenOutputWithUnknownIdFails)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    const auto result = engine.open_output("deadbeef");
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), AudioError::device_not_found);
    EXPECT_FALSE(engine.is_output_open());
}

TEST(AudioEngine, CloseOutputWithoutOpenFails)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    const auto result = engine.close_output();
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), AudioError::output_not_open);
}

TEST(AudioEngine, RecoveryFallsBackToDefaultDevice)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    // Recuperar con un id inexistente debe caer al predeterminado y abrir.
    ASSERT_TRUE(engine.recover_output("deadbeef").has_value());
    EXPECT_TRUE(engine.is_output_open());
    EXPECT_FALSE(engine.device_lost());
}

TEST(AudioEngine, RecoveryReopensLastValidDevice)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());
    const auto last_id = engine.active_device()->backend_id;
    ASSERT_TRUE(engine.close_output().has_value());

    ASSERT_TRUE(engine.recover_output().has_value());
    ASSERT_TRUE(engine.active_device().has_value());
    EXPECT_EQ(engine.active_device()->backend_id, last_id);
}

TEST(AudioEngine, SetVolumeClampsToDefinedLimits)
{
    AudioEngine engine;
    engine.set_volume(2.5F);
    EXPECT_FLOAT_EQ(engine.volume(), 1.0F);
    engine.set_volume(-1.0F);
    EXPECT_FLOAT_EQ(engine.volume(), 0.0F);
    engine.set_volume(std::numeric_limits<float>::quiet_NaN());
    EXPECT_FLOAT_EQ(engine.volume(), 0.0F);
    engine.set_volume(0.75F);
    EXPECT_FLOAT_EQ(engine.volume(), 0.75F);
}

TEST(AudioEngine, ChannelGainPassthroughAndInvalidIndex)
{
    AudioEngine engine;
    engine.set_channel_gain(0, 0.4F);
    EXPECT_FLOAT_EQ(engine.channel_gain(0), 0.4F);
    engine.set_channel_gain(1, 9.0F);
    EXPECT_FLOAT_EQ(engine.channel_gain(1), 1.0F); // clamp
    engine.set_channel_gain(77, 0.5F); // índice inválido: ignorado, sin crash
    EXPECT_FLOAT_EQ(engine.channel_gain(77), 0.0F);
}

TEST(AudioEngine, CueBusLevelsThroughNullDevice)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::deck::Deck deck("A", engine);
    const auto path = ohs::test::write_fixture("ohs_cue_tone.wav", ohs::test::make_wav_bytes(8000));
    const auto loaded = deck.load(path, "tono.wav");
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());
    ASSERT_TRUE(deck.play().has_value());

    // Sin cue: niveles de cue a cero.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_FLOAT_EQ(engine.cue_level_left(), 0.0F);

    // Con cue: el bus cue (pre-fader) recibe la señal del deck.
    engine.set_channel_cue(0, true);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    EXPECT_GT(engine.cue_level_left(), 0.0F);
    EXPECT_GT(engine.cue_level_right(), 0.0F);
    EXPECT_TRUE(engine.channel_cue(0));
    EXPECT_FALSE(engine.channel_cue(1));

    engine.set_channel_cue(0, false);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_FLOAT_EQ(engine.cue_level_left(), 0.0F);
}

TEST(AudioEngine, DeckPlaysThroughNullDeviceToFinished)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::deck::Deck deck("A", engine);
    const auto path = ohs::test::write_fixture("ohs_engine_tone.wav", ohs::test::make_wav_bytes(8000));
    const auto loaded = deck.load(path, "tono.wav");
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());
    deck.set_volume(0.5F);

    ASSERT_TRUE(deck.play().has_value());
    EXPECT_EQ(deck.status(), ohs::audio::PlaybackStatus::playing);

    // Mientras suena: posición avanza y el medidor master recibe la mezcla.
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    EXPECT_GT(deck.position_frames(), 0u);
    EXPECT_GT(engine.level_left(), 0.0F);
    EXPECT_GT(engine.level_right(), 0.0F);

    // El dispositivo nulo consume en tiempo real: el track debe llegar a finished.
    bool finished = false;
    for (int i = 0; i < 80 && !finished; ++i) { // hasta 8 s
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        finished = deck.status() == ohs::audio::PlaybackStatus::finished;
    }
    EXPECT_TRUE(finished);
}

TEST(AudioEngine, ShutdownWhileDeckPlayingIsClean)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::deck::Deck deck("A", engine);
    const auto path = ohs::test::write_fixture("ohs_engine_tone2.wav", ohs::test::make_wav_bytes(8000));
    const auto loaded = deck.load(path, "tono.wav");
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());
    ASSERT_TRUE(deck.play().has_value());

    ASSERT_TRUE(engine.shutdown().has_value());
    EXPECT_FALSE(engine.is_initialized());
    EXPECT_FALSE(engine.is_output_open());
}
