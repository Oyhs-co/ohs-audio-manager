#include <ohs/audio/audio_engine.hpp>

#include <gtest/gtest.h>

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
