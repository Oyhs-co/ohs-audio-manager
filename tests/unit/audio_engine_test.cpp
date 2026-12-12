#include <ohs/audio/audio_engine.hpp>
#include <ohs/deck/deck.hpp>
#include <ohs/dsp/limiter.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

using ohs::audio::AudioEngine;
using ohs::audio::AudioError;
using ohs::audio::Backend;

namespace {

// Bus de un solo canal apuntando a `state`, sin EQ (caso común en estas pruebas).
std::array<ohs::audio::ChannelRender, 1> single_channel_bus(ohs::audio::PlaybackState& state, bool cue = false)
{
    // Prvalue: ChannelRender/PlaybackSlot no son copiables (atómicos).
    return std::array<ohs::audio::ChannelRender, 1>{{ohs::audio::ChannelRender{
        .slot = ohs::audio::PlaybackSlot{&state}, .cue = cue}}};
}

} // namespace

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

// --- VS-06.1: ciclo de vida de buffers de PlaybackState ---

// Estrés determinista: prepares en ráfaga mientras otro hilo renderiza. Con el
// doble buffer anterior, dos prepares dentro de un bloque podían realojar el
// buffer en lectura (carrera/use-after-free); con la reclamación por slots el
// control nunca escribe la memoria que el callback está leyendo.
TEST(PlaybackState, StressPrepareDuringRenderKeepsOutputFinite)
{
    // Pistas largas para que el render no las agote durante el estrés, y de
    // tamaños distintos para que alternarlas sí realoque en el hilo de control.
    constexpr size_t kTrackFrames = 300000;
    constexpr size_t kBlockFrames = 256;
    std::vector<float> track_a(kTrackFrames * 2, 0.25F);
    std::vector<float> track_b(kTrackFrames * 2 + 16, 0.75F);

    ohs::audio::PlaybackState state;
    state.begin_playback(track_a.data(), track_a.size());

    std::atomic<bool> renderer_failed{false};
    std::atomic<bool> stop_renderer{false};
    std::jthread renderer([&state, &renderer_failed, &stop_renderer] {
        std::vector<float> output(kBlockFrames * 2);
        const auto bus = single_channel_bus(state);
        const float nan = std::numeric_limits<float>::quiet_NaN();
        // Renderiza durante toda la ráfaga de prepares (tope holgado: el render
        // es mucho más barato que cada prepare).
        for (int i = 0; i < 100000 && !stop_renderer.load(std::memory_order_acquire); ++i) {
            std::fill(output.begin(), output.end(), nan);
            (void)ohs::audio::render_channels(bus, 1.0F, output.data(), kBlockFrames, 2);
            for (const float sample : output) {
                if (!std::isfinite(sample)) {
                    renderer_failed.store(true, std::memory_order_release);
                    return;
                }
            }
        }
    });

    // Ráfaga de prepares (cambio de pista en cadena) durante la reproducción.
    for (int i = 0; i < 1000; ++i) {
        if (i % 2 == 0) {
            state.prepare(track_b.data(), track_b.size());
        } else {
            state.prepare(track_a.data(), track_a.size());
        }
    }
    stop_renderer.store(true, std::memory_order_release);
    renderer.join();

    EXPECT_FALSE(renderer_failed.load());
    // El callback liberó todos sus reclamos y queda un slot publicado válido.
    for (const auto& refs : state.slot_refs) {
        EXPECT_EQ(refs.load(), 0u);
    }
    EXPECT_GE(state.latest_slot.load(), 0);
    EXPECT_LT(state.latest_slot.load(), static_cast<int>(ohs::audio::PlaybackState::kSlotCount));

    // Tras el último prepare, el render refleja los datos nuevos (pista B).
    state.begin_playback(track_b.data(), track_b.size());
    std::array<float, 2> output{std::numeric_limits<float>::quiet_NaN(),
                                std::numeric_limits<float>::quiet_NaN()};
    const auto bus = single_channel_bus(state);
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 1, 2);
    EXPECT_FLOAT_EQ(output[0], 0.75F);
}

TEST(PlaybackState, RenderBeforeAnyPrepareIsSilent)
{
    ohs::audio::PlaybackState state;
    state.status.store(ohs::audio::PlaybackStatus::playing); // forzar la ruta sin publicación
    const auto bus = single_channel_bus(state);
    std::array<float, 4> output{1.0F, 1.0F, 1.0F, 1.0F};
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 2, 2);
    EXPECT_EQ(output, (std::array<float, 4>{0.0F, 0.0F, 0.0F, 0.0F}));
}

TEST(PlaybackState, PrepareWithZeroSamplesPlaysSilenceAndFinishes)
{
    ohs::audio::PlaybackState state;
    state.begin_playback(nullptr, 0);
    EXPECT_EQ(state.status.load(), ohs::audio::PlaybackStatus::playing);

    const auto bus = single_channel_bus(state);
    std::array<float, 4> output{1.0F, 1.0F, 1.0F, 1.0F};
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 2, 2);
    EXPECT_EQ(output, (std::array<float, 4>{0.0F, 0.0F, 0.0F, 0.0F}));
    EXPECT_EQ(state.status.load(), ohs::audio::PlaybackStatus::finished);
}

TEST(PlaybackState, BeginPlaybackAfterFinishedRestartsTrack)
{
    const std::array<float, 4> first{1.0F, 1.0F, 1.0F, 1.0F};
    ohs::audio::PlaybackState state;
    state.begin_playback(first.data(), first.size()); // 2 frames
    const auto bus = single_channel_bus(state);
    std::array<float, 4> output{};
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 2, 2);
    EXPECT_FLOAT_EQ(output[0], 1.0F);
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 2, 2); // agotado
    ASSERT_EQ(state.status.load(), ohs::audio::PlaybackStatus::finished);

    const std::array<float, 4> second{0.5F, 0.5F, 0.5F, 0.5F};
    state.begin_playback(second.data(), second.size());
    EXPECT_EQ(state.status.load(), ohs::audio::PlaybackStatus::playing);
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 2, 2);
    EXPECT_FLOAT_EQ(output[0], 0.5F);
}

TEST(PlaybackState, PrepareDuringPlaybackSwitchesTrackWithoutStop)
{
    const std::array<float, 4> track_a{0.25F, 0.25F, 0.25F, 0.25F};
    ohs::audio::PlaybackState state;
    state.begin_playback(track_a.data(), track_a.size());
    const auto bus = single_channel_bus(state);
    std::array<float, 2> output{};
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 1, 2);
    EXPECT_FLOAT_EQ(output[0], 0.25F);

    // Cambio de pista en cadena: prepare sin stop; el status sigue playing y la
    // pista nueva arranca desde el frame 0.
    const std::array<float, 4> track_b{0.75F, 0.75F, 0.75F, 0.75F};
    state.prepare(track_b.data(), track_b.size());
    EXPECT_EQ(state.status.load(), ohs::audio::PlaybackStatus::playing);
    (void)ohs::audio::render_channels(bus, 1.0F, output.data(), 1, 2);
    EXPECT_FLOAT_EQ(output[0], 0.75F);
}

// --- VS-06.2: render por tramos ante tamaños variables de bloque ---

// El callback procesa el bloque en tramos de hasta kCueFrames (8192): un bloque
// mayor debe quedar totalmente renderizado y limitado, sin memoria sin
// inicializar (antes solo se renderizaban los primeros 8192 frames).
TEST(AudioEngine, SegmentedRenderCoversVariableAndOversizedBlocks)
{
    auto deck_state = std::make_unique<ohs::audio::PlaybackState>();
    std::vector<float> track(16384 * 2, 1.0F);
    deck_state->begin_playback(track.data(), track.size());
    const auto bus = single_channel_bus(*deck_state, /*cue=*/true);

    ohs::dsp::Limiter limiter;
    constexpr size_t kMaxSegment = 8192; // kCueFrames del callback
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const size_t frames : {size_t{128}, size_t{256}, size_t{512}, size_t{8192}, size_t{16384}}) {
        std::vector<float> master(frames * 2, nan);
        std::vector<float> cue_storage(kMaxSegment * 2 + 64, nan); // guardia tras el bus cue
        float* cue = cue_storage.data();

        const auto render_segment = [&](float* out_master, float* out_cue, size_t segment_frames) {
            return ohs::audio::render_buses(bus, 1.0F, out_master, out_cue, segment_frames, 2);
        };
        const auto peaks = ohs::audio::render_buses_segmented(render_segment, &limiter, master.data(), cue,
                                                              frames, 2, kMaxSegment);

        // Toda la salida quedó renderizada y limitada: finita y bajo el techo.
        EXPECT_TRUE(std::all_of(master.begin(), master.end(), [](const float sample) {
            return std::isfinite(sample) && std::abs(sample) <= ohs::dsp::Limiter::kCeiling + 1e-4F;
        }));
        // El bus cue recibe exactamente su tramo; la guardia queda intacta.
        EXPECT_TRUE(std::all_of(cue, cue + std::min(frames, kMaxSegment) * 2,
                                [](const float sample) { return std::isfinite(sample); }));
        EXPECT_TRUE(std::all_of(cue + kMaxSegment * 2, cue + cue_storage.size(),
                                [](const float sample) { return std::isnan(sample); }));
        // Picos pre-limitador del bloque completo (agregados entre tramos).
        EXPECT_FLOAT_EQ(peaks.master.left, 1.0F);
        EXPECT_FLOAT_EQ(peaks.master.right, 1.0F);
        EXPECT_FLOAT_EQ(peaks.cue.left, 1.0F);
        EXPECT_FLOAT_EQ(peaks.cue.right, 1.0F);
    }
}
