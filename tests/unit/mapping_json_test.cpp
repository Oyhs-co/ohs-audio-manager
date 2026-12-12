#include <ohs/midi/midi_engine.hpp>

#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>

using ohs::midi::parse_midi_message;

namespace {

std::filesystem::path temp_path(const std::string& name)
{
    return std::filesystem::temp_directory_path() / name;
}

void write_text(const std::filesystem::path& path, const std::string& content)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << content;
}

} // namespace

TEST(MappingJson, DefaultMappingRoundTrip)
{
    const auto path = temp_path("ohs_mapping_roundtrip.json");
    const auto original = ohs::midi::default_mapping();
    ASSERT_TRUE(ohs::midi::save_mapping_json(original, path).has_value());

    const auto loaded = ohs::midi::load_mapping_json(path);
    std::filesystem::remove(path);
    ASSERT_TRUE(loaded.has_value());
    ASSERT_EQ(loaded->size(), original.size());
    for (size_t i = 0; i < original.size(); ++i) {
        EXPECT_EQ((*loaded)[i].type, original[i].type);
        EXPECT_EQ((*loaded)[i].channel, original[i].channel);
        EXPECT_EQ((*loaded)[i].data1, original[i].data1);
        EXPECT_EQ((*loaded)[i].command, original[i].command);
        EXPECT_EQ((*loaded)[i].deck_index, original[i].deck_index);
    }
}

TEST(MappingJson, MalformedJsonRejected)
{
    const auto path = temp_path("ohs_mapping_broken.json");
    write_text(path, "{ esto no es json");
    const auto result = ohs::midi::load_mapping_json(path);
    std::filesystem::remove(path);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::midi::MappingError::invalid_format);
}

TEST(MappingJson, UnknownKeysRejected)
{
    const auto path = temp_path("ohs_mapping_unknown.json");
    write_text(path, R"({"mappings":[{"event":"note_on","channel":0,"data1":60,)"
                     R"("command":"play_pause_deck","deck":0,"extra":1}]})");
    const auto result = ohs::midi::load_mapping_json(path);
    std::filesystem::remove(path);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::midi::MappingError::invalid_format);
}

TEST(MappingJson, UnknownEventOrCommandRejected)
{
    const auto path = temp_path("ohs_mapping_badtype.json");
    write_text(path, R"({"mappings":[{"event":"note_x","channel":0,"data1":60,)"
                     R"("command":"play_pause_deck","deck":0}]})");
    const auto result = ohs::midi::load_mapping_json(path);
    std::filesystem::remove(path);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::midi::MappingError::invalid_format);
}

TEST(MappingJson, OutOfRangeValuesRejected)
{
    const auto path = temp_path("ohs_mapping_range.json");
    // Canal 16 no existe (0-15).
    write_text(path, R"({"mappings":[{"event":"note_on","channel":16,"data1":60,)"
                     R"("command":"play_pause_deck","deck":0}]})");
    const auto result = ohs::midi::load_mapping_json(path);
    std::filesystem::remove(path);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::midi::MappingError::invalid_format);
}

TEST(MappingJson, DeckBeyondTwoRejected)
{
    const auto path = temp_path("ohs_mapping_deck.json");
    write_text(path, R"({"mappings":[{"event":"note_on","channel":0,"data1":60,)"
                     R"("command":"play_pause_deck","deck":2}]})");
    const auto result = ohs::midi::load_mapping_json(path);
    std::filesystem::remove(path);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ohs::midi::MappingError::invalid_format);
}

TEST(MappingJson, CustomMappingDrivesMap)
{
    ohs::midi::MidiMapping custom;
    custom.push_back(ohs::midi::MidiBinding{
        .type = ohs::midi::MidiEventType::control_change,
        .channel = 3,
        .data1 = 40,
        .command = ohs::midi::MidiCommandType::fader,
        .deck_index = 1,
    });

    const auto event = parse_midi_message({0xB3, 40, 100});
    ASSERT_TRUE(event.has_value());
    const auto command = map_midi_event(*event, custom);
    ASSERT_TRUE(command.has_value());
    EXPECT_EQ(command->type, ohs::midi::MidiCommandType::fader);
    EXPECT_EQ(command->deck_index, 1u);
    EXPECT_NEAR(command->value, 100.0F / 127.0F, 0.001F);

    // El mapping por defecto no vincula este CC en canal 3.
    EXPECT_FALSE(map_midi_event(*event).has_value());
}
