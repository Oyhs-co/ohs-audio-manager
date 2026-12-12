#include <ohs/lighting/fixture.hpp>
#include <ohs/lighting/repository.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <memory>

namespace {

using ohs::lighting::Fixture;
using ohs::lighting::FixtureType;
using ohs::lighting::LightingError;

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
        : path(fresh_db_path("ohs_test_lighting_fixtures.db"))
        , repository(std::make_unique<ohs::lighting::LightingRepository>(path))
    {
    }

    ~DbHarness()
    {
        repository.reset(); // cerrar la BD antes de borrar el archivo
        std::filesystem::remove(path);
    }
};

Fixture make_rgb()
{
    Fixture fixture;
    fixture.name = "Par LED 1";
    fixture.type = FixtureType::rgb;
    fixture.universe = 1;
    fixture.address = 1;
    fixture.channel_count = 3;
    return fixture;
}

} // namespace

TEST(FixtureValidation, AcceptsValidFixtures)
{
    EXPECT_TRUE(ohs::lighting::validate_fixture(make_rgb()).has_value());

    Fixture dimmer; // defaults: dimmer, universo 1, dirección 1
    dimmer.name = "Dimmer genérico";
    EXPECT_TRUE(ohs::lighting::validate_fixture(dimmer).has_value());

    Fixture boundary;
    boundary.name = "Límites";
    boundary.universe = 63999;
    boundary.address = 512;
    boundary.channel_count = 1;
    EXPECT_TRUE(ohs::lighting::validate_fixture(boundary).has_value());
}

TEST(FixtureValidation, RejectsInvalidFields)
{
    Fixture fixture = make_rgb();
    fixture.name.clear();
    EXPECT_EQ(ohs::lighting::validate_fixture(fixture).error(), LightingError::invalid_fixture);

    fixture = make_rgb();
    fixture.universe = 0;
    EXPECT_EQ(ohs::lighting::validate_fixture(fixture).error(), LightingError::invalid_fixture);

    fixture = make_rgb();
    fixture.universe = 64000;
    EXPECT_EQ(ohs::lighting::validate_fixture(fixture).error(), LightingError::invalid_fixture);

    fixture = make_rgb();
    fixture.address = 0;
    EXPECT_EQ(ohs::lighting::validate_fixture(fixture).error(), LightingError::invalid_fixture);

    fixture = make_rgb();
    fixture.address = 513;
    EXPECT_EQ(ohs::lighting::validate_fixture(fixture).error(), LightingError::invalid_fixture);

    fixture = make_rgb();
    fixture.channel_count = 0;
    EXPECT_EQ(ohs::lighting::validate_fixture(fixture).error(), LightingError::invalid_fixture);

    // Cruza el universo: 512 + 2 - 1 = 513 > 512.
    fixture = make_rgb();
    fixture.address = 512;
    fixture.channel_count = 2;
    EXPECT_EQ(ohs::lighting::validate_fixture(fixture).error(), LightingError::invalid_fixture);
}

TEST(FixtureStore, AddListAndRemove)
{
    DbHarness h;
    const auto added = h.repository->add_fixture(make_rgb());
    ASSERT_TRUE(added.has_value());
    EXPECT_GT(*added, 0);

    auto fixtures = h.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    ASSERT_EQ(fixtures->size(), 1u);
    EXPECT_EQ((*fixtures)[0].id, *added);
    EXPECT_EQ((*fixtures)[0].name, "Par LED 1");
    EXPECT_EQ((*fixtures)[0].type, FixtureType::rgb);
    EXPECT_EQ((*fixtures)[0].universe, 1);
    EXPECT_EQ((*fixtures)[0].address, 1);
    EXPECT_EQ((*fixtures)[0].channel_count, 3);

    ASSERT_TRUE(h.repository->remove_fixture(*added).has_value());
    fixtures = h.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    EXPECT_TRUE(fixtures->empty());

    // Borrar de nuevo: ya no existe.
    EXPECT_EQ(h.repository->remove_fixture(*added).error(), LightingError::not_found);
}

TEST(FixtureStore, RejectsInvalidAndDuplicateNames)
{
    DbHarness h;
    Fixture invalid; // name vacío
    EXPECT_EQ(h.repository->add_fixture(invalid).error(), LightingError::invalid_fixture);

    ASSERT_TRUE(h.repository->add_fixture(make_rgb()).has_value());
    Fixture duplicate = make_rgb();
    duplicate.address = 10;
    EXPECT_EQ(h.repository->add_fixture(duplicate).error(), LightingError::duplicate_name);
}

TEST(FixtureStore, UpdateFixture)
{
    DbHarness h;
    const auto first = h.repository->add_fixture(make_rgb());
    ASSERT_TRUE(first.has_value());
    Fixture other;
    other.name = "Estrobo";
    other.address = 100;
    const auto second = h.repository->add_fixture(other);
    ASSERT_TRUE(second.has_value());

    Fixture updated = make_rgb();
    updated.id = *first;
    updated.name = "Par LED 2";
    updated.address = 200;
    ASSERT_TRUE(h.repository->update_fixture(updated).has_value());

    const auto fixtures = h.repository->list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    ASSERT_EQ(fixtures->size(), 2u);
    const auto it = std::ranges::find(*fixtures, *first, &Fixture::id);
    ASSERT_NE(it, fixtures->end());
    EXPECT_EQ(it->name, "Par LED 2");
    EXPECT_EQ(it->address, 200);

    // id inexistente.
    updated.id = 99999;
    updated.name = "Libre";
    EXPECT_EQ(h.repository->update_fixture(updated).error(), LightingError::not_found);

    // Nombre que ya usa otro fixture.
    updated.id = *first;
    updated.name = "Estrobo";
    EXPECT_EQ(h.repository->update_fixture(updated).error(), LightingError::duplicate_name);

    // Contenido inválido se rechaza antes de tocar la BD.
    updated.name.clear();
    EXPECT_EQ(h.repository->update_fixture(updated).error(), LightingError::invalid_fixture);
}
