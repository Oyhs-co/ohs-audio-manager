#include <ohs/lighting/fixture.hpp>
#include <ohs/lighting/profile.hpp>
#include <ohs/lighting/repository.hpp>
#include <ohs/lighting/scene.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>

namespace {

using ohs::lighting::Fixture;
using ohs::lighting::FixtureType;
using ohs::lighting::LightingRepository;
using ohs::lighting::ProfileError;
using ohs::lighting::Scene;
using ohs::lighting::SceneChannel;

// Ruta de BD limpia: elimina cualquier resto de ejecuciones anteriores.
std::filesystem::path fresh_db_path(const std::string& name)
{
    const auto path = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return path;
}

struct DbHarness
{
    std::filesystem::path path;
    std::unique_ptr<LightingRepository> repository;

    explicit DbHarness(const std::string& name)
        : path(fresh_db_path(name))
        , repository(std::make_unique<LightingRepository>(path))
    {
    }

    ~DbHarness()
    {
        repository.reset(); // cerrar la BD antes de borrar el archivo
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
};

std::filesystem::path profile_path(const std::string& name)
{
    return std::filesystem::temp_directory_path() / name;
}

void write_text(const std::filesystem::path& path, const std::string& content)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << content;
}

Fixture make_dimmer(const std::string& name)
{
    Fixture fixture;
    fixture.name = name;
    fixture.type = FixtureType::dimmer;
    fixture.universe = 1;
    fixture.address = 5;
    fixture.channel_count = 1;
    return fixture;
}

Fixture make_rgb(const std::string& name)
{
    Fixture fixture;
    fixture.name = name;
    fixture.type = FixtureType::rgb;
    fixture.universe = 2;
    fixture.address = 100;
    fixture.channel_count = 3;
    return fixture;
}

std::optional<Fixture> find_fixture(const std::vector<Fixture>& fixtures, const std::string& name)
{
    const auto it = std::ranges::find(fixtures, name, &Fixture::name);
    return it == fixtures.end() ? std::nullopt : std::optional<Fixture>(*it);
}

std::optional<SceneChannel>
find_channel(const std::vector<SceneChannel>& channels, std::uint16_t universe, std::uint16_t address)
{
    const auto it = std::ranges::find_if(channels, [&](const SceneChannel& channel) {
        return channel.universe == universe && channel.address == address;
    });
    return it == channels.end() ? std::nullopt : std::optional<SceneChannel>(*it);
}

} // namespace

TEST(ProfileJson, RoundTripPreservesFixturesAndScenes)
{
    DbHarness source("ohs_test_profile_src.db");
    const auto dimmer_id = source.repository->add_fixture(make_dimmer("Dimmer 1"));
    const auto rgb_id = source.repository->add_fixture(make_rgb("Par 1"));
    ASSERT_TRUE(dimmer_id.has_value());
    ASSERT_TRUE(rgb_id.has_value());
    const auto scene_id = source.repository->create_scene("Rojo");
    ASSERT_TRUE(scene_id.has_value());
    ASSERT_TRUE(
        source.repository->set_scene_channel(*scene_id, SceneChannel{1, 5, 255}).has_value());
    ASSERT_TRUE(
        source.repository->set_scene_channel(*scene_id, SceneChannel{2, 100, 128}).has_value());

    const auto path = profile_path("ohs_profile_roundtrip.json");
    ASSERT_TRUE(ohs::lighting::save_profile_json(*source.repository, path).has_value());

    DbHarness target("ohs_test_profile_dst.db"); // BD limpia nueva
    const auto loaded = ohs::lighting::load_profile_json(path, *target.repository);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    ASSERT_TRUE(loaded.has_value());

    const auto fixtures = target.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    ASSERT_EQ(fixtures->size(), 2u); // BD nueva: sin choques de nombre
    const auto dimmer = find_fixture(*fixtures, "Dimmer 1");
    const auto rgb = find_fixture(*fixtures, "Par 1");
    ASSERT_TRUE(dimmer.has_value());
    ASSERT_TRUE(rgb.has_value());
    EXPECT_GT(dimmer->id, 0);
    EXPECT_EQ(dimmer->type, FixtureType::dimmer);
    EXPECT_EQ(dimmer->universe, 1);
    EXPECT_EQ(dimmer->address, 5);
    EXPECT_EQ(dimmer->channel_count, 1);
    EXPECT_GT(rgb->id, 0);
    EXPECT_EQ(rgb->type, FixtureType::rgb);
    EXPECT_EQ(rgb->universe, 2);
    EXPECT_EQ(rgb->address, 100);
    EXPECT_EQ(rgb->channel_count, 3);

    const auto scenes = target.repository->list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ(scenes->size(), 1u);
    EXPECT_EQ((*scenes)[0].name, "Rojo");
    ASSERT_EQ((*scenes)[0].channels.size(), 2u);
    const auto channel_a = find_channel((*scenes)[0].channels, 1, 5);
    const auto channel_b = find_channel((*scenes)[0].channels, 2, 100);
    ASSERT_TRUE(channel_a.has_value());
    ASSERT_TRUE(channel_b.has_value());
    EXPECT_EQ(channel_a->value, 255);
    EXPECT_EQ(channel_b->value, 128);
}

TEST(ProfileJson, MalformedJsonLeavesRepositoryIntact)
{
    DbHarness harness("ohs_test_profile_broken.db");
    ASSERT_TRUE(harness.repository->add_fixture(make_dimmer("Original")).has_value());
    const auto scene_id = harness.repository->create_scene("Escena original");
    ASSERT_TRUE(scene_id.has_value());

    const auto path = profile_path("ohs_profile_broken.json");
    write_text(path, "{ esto no es json");
    const auto result = ohs::lighting::load_profile_json(path, *harness.repository);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ProfileError::invalid_format);

    // Nada cambió en la BD.
    const auto fixtures = harness.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    ASSERT_EQ(fixtures->size(), 1u);
    EXPECT_EQ((*fixtures)[0].name, "Original");
    const auto scenes = harness.repository->list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ(scenes->size(), 1u);
    EXPECT_EQ((*scenes)[0].name, "Escena original");
}

TEST(ProfileJson, OutOfRangeFixtureRejectedWithoutPartialApply)
{
    DbHarness harness("ohs_test_profile_range.db");

    // Un fixture válido seguido de uno fuera de rango: nada debe aplicarse.
    write_text(profile_path("ohs_profile_range.json"),
               R"({"profile_version":1,)"
               R"("fixtures":[{"name":"Bueno","type":"dimmer","universe":1,"address":1,)"
               R"("channel_count":1},)"
               R"({"name":"Malo","type":"dimmer","universe":1,"address":600,)"
               R"("channel_count":1}],)"
               R"("scenes":[]})");
    const auto result =
        ohs::lighting::load_profile_json(profile_path("ohs_profile_range.json"), *harness.repository);
    std::error_code ec;
    std::filesystem::remove(profile_path("ohs_profile_range.json"), ec);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ProfileError::invalid_format);

    const auto fixtures = harness.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    EXPECT_TRUE(fixtures->empty()); // ni el válido llegó a aplicarse
}

TEST(ProfileJson, DuplicateNameImportGetsSuffix)
{
    DbHarness harness("ohs_test_profile_dup.db");
    ASSERT_TRUE(harness.repository->add_fixture(make_dimmer("Par LED")).has_value());

    write_text(profile_path("ohs_profile_dup.json"),
               R"({"profile_version":1,)"
               R"("fixtures":[{"name":"Par LED","type":"dimmer","universe":1,"address":10,)"
               R"("channel_count":1}],)"
               R"("scenes":[]})");
    const auto result =
        ohs::lighting::load_profile_json(profile_path("ohs_profile_dup.json"), *harness.repository);
    std::error_code ec;
    std::filesystem::remove(profile_path("ohs_profile_dup.json"), ec);
    ASSERT_TRUE(result.has_value());

    const auto fixtures = harness.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    ASSERT_EQ(fixtures->size(), 2u);
    const auto original = find_fixture(*fixtures, "Par LED");
    const auto imported = find_fixture(*fixtures, "Par LED (importado)");
    ASSERT_TRUE(original.has_value());
    ASSERT_TRUE(imported.has_value());
    EXPECT_EQ(original->address, 5);
    EXPECT_EQ(imported->address, 10);
}

// VS-06.3: un choque a mitad de la importación (X y "X (importado)" ya existen,
// igual que S y "S (importado)") falla y la BD queda EXACTAMENTE como antes:
// el fixture A y la escena T válidos NO quedan insertados.
TEST(ProfileJson, FailedImportRollsBackEverything)
{
    DbHarness harness("ohs_test_profile_rollback.db");
    ASSERT_TRUE(harness.repository->add_fixture(make_dimmer("X")).has_value());
    ASSERT_TRUE(harness.repository->add_fixture(make_dimmer("X (importado)")).has_value());
    const auto scene_id = harness.repository->create_scene("S");
    ASSERT_TRUE(scene_id.has_value());
    ASSERT_TRUE(harness.repository->create_scene("S (importado)").has_value());

    // Perfil válido: fixtures [A, X] y escenas [T, S]. X y S chocan dos veces
    // (nombre y nombre+sufijo), así que la importación se interrumpe tras A.
    write_text(profile_path("ohs_profile_rollback.json"),
               R"({"profile_version":1,)"
               R"("fixtures":[{"name":"A","type":"dimmer","universe":1,"address":1,)"
               R"("channel_count":1},)"
               R"({"name":"X","type":"dimmer","universe":1,"address":2,)"
               R"("channel_count":1}],)"
               R"("scenes":[{"name":"T","channels":[{"universe":1,"address":3,"value":10}]},)"
               R"({"name":"S","channels":[]}]})");
    const auto result =
        ohs::lighting::load_profile_json(profile_path("ohs_profile_rollback.json"),
                                         *harness.repository);
    std::error_code ec;
    std::filesystem::remove(profile_path("ohs_profile_rollback.json"), ec);
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error(), ProfileError::cannot_read);

    // Estado previo intacto: ni A ni T sobreviven al rollback.
    const auto fixtures = harness.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    ASSERT_EQ(fixtures->size(), 2u);
    EXPECT_EQ((*fixtures)[0].name, "X");
    EXPECT_EQ((*fixtures)[1].name, "X (importado)");
    EXPECT_FALSE(find_fixture(*fixtures, "A").has_value());

    const auto scenes = harness.repository->list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ(scenes->size(), 2u);
    EXPECT_EQ((*scenes)[0].name, "S");
    EXPECT_EQ((*scenes)[1].name, "S (importado)");
}
