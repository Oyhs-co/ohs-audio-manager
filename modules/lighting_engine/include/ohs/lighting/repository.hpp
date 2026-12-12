#pragma once

#include <ohs/lighting/fixture.hpp>
#include <ohs/lighting/scene.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

struct sqlite3;

namespace ohs::lighting {

// Persistencia de fixtures y escenas (VS-04.1/04.2) en SQLite. Abre/crea la BD
// con tablas IF NOT EXISTS (independientes del esquema de library_manager).
// No es thread-safe para uso concurrente.
class LightingRepository
{
public:
    explicit LightingRepository(const std::filesystem::path& db_path); // abre/crea + tablas
    ~LightingRepository(); // RAII: cierra sqlite3*

    // Guard RAII de transacción (VS-06.3), mismo patrón que library_manager:
    // BEGIN IMMEDIATE al construir, COMMIT solo con commit() explícito y
    // ROLLBACK en cualquier otra salida (retorno anticipado, excepción, olvido).
    // Una sola transacción a la vez por repositorio (el repo no es thread-safe).
    class Transaction
    {
    public:
        explicit Transaction(LightingRepository& repository);
        ~Transaction();

        Transaction(const Transaction&) = delete;
        Transaction& operator=(const Transaction&) = delete;

        // COMMIT; fallo de SQLite → query_failed (el destructor hará ROLLBACK).
        [[nodiscard]] std::expected<void, LightingError> commit();

    private:
        LightingRepository& repository_;
        bool begun_ = false;
        bool committed_ = false;
    };

    LightingRepository(const LightingRepository&) = delete;
    LightingRepository& operator=(const LightingRepository&) = delete;

    // Fixtures: nombre único; los valores de escena NO se tocan al borrar un
    // fixture (van por dirección, no por fixture).
    [[nodiscard]] std::expected<std::int64_t, LightingError> add_fixture(const Fixture& fixture);
    [[nodiscard]] std::expected<std::vector<Fixture>, LightingError> list_fixtures() const;
    [[nodiscard]] std::expected<void, LightingError> remove_fixture(std::int64_t id);
    // Actualiza por id; nombre duplicado con otro id → duplicate_name.
    [[nodiscard]] std::expected<void, LightingError> update_fixture(const Fixture& fixture);

    // Escenas (VS-04.2): nombre único; borrar la escena borra sus canales (FK cascada).
    [[nodiscard]] std::expected<std::int64_t, LightingError> create_scene(const std::string& name);
    [[nodiscard]] std::expected<void, LightingError> delete_scene(std::int64_t id);
    [[nodiscard]] std::expected<std::vector<Scene>, LightingError> list_scenes() const;
    // Upsert por (scene_id, universe, address); scene inexistente → not_found.
    [[nodiscard]] std::expected<void, LightingError>
    set_scene_channel(std::int64_t scene_id, SceneChannel channel);
    [[nodiscard]] std::expected<void, LightingError> clear_scene_channels(std::int64_t scene_id);

private:
    sqlite3* db_ = nullptr;
};

} // namespace ohs::lighting
