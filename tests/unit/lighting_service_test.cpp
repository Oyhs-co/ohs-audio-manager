// VS-06.5: pruebas de la fachada LightingService sobre BD temporal y receptor
// UDP de loopback (sin hardware, mismo patrón que sacn_test.cpp).

#include <ohs/app/lighting_service.hpp>

#include <ohs/lighting/fixture.hpp>
#include <ohs/lighting/sacn.hpp>
#include <ohs/lighting/udp_socket.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>

using ohs::app::LightingService;
using ohs::lighting::Fixture;
using ohs::lighting::FixtureType;
using ohs::lighting::LightingError;
using ohs::lighting::Scene;
using ohs::lighting::UdpSocket;

namespace {

// Offsets del paquete E1.31 (mismos que sacn_test.cpp; campos big-endian).
constexpr std::size_t kUniverseOffset = 113;
constexpr std::size_t kPropertyValueOffset = 125;

// Ruta de BD limpia: elimina cualquier resto de ejecuciones anteriores.
std::filesystem::path fresh_db_path(const std::string& name)
{
    const auto path = std::filesystem::temp_directory_path() / name;
    std::error_code ec;
    std::filesystem::remove(path, ec);
    return path;
}

Fixture make_fixture(const std::string& name, std::uint16_t universe, std::uint16_t address,
                     std::uint16_t channels)
{
    Fixture fixture;
    fixture.name = name;
    fixture.type = FixtureType::rgb;
    fixture.universe = universe;
    fixture.address = address;
    fixture.channel_count = channels;
    return fixture;
}

} // namespace

TEST(LightingService, CrudFixturesAndScenesDelegatesToRepository)
{
    const auto db = fresh_db_path("lighting_service_crud.db");
    LightingService service(db, "127.0.0.1", 5555);

    const auto fixture_id = service.create_fixture(make_fixture("Par 1", 1, 1, 3));
    ASSERT_TRUE(fixture_id.has_value());
    EXPECT_GT(*fixture_id, 0);

    const auto fixtures = service.list_fixtures();
    ASSERT_TRUE(fixtures.has_value());
    ASSERT_EQ(fixtures->size(), 1u);
    EXPECT_EQ((*fixtures)[0].name, "Par 1");

    // Duplicado de nombre → duplicate_name.
    const auto dup = service.create_fixture(make_fixture("Par 1", 1, 10, 1));
    ASSERT_TRUE(!dup.has_value());
    EXPECT_EQ(dup.error(), LightingError::duplicate_name);

    // Fixture inválido (bloque cruza el universo) → invalid_fixture.
    const auto invalid = service.create_fixture(make_fixture("Malo", 1, 511, 5));
    ASSERT_TRUE(!invalid.has_value());
    EXPECT_EQ(invalid.error(), LightingError::invalid_fixture);

    const auto scene_id = service.create_scene("Ambiente");
    ASSERT_TRUE(scene_id.has_value());
    auto scenes = service.list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ(scenes->size(), 1u);
    EXPECT_EQ((*scenes)[0].name, "Ambiente");

    ASSERT_TRUE(service.delete_fixture(*fixture_id).has_value());
    ASSERT_TRUE(service.delete_scene(*scene_id).has_value());
    scenes = service.list_scenes();
    ASSERT_TRUE(scenes.has_value());
    EXPECT_TRUE(scenes->empty());
}

TEST(LightingService, AssignChannelsReplacesSceneContent)
{
    const auto db = fresh_db_path("lighting_service_assign.db");
    LightingService service(db, "127.0.0.1", 5555);

    const auto fixture_id = service.create_fixture(make_fixture("Par", 1, 1, 3));
    ASSERT_TRUE(fixture_id.has_value());
    const auto scene_id = service.create_scene("Rojo");
    ASSERT_TRUE(scene_id.has_value());

    const auto assigned = service.assign_fixture_channels(*scene_id, 200);
    ASSERT_TRUE(assigned.has_value());
    EXPECT_EQ(*assigned, 3); // un canal por canal DMX del fixture

    auto scenes = service.list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ(scenes->size(), 1u);
    ASSERT_EQ(scenes->at(0).channels.size(), 3u);
    for (const auto& channel : scenes->at(0).channels) {
        EXPECT_EQ(channel.universe, 1);
        EXPECT_EQ(channel.value, 200);
    }

    // Reasignar reemplaza (no acumula).
    ASSERT_TRUE(service.assign_fixture_channels(*scene_id, 100).has_value());
    scenes = service.list_scenes();
    ASSERT_TRUE(scenes.has_value());
    ASSERT_EQ(scenes->size(), 1u);
    ASSERT_EQ(scenes->at(0).channels.size(), 3u);
    EXPECT_EQ(scenes->at(0).channels[0].value, 100);
}

// Aplicar escena envía un paquete sACN por universo tocado, recibido por loopback.
TEST(LightingService, ApplySceneSendsUniversesOverLoopback)
{
    UdpSocket receiver;
    ASSERT_TRUE(receiver.bind(0));
    const auto port = receiver.bound_port();
    ASSERT_NE(port, 0);

    const auto db = fresh_db_path("lighting_service_apply.db");
    LightingService service(db, "127.0.0.1", port);

    ASSERT_TRUE(service.create_fixture(make_fixture("U1", 1, 1, 3)).has_value());
    ASSERT_TRUE(service.create_fixture(make_fixture("U2", 2, 1, 1)).has_value());
    const auto scene_id = service.create_scene("Dos universos");
    ASSERT_TRUE(scene_id.has_value());
    ASSERT_TRUE(service.assign_fixture_channels(*scene_id, 255).has_value());

    const auto summary = service.apply_scene_now(*scene_id);
    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->universes_sent, 2);
    EXPECT_EQ(summary->universes_failed, 0);

    std::array<std::uint8_t, 2048> buffer{};
    for (int expected_universe = 1; expected_universe <= 2; ++expected_universe) {
        const auto received = receiver.receive(buffer.data(), buffer.size(), 2000);
        ASSERT_TRUE(received.has_value()) << "sin paquete para universo " << expected_universe;
        ASSERT_EQ(*received, ohs::lighting::kSacnPacketSize);
        EXPECT_EQ(buffer[kUniverseOffset + 1], static_cast<std::uint8_t>(expected_universe));
    }
    // Valores capturados por assign: canal 1 del universo 1 (rgb, 3 canales a 255).
    EXPECT_EQ(buffer[kPropertyValueOffset + 1], 255);
}

// Destination inalcanzable: el fallo se informa en el resumen, nunca silenciado.
// Un hostname inválido falla en getaddrinfo sin depender de red.
TEST(LightingService, SendFailureIsReportedNotSilent)
{
    const auto db = fresh_db_path("lighting_service_fail.db");
    LightingService service(db, "host invalido", 5555);

    ASSERT_TRUE(service.create_fixture(make_fixture("Par", 1, 1, 1)).has_value());
    const auto scene_id = service.create_scene("S");
    ASSERT_TRUE(scene_id.has_value());
    ASSERT_TRUE(service.assign_fixture_channels(*scene_id, 255).has_value());

    const auto summary = service.apply_scene_now(*scene_id);
    ASSERT_TRUE(summary.has_value());
    EXPECT_EQ(summary->universes_sent, 0);
    EXPECT_EQ(summary->universes_failed, 1);
}

TEST(LightingService, SequenceStartStopAndDoubleStartGuard)
{
    const auto db = fresh_db_path("lighting_service_sequence.db");
    LightingService service(db, "127.0.0.1", 5555);

    // Sin escenas no arranca.
    EXPECT_FALSE(service.start_sequence(50));

    ASSERT_TRUE(service.create_fixture(make_fixture("Par", 1, 1, 1)).has_value());
    const auto scene_id = service.create_scene("S");
    ASSERT_TRUE(scene_id.has_value());
    ASSERT_TRUE(service.assign_fixture_channels(*scene_id, 128).has_value());

    // Bucle continuo (repetitions 0) hasta stop explícito.
    EXPECT_TRUE(service.start_sequence(50));
    EXPECT_TRUE(service.sequence_running());
    EXPECT_FALSE(service.start_sequence(50)); // doble arranque rechazado
    service.stop_sequence();
    EXPECT_FALSE(service.sequence_running());

    // Cambiar destino detiene la secuencia en curso.
    ASSERT_TRUE(service.start_sequence(50));
    service.set_destination("127.0.0.1", 5556);
    EXPECT_FALSE(service.sequence_running());
    EXPECT_EQ(service.destination_port(), 5556);
}

TEST(LightingService, UnopenableDatabaseSurfacesError)
{
    // Padre inexistente: SQLite no puede crear el archivo → cannot_open hacia la UI.
    const auto db = std::filesystem::temp_directory_path()
                    / "ohs-lighting-parent-no-existe" / "lighting.db";
    std::error_code ec;
    std::filesystem::remove_all(db.parent_path(), ec); // limpiar restos previos

    LightingService service(db, "127.0.0.1", 5555);
    const auto fixtures = service.list_fixtures();
    ASSERT_TRUE(!fixtures.has_value());
    EXPECT_EQ(fixtures.error(), LightingError::cannot_open);
}
