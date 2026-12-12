#include <ohs/mix/mixer.hpp>

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <limits>
#include <memory>
#include <vector>

namespace {

constexpr std::uint32_t kChannels = 2;

// Estado con samples activos y reproduciéndose (heap: PlaybackState no es copiable).
// VS-06.1: los buffers son internos del contrato de concurrencia; se cargan vía
// begin_playback (publica el slot y activa el status) en vez de escribirlos a mano.
std::unique_ptr<ohs::audio::PlaybackState> make_playing_state(std::vector<float> samples)
{
    auto state = std::make_unique<ohs::audio::PlaybackState>();
    state->begin_playback(samples.data(), samples.size());
    return state;
}

void fill_slots(std::span<ohs::audio::PlaybackSlot> slots,
                std::initializer_list<ohs::audio::PlaybackState*> states)
{
    size_t i = 0;
    for (ohs::audio::PlaybackState* state : states) {
        slots[i++].state.store(state);
    }
}

// render_buses sin procesadores por canal (caso común en estos tests).
std::vector<ohs::audio::ChannelRender> make_bus(std::span<const ohs::audio::PlaybackSlot> sources,
                                                std::span<const float> gains)
{
    std::vector<ohs::audio::ChannelRender> bus(sources.size());
    for (size_t i = 0; i < bus.size(); ++i) {
        bus[i].slot.state.store(sources[i].state.load(std::memory_order_acquire),
                                std::memory_order_release);
        bus[i].fader = gains[i];
    }
    return bus;
}

ohs::audio::MixPeaks render(std::span<const ohs::audio::PlaybackSlot> sources,
                            std::span<const float> gains, float* output, size_t frames, float master = 1.0F)
{
    auto bus = make_bus(sources, gains);
    return ohs::audio::render_channels(bus, master, output, frames, kChannels);
}

} // namespace

TEST(MixerRender, EmptyChannelsOutputSilence)
{
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 1.0F, 1.0F, 1.0F};
    std::vector<float> output(3 * kChannels, 1.0F);

    const auto peaks = render(sources, gains, output.data(), 3);

    EXPECT_EQ(output, (std::vector<float>(3 * kChannels, 0.0F)));
    EXPECT_FLOAT_EQ(peaks.left, 0.0F);
}

TEST(MixerRender, ChannelGainScalesItsDeck)
{
    auto a = make_playing_state(std::vector<float>(4, 0.8F));
    auto b = make_playing_state(std::vector<float>(4, 0.8F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    fill_slots(sources, {a.get(), b.get()});
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 0.5F, 1.0F, 1.0F};

    std::vector<float> output(2 * kChannels);
    render(sources, gains, output.data(), 2);

    // Canal 0 a full + canal 1 al 50 %: 0.8 + 0.4 = 1.2 → clamp 1.0.
    EXPECT_FLOAT_EQ(output[0], 1.0F);
}

TEST(MixerRender, MasterGainAppliesAfterSum)
{
    auto a = make_playing_state(std::vector<float>(4, 0.8F));
    auto b = make_playing_state(std::vector<float>(4, 0.8F));
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    fill_slots(sources, {a.get(), b.get()});
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 1.0F, 1.0F, 1.0F};

    std::vector<float> output(2 * kChannels);
    render(sources, gains, output.data(), 2, 0.5F);

    EXPECT_FLOAT_EQ(output[0], 0.8F); // (0.8+0.8) × 0.5
}

TEST(MixerRender, PeaksPerChannelOfFinalSignal)
{
    auto a = make_playing_state({0.5F, -0.25F, 0.1F, 0.9F});
    std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> sources;
    fill_slots(sources, {a.get()});
    std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 1.0F, 1.0F, 1.0F};

    std::vector<float> output(2 * kChannels);
    const auto peaks = render(sources, gains, output.data(), 2);

    EXPECT_FLOAT_EQ(peaks.left, 0.5F);  // muestras pares
    EXPECT_FLOAT_EQ(peaks.right, 0.9F); // muestras impares
}

TEST(Mixer, BindUnbindAndCapacity)
{
    ohs::mix::Mixer mixer;
    ohs::audio::PlaybackState s1, s2, s3, s4, s5;
    EXPECT_TRUE(mixer.bind(0, s1));
    EXPECT_TRUE(mixer.bind(1, s2));
    EXPECT_TRUE(mixer.bind(2, s3));
    EXPECT_TRUE(mixer.bind(3, s4));
    EXPECT_FALSE(mixer.bind(3, s5)); // canal ocupado
    EXPECT_FALSE(mixer.bind(99, s5)); // índice inválido

    mixer.unbind_source(s2);
    EXPECT_TRUE(mixer.bind(1, s5)); // slot liberado
    mixer.unbind(1, s5);
    mixer.unbind(1, s5); // idempotente
}

TEST(Mixer, RenderThroughBoundChannels)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(4, 0.5F));
    auto b = make_playing_state(std::vector<float>(4, 0.25F));
    ASSERT_TRUE(mixer.bind(0, *a));
    ASSERT_TRUE(mixer.bind(1, *b));
    mixer.set_gain(1, 0.5F); // fader del canal B al 50 %
    mixer.set_crossfader(1.0F, ohs::mix::CrossfadeCurve::constant_power); // solo B (factor 1.0)

    std::vector<float> output(2 * kChannels);
    const auto peaks = mixer.render(1.0F, output.data(), nullptr, 2, kChannels);

    // Solo B: 0.25 × fader 0.5 = 0.125.
    EXPECT_FLOAT_EQ(output[0], 0.125F);
    EXPECT_FLOAT_EQ(peaks.master.left, 0.125F);
}

TEST(Mixer, ChannelGainClamps)
{
    ohs::mix::Mixer mixer;
    mixer.set_gain(0, 42.0F);
    EXPECT_FLOAT_EQ(mixer.gain(0), 1.0F);
    mixer.set_gain(0, -3.0F);
    EXPECT_FLOAT_EQ(mixer.gain(0), 0.0F);
}

TEST(Mixer, DeviceLossDetectionViaSources)
{
    ohs::mix::Mixer mixer;
    auto playing = make_playing_state(std::vector<float>(4, 0.5F));
    ASSERT_TRUE(mixer.bind(0, *playing));
    std::atomic<bool> lost{false};

    ohs::audio::process_device_notification(mixer.sources(), lost, ohs::audio::DeviceEventType::stopped);
    EXPECT_TRUE(lost.load());

    auto paused = make_playing_state(std::vector<float>(4, 0.5F));
    paused->status.store(ohs::audio::PlaybackStatus::paused);
    ohs::mix::Mixer mixer2;
    ASSERT_TRUE(mixer2.bind(0, *paused));
    std::atomic<bool> lost2{false};
    ohs::audio::process_device_notification(mixer2.sources(), lost2, ohs::audio::DeviceEventType::stopped);
    EXPECT_FALSE(lost2.load());
}

TEST(Mixer, CrossfadeLinearExtremes)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(16, 0.5F)); // 8 frames: sobra para dos renders
    auto b = make_playing_state(std::vector<float>(16, 0.5F));
    ASSERT_TRUE(mixer.bind(0, *a));
    ASSERT_TRUE(mixer.bind(1, *b));
    mixer.set_crossfader(0.0F, ohs::mix::CrossfadeCurve::linear);

    std::vector<float> output(2 * kChannels);
    const auto peaks_left_only = mixer.render(1.0F, output.data(), nullptr, 2, kChannels);
    EXPECT_FLOAT_EQ(output[0], 0.5F); // solo A
    EXPECT_FLOAT_EQ(peaks_left_only.master.left, 0.5F);

    mixer.set_crossfader(1.0F, ohs::mix::CrossfadeCurve::linear);
    const auto peaks_right_only = mixer.render(1.0F, output.data(), nullptr, 2, kChannels);
    EXPECT_FLOAT_EQ(output[0], 0.5F); // solo B (mismo nivel: ambas pistas a 0.5)
}

TEST(Mixer, CrossfadeLinearCenter)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(4, 1.0F));
    auto b = make_playing_state(std::vector<float>(4, 1.0F));
    ASSERT_TRUE(mixer.bind(0, *a));
    ASSERT_TRUE(mixer.bind(1, *b));
    mixer.set_crossfader(0.5F, ohs::mix::CrossfadeCurve::linear);

    std::vector<float> output(2 * kChannels);
    mixer.render(1.0F, output.data(), nullptr, 2, kChannels);
    EXPECT_FLOAT_EQ(output[0], 1.0F); // 1×0.5 + 1×0.5
}

TEST(Mixer, CrossfadeConstantPowerCenterSignal)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(4, 0.5F));
    auto b = make_playing_state(std::vector<float>(4, 0.25F));
    ASSERT_TRUE(mixer.bind(0, *a));
    ASSERT_TRUE(mixer.bind(1, *b));
    mixer.set_crossfader(0.5F, ohs::mix::CrossfadeCurve::constant_power);

    std::vector<float> output(2 * kChannels);
    const auto peaks = mixer.render(1.0F, output.data(), nullptr, 2, kChannels);

    // Equal-power en el centro: factor cos(π/4)=sin(π/4)≈0.7071 por canal.
    // Mezcla = 0.5×0.7071 + 0.25×0.7071 ≈ 0.5303.
    EXPECT_NEAR(output[0], 0.5303F, 0.001F);
    EXPECT_NEAR(peaks.master.left, 0.5303F, 0.001F);
}

TEST(Mixer, CrossfadeCombinesWithChannelFader)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(16, 1.0F)); // 8 frames
    ASSERT_TRUE(mixer.bind(0, *a));
    mixer.set_gain(0, 0.5F);
    mixer.set_crossfader(1.0F, ohs::mix::CrossfadeCurve::constant_power);

    std::vector<float> output(2 * kChannels);
    mixer.render(1.0F, output.data(), nullptr, 2, kChannels);
    // Fader 0.5 × factor A en extremo derecho (cos(π/2)≈0) → silencio para A.
    EXPECT_NEAR(output[0], 0.0F, 1e-5F);

    mixer.set_crossfader(0.0F, ohs::mix::CrossfadeCurve::constant_power);
    mixer.render(1.0F, output.data(), nullptr, 2, kChannels);
    EXPECT_FLOAT_EQ(output[0], 0.5F); // fader 0.5 × factor 1.0
}

TEST(Mixer, CrossfadeFactorsAreMonotonic)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(256, 1.0F));
    ASSERT_TRUE(mixer.bind(0, *a));

    float previous = 2.0F;
    for (int step = 0; step <= 10; ++step) {
        mixer.set_crossfader(static_cast<float>(step) / 10.0F, ohs::mix::CrossfadeCurve::constant_power);
        std::vector<float> output(2 * kChannels);
        mixer.render(1.0F, output.data(), nullptr, 2, kChannels);
        EXPECT_LE(output[0], previous);
        previous = output[0];
    }
}

TEST(Mixer, CueBusContainsOnlyCueDecksAndIgnoresFaders)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(8, 0.5F));
    auto b = make_playing_state(std::vector<float>(8, 0.5F));
    ASSERT_TRUE(mixer.bind(0, *a));
    ASSERT_TRUE(mixer.bind(1, *b));
    mixer.set_cue(0, true); // solo A en el bus cue
    mixer.set_crossfader(1.0F, ohs::mix::CrossfadeCurve::linear); // master = solo B

    std::vector<float> master(2 * kChannels);
    std::vector<float> cue(2 * kChannels);
    const auto peaks = mixer.render(1.0F, master.data(), cue.data(), 2, kChannels);

    // Master: solo B (crossfader a la derecha); Cue: solo A, pre-fader — buses independientes.
    EXPECT_FLOAT_EQ(master[0], 0.5F);
    EXPECT_FLOAT_EQ(cue[0], 0.5F);
    EXPECT_FLOAT_EQ(peaks.cue.left, 0.5F);
    EXPECT_FLOAT_EQ(peaks.master.left, 0.5F);
}

TEST(Mixer, CueIsPreFader)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(8, 0.5F));
    ASSERT_TRUE(mixer.bind(0, *a));
    mixer.set_cue(0, true);
    mixer.set_gain(0, 0.1F); // fader del canal casi cerrado
    mixer.set_crossfader(1.0F, ohs::mix::CrossfadeCurve::linear); // crossfader mataría A en master

    std::vector<float> master(2 * kChannels);
    std::vector<float> cue(2 * kChannels);
    mixer.render(1.0F, master.data(), cue.data(), 2, kChannels);

    // Master casi mudo (0.5 × 0.1 × 0); cue pre-fader intacta (0.5).
    EXPECT_NEAR(master[0], 0.0F, 1e-6F);
    EXPECT_FLOAT_EQ(cue[0], 0.5F);
}

TEST(Mixer, CueDisabledByDefaultAndUnboundClearsIt)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(4, 0.5F));
    EXPECT_FALSE(mixer.cue(0));
    ASSERT_TRUE(mixer.bind(0, *a));
    mixer.set_cue(0, true);
    EXPECT_TRUE(mixer.cue(0));
    EXPECT_TRUE(mixer.any_cue());
    mixer.unbind_source(*a);
    EXPECT_FALSE(mixer.cue(0));
    EXPECT_FALSE(mixer.any_cue());
}

TEST(Mixer, MasterClampWithNaN)
{
    ohs::mix::Mixer mixer;
    auto a = make_playing_state(std::vector<float>(4, 0.5F));
    ASSERT_TRUE(mixer.bind(0, *a));

    std::vector<float> output(2 * kChannels, 1.0F);
    mixer.render(ohs::audio::clamp_gain(std::numeric_limits<float>::quiet_NaN()), output.data(), nullptr, 2,
                 kChannels);
    EXPECT_EQ(output, (std::vector<float>(2 * kChannels, 0.0F)));
}
