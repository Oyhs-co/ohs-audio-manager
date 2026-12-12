#include <ohs/midi/midi_engine.hpp>

#include <gtest/gtest.h>
#include <vector>

using ohs::midi::map_midi_event;
using ohs::midi::parse_midi_message;

namespace {

std::vector<unsigned char> message(unsigned char status, unsigned char data1, unsigned char data2)
{
    return {status, data1, data2};
}

} // namespace

TEST(MidiParser, NoteOnParsesWithNormalizedVelocity)
{
    const auto event = parse_midi_message(message(0x90, 60, 100));
    ASSERT_TRUE(event.has_value());
    EXPECT_EQ(event->type, ohs::midi::MidiEventType::note_on);
    EXPECT_EQ(event->channel, 0);
    EXPECT_EQ(event->data1, 60);
    EXPECT_NEAR(event->value, 100.0F / 127.0F, 0.001F);
}

TEST(MidiParser, NoteOnWithZeroVelocityIsNoteOff)
{
    const auto event = parse_midi_message(message(0x90, 60, 0));
    ASSERT_TRUE(event.has_value());
    EXPECT_EQ(event->type, ohs::midi::MidiEventType::note_off);
}

TEST(MidiParser, NoteOffParses)
{
    const auto event = parse_midi_message(message(0x81, 40, 64));
    ASSERT_TRUE(event.has_value());
    EXPECT_EQ(event->type, ohs::midi::MidiEventType::note_off);
    EXPECT_EQ(event->channel, 1);
}

TEST(MidiParser, ControlChangeParses)
{
    const auto event = parse_midi_message(message(0xB5, 18, 127));
    ASSERT_TRUE(event.has_value());
    EXPECT_EQ(event->type, ohs::midi::MidiEventType::control_change);
    EXPECT_EQ(event->channel, 5);
    EXPECT_EQ(event->data1, 18);
    EXPECT_FLOAT_EQ(event->value, 1.0F);
}

TEST(MidiParser, MalformedMessagesAreRejected)
{
    EXPECT_FALSE(parse_midi_message({}).has_value());
    EXPECT_FALSE(parse_midi_message({0x90}).has_value());
    EXPECT_FALSE(parse_midi_message({0x90, 60}).has_value());      // note a 2 bytes
    EXPECT_FALSE(parse_midi_message({0xC0, 20}).has_value());      // program change
    EXPECT_FALSE(parse_midi_message({0xF0, 1, 2}).has_value());    // sysex/otros
}

TEST(MidiMapping, DefaultBindings)
{
    // Nota 60 canal 0 → play/pause del deck 0.
    const auto play = map_midi_event(*parse_midi_message(message(0x90, 60, 127)));
    ASSERT_TRUE(play.has_value());
    EXPECT_EQ(play->type, ohs::midi::MidiCommandType::play_pause_deck);
    EXPECT_EQ(play->deck_index, 0u);

    // Nota 61 → deck 1.
    const auto play_b = map_midi_event(*parse_midi_message(message(0x90, 61, 127)));
    ASSERT_TRUE(play_b.has_value());
    EXPECT_EQ(play_b->deck_index, 1u);

    // CC 18 → fader A con valor normalizado.
    const auto fader = map_midi_event(*parse_midi_message(message(0xB0, 18, 64)));
    ASSERT_TRUE(fader.has_value());
    EXPECT_EQ(fader->type, ohs::midi::MidiCommandType::fader);
    EXPECT_EQ(fader->deck_index, 0u);
    EXPECT_NEAR(fader->value, 64.0F / 127.0F, 0.001F);

    // CC 20 → crossfader.
    const auto xfader = map_midi_event(*parse_midi_message(message(0xB0, 20, 127)));
    ASSERT_TRUE(xfader.has_value());
    EXPECT_EQ(xfader->type, ohs::midi::MidiCommandType::crossfader);
}

TEST(MidiMapping, UnboundEventsYieldNothing)
{
    // Nota no vinculada.
    EXPECT_FALSE(map_midi_event(*parse_midi_message(message(0x90, 99, 127))).has_value());
    // NoteOff no genera comandos por defecto.
    EXPECT_FALSE(map_midi_event(*parse_midi_message(message(0x80, 60, 0))).has_value());
    // Canal equivocado (vinculación es canal 0).
    EXPECT_FALSE(map_midi_event(*parse_midi_message(message(0x91, 60, 127))).has_value());
    // CC no vinculado.
    EXPECT_FALSE(map_midi_event(*parse_midi_message(message(0xB0, 99, 64))).has_value());
}
