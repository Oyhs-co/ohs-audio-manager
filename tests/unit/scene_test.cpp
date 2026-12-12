#include <ohs/lighting/repository.hpp>
#include <ohs/lighting/scene.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>

namespace {

using ohs::lighting::kMaxUniverses;
using ohs::lighting::LightingError;
using ohs::lighting::SceneChannel;
using ohs::lighting::UniverseBuffer;

using Universes = std::array<UniverseBuffer, kMaxUniverses>;

// Ruta de BD limpia: elimina cualquier resto de ejecuciones anteriores.
std::filesystem::path fresh_db_path(const std::string& name)
{
    const auto path = std::filesystem::temp_directory_path() / name;
    std::filesystem::remove(path);
    return path;
}

struct DbHarness
{
    std::filesystem::path path;
    std::unique_ptr<ohs::lighting::LightingRepository> repository;

    DbHarness()
        : path(fresh_db_path("ohs_test_lighting_scenes.db"))
        , repository(std::make_unique<ohs::lighting::LightingRepository>(path))
    {
    }

    ~DbHarness()
    {
        repository.reset(); // cerrar la BD antes de borrar el archivo
        std::filesystem::remove(path);
    }
};

} // namespace

TEST(ApplyScene, WritesChannelsIntoCorrectUniverses)
{
    Universes universes{};
    ohs::lighting::Scene scene;
    scene.channels = {
        SceneChannel{.universe = 1, .address = 1, .value = 255},
        SceneChannel{.universe = 2, .address = 100, .value = 128},
        SceneChannel{.universe = 8, .address = 512, .value = 7},
    };
    ohs::lighting::apply_scene(universes, scene);
    EXPECT_EQ(universes[0][0], 255);
    EXPECT_EQ(universes[1][99], 128);
    EXPECT_EQ(universes[7][511], 7);
    // Solo se escriben las direcciones de la escena.
    EXPECT_EQ(universes[0][1], 0);
    EXPECT_EQ(universes[7][510], 0);
}

TEST(ApplyScene, IgnoresInvalidChannels)
{
    Universes universes{};
    ohs::lighting::Scene scene;
    scene.channels = {
        SceneChannel{.universe = 1, .address = 1, .value = 10}, // válido
        SceneChannel{.universe = 0, .address = 1, .value = 255}, // universo inexistente
        SceneChannel{.universe = static_cast<std::uint16_t>(kMaxUniverses + 1),
                     .address = 1,
                     .value = 255}, // > kMaxUniverses: fuera del búfer, ignorado
        SceneChannel{.universe = 1, .address = 0, .value = 255}, // dirección inválida
        SceneChannel{.universe = 1, .address = 513, .value = 255}, // dirección inválida
    };
    ohs::lighting::apply_scene(universes, scene);
    EXPECT_EQ(universes[0][0], 10);
    EXPECT_EQ(universes[0][1], 0);
    EXPECT_EQ(universes[1][0], 0);
}

TEST(ApplyScene, EmptySceneChangesNothing)
{
    Universes universes{};
    universes[3][200] = 42; // estado previo del búfer
    ohs::lighting::Scene empty;
    ohs::lighting::apply_scene(universes, empty);
    EXPECT_EQ(universes[3][200], 42);
}

TEST(SceneStore, CreateListWithChannelsAndClear)
{
    DbHarness h;
    const auto scene = h.repository->create_scene("Ambiente cálido");
    ASSERT_TRUE(scene.has_value());

    ASSERT_TRUE(h.repository->set_scene_channel(*scene, {.universe = 1, .address = 1, .value = 200}).has_value());
    ASSERT_TRUE(h.repository->set_scene_channel(*scene, {.universe = 1, .address = 10, .value = 64}).has_value());
    ASSERT_TRUE(h.repository->set_scene_channel(*scene, {.universe = 2, .address = 5, .value = 128}).has_value());

    auto scenes = h.repository->list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ(scenes->size(), 1u);
    EXPECT_EQ((*scenes)[0].id, *scene);
    EXPECT_EQ((*scenes)[0].name, "Ambiente cálido");
    ASSERT_EQ((*scenes)[0].channels.size(), 3u);
    // Canales ordenados por (universe, address).
    EXPECT_EQ((*scenes)[0].channels[0].universe, 1);
    EXPECT_EQ((*scenes)[0].channels[0].address, 1);
    EXPECT_EQ((*scenes)[0].channels[0].value, 200);
    EXPECT_EQ((*scenes)[0].channels[1].address, 10);
    EXPECT_EQ((*scenes)[0].channels[2].universe, 2);

    // Limpiar canales deja la escena vacía, no la borra.
    ASSERT_TRUE(h.repository->clear_scene_channels(*scene).has_value());
    scenes = h.repository->list_scenes();
    ASSERT_EQ(scenes->size(), 1u);
    EXPECT_TRUE((*scenes)[0].channels.empty());
}

TEST(SceneStore, UpsertOverwritesSameAddress)
{
    DbHarness h;
    const auto scene = h.repository->create_scene("Upsert");
    ASSERT_TRUE(scene.has_value());
    ASSERT_TRUE(h.repository->set_scene_channel(*scene, {.universe = 1, .address = 7, .value = 30}).has_value());
    ASSERT_TRUE(h.repository->set_scene_channel(*scene, {.universe = 1, .address = 7, .value = 99}).has_value());

    const auto scenes = h.repository->list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ((*scenes)[0].channels.size(), 1u);
    EXPECT_EQ((*scenes)[0].channels[0].value, 99);
}

TEST(SceneStore, ChannelOnMissingSceneFails)
{
    DbHarness h;
    const auto result = h.repository->set_scene_channel(1234, {.universe = 1, .address = 1, .value = 1});
    EXPECT_EQ(result.error(), LightingError::not_found);
}

TEST(SceneStore, DuplicateNameFails)
{
    DbHarness h;
    ASSERT_TRUE(h.repository->create_scene("Show").has_value());
    EXPECT_EQ(h.repository->create_scene("Show").error(), LightingError::duplicate_name);
}

TEST(SceneStore, DeleteSceneRemovesItAndItsChannels)
{
    DbHarness h;
    const auto scene = h.repository->create_scene("Borrable");
    ASSERT_TRUE(scene.has_value());
    ASSERT_TRUE(h.repository->set_scene_channel(*scene, {.universe = 1, .address = 2, .value = 9}).has_value());

    ASSERT_TRUE(h.repository->delete_scene(*scene).has_value());
    const auto scenes = h.repository->list_scenes();
    ASSERT_TRUE(scenes.has_value());
    EXPECT_TRUE(scenes->empty());

    EXPECT_EQ(h.repository->delete_scene(*scene).error(), LightingError::not_found);
}
