#include <ohs/deck/deck.hpp>

#include "wav_fixture.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <vector>

namespace {

// Deck sin dispositivo: el transporte es puro; el render se simula con render_mix.
struct DeckHarness
{
    ohs::audio::AudioEngine engine;
    ohs::deck::Deck deck;

    DeckHarness()
        : deck("A", engine)
    {
    }

    void load_tone(int frames)
    {
        const auto path = ohs::test::write_fixture("ohs_deck_tone.wav", ohs::test::make_wav_bytes(frames));
        const auto loaded = deck.load(path, "tono.wav");
        std::filesystem::remove(path);
        loaded.has_value(); // los tests aserten el resultado explícitamente si lo necesitan
    }

    // Simula un bloque del callback sobre el estado del deck.
    void render_block(int frames)
    {
        std::array<ohs::audio::PlaybackSlot, ohs::audio::kMaxPlaybackSlots> slots;
        slots[0].state.store(&deck.state());
        std::array<float, ohs::audio::kMaxPlaybackSlots> gains{1.0F, 1.0F, 1.0F, 1.0F};
        std::array<ohs::audio::ChannelProcessor*, ohs::audio::kMaxPlaybackSlots> processors{};
        std::vector<float> output(static_cast<size_t>(frames) * 2);
        ohs::audio::render_channels(slots, gains, processors, 1.0F, output.data(), static_cast<size_t>(frames), 2);
    }
};

} // namespace

TEST(Deck, TransportStateMachineComplete)
{
    DeckHarness h;
    h.load_tone(1000);
    ASSERT_TRUE(h.deck.has_track());

    // play desde idle
    ASSERT_TRUE(h.deck.play().has_value());
    EXPECT_EQ(h.deck.status(), ohs::audio::PlaybackStatus::playing);
    h.render_block(100);

    // pause solo desde playing; pausa dos veces → invalid
    ASSERT_TRUE(h.deck.pause().has_value());
    EXPECT_EQ(h.deck.status(), ohs::audio::PlaybackStatus::paused);
    EXPECT_EQ(h.deck.pause().error(), ohs::deck::TransportError::invalid_transition);

    // resume solo desde paused; resume dos veces → invalid
    ASSERT_TRUE(h.deck.resume().has_value());
    EXPECT_EQ(h.deck.status(), ohs::audio::PlaybackStatus::playing);
    EXPECT_EQ(h.deck.resume().error(), ohs::deck::TransportError::invalid_transition);

    // stop desde playing → idle y posición a cero
    ASSERT_TRUE(h.deck.stop().has_value());
    EXPECT_EQ(h.deck.status(), ohs::audio::PlaybackStatus::idle);
    EXPECT_EQ(h.deck.position_frames(), 0u);
    EXPECT_EQ(h.deck.stop().error(), ohs::deck::TransportError::invalid_transition);
}

TEST(Deck, PlayWithoutTrackFails)
{
    DeckHarness h;
    EXPECT_EQ(h.deck.play().error(), ohs::deck::TransportError::no_track_loaded);
}

TEST(Deck, PlayFromPausedRestartsFromZero)
{
    DeckHarness h;
    h.load_tone(8000);
    ASSERT_TRUE(h.deck.play().has_value());
    h.render_block(1000);
    EXPECT_GT(h.deck.position_frames(), 0u);

    ASSERT_TRUE(h.deck.pause().has_value());
    ASSERT_TRUE(h.deck.play().has_value()); // reinicia desde el principio
    EXPECT_EQ(h.deck.status(), ohs::audio::PlaybackStatus::playing);
    EXPECT_EQ(h.deck.position_frames(), 0u);
}

TEST(Deck, FinishedDeckCanReplay)
{
    DeckHarness h;
    h.load_tone(100); // ~12 ms a 8 kHz → ~75 frames a 48 kHz
    ASSERT_TRUE(h.deck.play().has_value());

    bool finished = false;
    for (int i = 0; i < 40 && !finished; ++i) {
        h.render_block(512);
        finished = h.deck.status() == ohs::audio::PlaybackStatus::finished;
    }
    ASSERT_TRUE(finished);

    EXPECT_TRUE(h.deck.play().has_value()); // desde finished reinicia
    EXPECT_EQ(h.deck.status(), ohs::audio::PlaybackStatus::playing);
    EXPECT_EQ(h.deck.position_frames(), 0u);
}

TEST(Deck, VolumeClampsAndDefaults)
{
    DeckHarness h;
    EXPECT_FLOAT_EQ(h.deck.volume(), 1.0F);
    h.deck.set_volume(2.5F);
    EXPECT_FLOAT_EQ(h.deck.volume(), 1.0F);
    h.deck.set_volume(-1.0F);
    EXPECT_FLOAT_EQ(h.deck.volume(), 0.0F);
    h.deck.set_volume(0.7F);
    EXPECT_FLOAT_EQ(h.deck.volume(), 0.7F);
}

TEST(Deck, TwoDecksIndependentOnOneEngine)
{
    ohs::audio::AudioEngine engine;
    ohs::deck::Deck deck_a("A", engine);
    ohs::deck::Deck deck_b("B", engine);

    const auto path_a = ohs::test::write_fixture("ohs_indep_a.wav", ohs::test::make_wav_bytes(100));
    const auto path_b = ohs::test::write_fixture("ohs_indep_b.wav", ohs::test::make_wav_bytes(400));
    ASSERT_TRUE(deck_a.load(path_a, "a.wav").has_value());
    ASSERT_TRUE(deck_b.load(path_b, "b.wav").has_value());
    std::filesystem::remove(path_a);
    std::filesystem::remove(path_b);

    // Ambos registrados y sonando a la vez: el mix suma los dos.
    ASSERT_TRUE(deck_a.play().has_value());
    ASSERT_TRUE(deck_b.play().has_value());
    EXPECT_EQ(deck_a.status(), ohs::audio::PlaybackStatus::playing);
    EXPECT_EQ(deck_b.status(), ohs::audio::PlaybackStatus::playing);

    // Pausar A no toca B, y viceversa.
    ASSERT_TRUE(deck_a.pause().has_value());
    EXPECT_EQ(deck_a.status(), ohs::audio::PlaybackStatus::paused);
    EXPECT_EQ(deck_b.status(), ohs::audio::PlaybackStatus::playing);
    ASSERT_TRUE(deck_b.stop().has_value());
    EXPECT_EQ(deck_b.status(), ohs::audio::PlaybackStatus::idle);
    EXPECT_EQ(deck_a.status(), ohs::audio::PlaybackStatus::paused);
}

TEST(Deck, DeckIdExposed)
{
    DeckHarness h;
    EXPECT_EQ(h.deck.id(), "A");
}

TEST(Deck, DestructorFreesSlot)
{
    ohs::audio::AudioEngine engine;
    {
        ohs::deck::Deck deck("A", engine);
        (void)deck;
    }
    // Si el destructor liberó su ranura, caben los 4 slots completos.
    ohs::audio::PlaybackState s1, s2, s3, s4, s5;
    EXPECT_TRUE(engine.register_deck(s1));
    EXPECT_TRUE(engine.register_deck(s2));
    EXPECT_TRUE(engine.register_deck(s3));
    EXPECT_TRUE(engine.register_deck(s4));
    EXPECT_FALSE(engine.register_deck(s5));
    engine.unregister_deck(s1);
    EXPECT_TRUE(engine.register_deck(s5));
}
