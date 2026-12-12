#include <ohs/midi/midi_engine.hpp>

#include <gtest/gtest.h>

// Los runners de CI no tienen hardware MIDI: la prueba honesta de enumeración
// es que tenga éxito (lista, posiblemente vacía) sin excepciones escapadas.
TEST(MidiEngine, EnumerationSucceedsWithoutHardware)
{
    const ohs::midi::MidiEngine engine;
    const auto inputs = engine.input_devices();
    ASSERT_TRUE(inputs.has_value());
    const auto outputs = engine.output_devices();
    ASSERT_TRUE(outputs.has_value());
}

TEST(MidiEngine, EnumerationIsRepeatable)
{
    const ohs::midi::MidiEngine engine;
    const auto first = engine.input_devices();
    const auto second = engine.input_devices();
    ASSERT_TRUE(first.has_value());
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(first->size(), second->size());
}
