#include <ohs/audio/audio_engine.hpp>

#include <gtest/gtest.h>
#include <chrono>
#include <limits>
#include <thread>

using ohs::audio::AudioEngine;
using ohs::audio::AudioError;
using ohs::audio::Backend;

// Los tests usan el backend nulo: no requieren hardware de audio ni entorno gráfico.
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
    const auto reinit = engine.init(Backend::null);
    EXPECT_TRUE(reinit.has_value());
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
    // Si el destructor cerró el contexto, un motor nuevo puede inicializarse.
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
    const auto opened = engine.open_output();
    ASSERT_TRUE(opened.has_value());
    EXPECT_TRUE(engine.is_output_open());
    const auto active = engine.active_device();
    ASSERT_TRUE(active.has_value());
    EXPECT_FALSE(active->name.empty());

    ASSERT_TRUE(engine.close_output().has_value());
    EXPECT_FALSE(engine.is_output_open());
    EXPECT_FALSE(engine.active_device().has_value());
}

TEST(AudioEngine, ReopenOutputAfterCloseWorks)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());
    ASSERT_TRUE(engine.close_output().has_value());
    EXPECT_TRUE(engine.open_output().has_value());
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

TEST(AudioEngine, PlayWithoutInitOrOutputFails)
{
    AudioEngine engine;
    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    audio.samples.assign(8, 0.0F);
    const auto without_init = engine.play(audio);
    ASSERT_FALSE(without_init.has_value());
    EXPECT_EQ(without_init.error(), AudioError::not_initialized);

    ASSERT_TRUE(engine.init(Backend::null).has_value());
    const auto without_output = engine.play(audio);
    ASSERT_FALSE(without_output.has_value());
    EXPECT_EQ(without_output.error(), AudioError::output_not_open);
}

TEST(AudioEngine, PlayInvalidDataFails)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::audio::DecodedAudio empty;
    empty.channels = 2;
    empty.sample_rate = 48000;
    const auto empty_result = engine.play(empty);
    ASSERT_FALSE(empty_result.has_value());
    EXPECT_EQ(empty_result.error(), AudioError::playback_invalid);

    ohs::audio::DecodedAudio wrong_format;
    wrong_format.channels = 1;
    wrong_format.sample_rate = 44100;
    wrong_format.samples.assign(8, 0.0F);
    const auto format_result = engine.play(wrong_format);
    ASSERT_FALSE(format_result.has_value());
    EXPECT_EQ(format_result.error(), AudioError::playback_invalid);
}

TEST(AudioEngine, PlayReachesFinishedWithNullDevice)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    audio.samples.assign(48000 * 2, 0.25F); // 1 segundo

    ASSERT_TRUE(engine.play(audio).has_value());
    EXPECT_EQ(engine.playback_status(), ohs::audio::PlaybackStatus::playing);

    // El dispositivo nulo consume en tiempo real: 1 s de audio termina en pocos segundos.
    bool finished = false;
    for (int i = 0; i < 80 && !finished; ++i) { // 80 × 100 ms
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        finished = engine.playback_status() == ohs::audio::PlaybackStatus::finished;
    }
    EXPECT_TRUE(finished);
    EXPECT_EQ(engine.playback_status(), ohs::audio::PlaybackStatus::finished);
}

TEST(AudioEngine, TransportStateMachineWithNullDevice)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    audio.samples.assign(48000 * 2, 0.25F); // 1 segundo
    const auto status = [&] { return engine.playback_status(); };
    const auto wait_ms = [&](auto ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };

    ASSERT_TRUE(engine.play(audio).has_value());
    wait_ms(300); // ~300 ms reproducidos
    ASSERT_TRUE(engine.pause().has_value());
    EXPECT_EQ(status(), ohs::audio::PlaybackStatus::paused);

    // Si la pausa no detuviera el callback, el archivo de 1 s llegaría a finished aquí.
    wait_ms(200);
    EXPECT_EQ(status(), ohs::audio::PlaybackStatus::paused);

    ASSERT_TRUE(engine.resume().has_value());
    EXPECT_EQ(status(), ohs::audio::PlaybackStatus::playing);

    ASSERT_TRUE(engine.stop().has_value());
    EXPECT_EQ(status(), ohs::audio::PlaybackStatus::idle);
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

TEST(AudioEngine, PositionAndLevelTelemetryWithNullDevice)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    audio.samples.assign(48000 * 2, 0.5F); // 1 s no silencioso
    const auto wait_ms = [&](auto ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };

    ASSERT_TRUE(engine.play(audio).has_value());
    wait_ms(300);
    EXPECT_GT(engine.playback_position_frames(), 0u);
    EXPECT_GT(engine.level_left(), 0.0F);
    EXPECT_GT(engine.level_right(), 0.0F);

    ASSERT_TRUE(engine.pause().has_value());
    const auto frozen_position = engine.playback_position_frames();
    wait_ms(200);
    EXPECT_EQ(engine.playback_position_frames(), frozen_position);
    EXPECT_FLOAT_EQ(engine.level_left(), 0.0F);
    EXPECT_FLOAT_EQ(engine.level_right(), 0.0F);

    ASSERT_TRUE(engine.stop().has_value());
    EXPECT_EQ(engine.playback_position_frames(), 0u);
    EXPECT_FLOAT_EQ(engine.level_left(), 0.0F);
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

TEST(AudioEngine, ShutdownWhilePlayingIsClean)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    audio.samples.assign(48000 * 2, 0.25F);
    ASSERT_TRUE(engine.play(audio).has_value());

    ASSERT_TRUE(engine.shutdown().has_value());
    EXPECT_FALSE(engine.is_initialized());
    EXPECT_FALSE(engine.is_output_open());
    EXPECT_EQ(engine.playback_status(), ohs::audio::PlaybackStatus::idle);
}

TEST(AudioEngine, InvalidTransitionsFail)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    EXPECT_EQ(engine.pause().error(), AudioError::invalid_transition);
    EXPECT_EQ(engine.resume().error(), AudioError::invalid_transition);
    EXPECT_EQ(engine.stop().error(), AudioError::invalid_transition);
}

TEST(AudioEngine, PlayAfterFinishedRestarts)
{
    AudioEngine engine;
    ASSERT_TRUE(engine.init(Backend::null).has_value());
    ASSERT_TRUE(engine.open_output().has_value());

    ohs::audio::DecodedAudio audio;
    audio.channels = 2;
    audio.sample_rate = 48000;
    audio.samples.assign(4800 * 2, 0.25F); // 100 ms

    ASSERT_TRUE(engine.play(audio).has_value());
    bool finished = false;
    for (int i = 0; i < 30 && !finished; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        finished = engine.playback_status() == ohs::audio::PlaybackStatus::finished;
    }
    ASSERT_TRUE(finished);

    ASSERT_TRUE(engine.stop().has_value());
    EXPECT_EQ(engine.playback_status(), ohs::audio::PlaybackStatus::idle);
}
