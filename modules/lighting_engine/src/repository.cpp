#include <ohs/lighting/repository.hpp>

#include <sqlite3.h>

#include <string_view>
#include <utility>

namespace ohs::lighting {

namespace {

int open_database(const std::filesystem::path& path, sqlite3** db)
{
#ifdef _WIN32
    return sqlite3_open16(path.c_str(), db); // wchar_t → UTF-16 interno de SQLite
#else
    return sqlite3_open_v2(path.c_str(), db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
#endif
}

// Tablas de iluminación independientes del resto de la BD (sin schema_version).
constexpr const char* kSchema =
    "CREATE TABLE IF NOT EXISTS lighting_fixtures("
    " id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL UNIQUE,"
    " type TEXT NOT NULL, universe INTEGER NOT NULL, address INTEGER NOT NULL,"
    " channel_count INTEGER NOT NULL);"
    "CREATE TABLE IF NOT EXISTS lighting_scenes("
    " id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL UNIQUE);"
    "CREATE TABLE IF NOT EXISTS lighting_scene_channels("
    " scene_id INTEGER NOT NULL REFERENCES lighting_scenes(id) ON DELETE CASCADE,"
    " universe INTEGER NOT NULL, address INTEGER NOT NULL, value INTEGER NOT NULL,"
    " UNIQUE(scene_id, universe, address));";

const char* fixture_type_name(FixtureType type)
{
    return type == FixtureType::rgb ? "rgb" : "dimmer";
}

FixtureType fixture_type_from_db(const char* text)
{
    return text != nullptr && std::string_view{text} == "rgb" ? FixtureType::rgb
                                                              : FixtureType::dimmer;
}

Fixture read_fixture_row(sqlite3_stmt* statement)
{
    Fixture fixture;
    fixture.id = sqlite3_column_int64(statement, 0);
    fixture.name = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
    fixture.type = fixture_type_from_db(reinterpret_cast<const char*>(sqlite3_column_text(statement, 2)));
    fixture.universe = static_cast<std::uint16_t>(sqlite3_column_int(statement, 3));
    fixture.address = static_cast<std::uint16_t>(sqlite3_column_int(statement, 4));
    fixture.channel_count = static_cast<std::uint16_t>(sqlite3_column_int(statement, 5));
    return fixture;
}

} // namespace

LightingRepository::LightingRepository(const std::filesystem::path& db_path)
{
    if (open_database(db_path, &db_) != SQLITE_OK) {
        db_ = nullptr; // el estado se consulta con las operaciones (expected)
        return;
    }
    // Cascada: borrar escena borra sus canales (VS-04.2).
    sqlite3_exec(db_, "PRAGMA foreign_keys=ON", nullptr, nullptr, nullptr);
    if (sqlite3_exec(db_, kSchema, nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

LightingRepository::~LightingRepository()
{
    if (db_ != nullptr) {
        sqlite3_close(db_);
    }
}

LightingRepository::Transaction::Transaction(LightingRepository& repository)
    : repository_{repository}
{
    // IMMEDIATE: toma el bloqueo de escritura de inmediato, no a mitad de la
    // importación; si BEGIN falla, commit() y el destructor no lo intentan.
    if (repository_.db_ != nullptr) {
        begun_ = sqlite3_exec(repository_.db_, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr)
                 == SQLITE_OK;
    }
}

LightingRepository::Transaction::~Transaction()
{
    if (begun_ && !committed_ && repository_.db_ != nullptr) {
        static_cast<void>(sqlite3_exec(repository_.db_, "ROLLBACK", nullptr, nullptr, nullptr));
    }
}

std::expected<void, LightingError> LightingRepository::Transaction::commit()
{
    if (repository_.db_ == nullptr || !begun_ || committed_) {
        return std::unexpected(LightingError::query_failed);
    }
    if (sqlite3_exec(repository_.db_, "COMMIT", nullptr, nullptr, nullptr) != SQLITE_OK) {
        // El COMMIT falló: la transacción sigue viva y el destructor la deshace.
        return std::unexpected(LightingError::query_failed);
    }
    committed_ = true;
    return {};
}

std::expected<std::int64_t, LightingError> LightingRepository::add_fixture(const Fixture& fixture)
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    if (!validate_fixture(fixture).has_value()) {
        return std::unexpected(LightingError::invalid_fixture);
    }
    sqlite3_stmt* exists = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id FROM lighting_fixtures WHERE name = ?", -1, &exists, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_text(exists, 1, fixture.name.c_str(), -1, SQLITE_TRANSIENT);
    const bool duplicate = sqlite3_step(exists) == SQLITE_ROW;
    sqlite3_finalize(exists);
    if (duplicate) {
        return std::unexpected(LightingError::duplicate_name);
    }

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "INSERT INTO lighting_fixtures(name,type,universe,address,channel_count)"
                           " VALUES(?,?,?,?,?)",
                           -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_text(statement, 1, fixture.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, fixture_type_name(fixture.type), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 3, fixture.universe);
    sqlite3_bind_int(statement, 4, fixture.address);
    sqlite3_bind_int(statement, 5, fixture.channel_count);
    const bool inserted = sqlite3_step(statement) == SQLITE_DONE;
    const std::int64_t id = sqlite3_last_insert_rowid(db_);
    sqlite3_finalize(statement);
    if (!inserted) {
        return std::unexpected(LightingError::query_failed);
    }
    return id;
}

std::expected<std::vector<Fixture>, LightingError> LightingRepository::list_fixtures() const
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    std::vector<Fixture> fixtures;
    sqlite3_stmt* statement = nullptr;
    constexpr const char* kSelect =
        "SELECT id,name,type,universe,address,channel_count FROM lighting_fixtures ORDER BY name";
    if (sqlite3_prepare_v2(db_, kSelect, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    while (sqlite3_step(statement) == SQLITE_ROW) {
        fixtures.push_back(read_fixture_row(statement));
    }
    sqlite3_finalize(statement);
    return fixtures;
}

std::expected<void, LightingError> LightingRepository::remove_fixture(std::int64_t id)
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM lighting_fixtures WHERE id = ?", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, id);
    const bool deleted = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!deleted) {
        return std::unexpected(LightingError::not_found);
    }
    return {};
}

std::expected<void, LightingError> LightingRepository::update_fixture(const Fixture& fixture)
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    if (!validate_fixture(fixture).has_value()) {
        return std::unexpected(LightingError::invalid_fixture);
    }
    // Duplicado solo si el nombre lo usa OTRO id.
    sqlite3_stmt* exists = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id FROM lighting_fixtures WHERE name = ? AND id != ?", -1,
                           &exists, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_text(exists, 1, fixture.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(exists, 2, fixture.id);
    const bool duplicate = sqlite3_step(exists) == SQLITE_ROW;
    sqlite3_finalize(exists);
    if (duplicate) {
        return std::unexpected(LightingError::duplicate_name);
    }

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "UPDATE lighting_fixtures"
                           " SET name=?,type=?,universe=?,address=?,channel_count=? WHERE id=?",
                           -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_text(statement, 1, fixture.name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(statement, 2, fixture_type_name(fixture.type), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(statement, 3, fixture.universe);
    sqlite3_bind_int(statement, 4, fixture.address);
    sqlite3_bind_int(statement, 5, fixture.channel_count);
    sqlite3_bind_int64(statement, 6, fixture.id);
    const bool updated = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!updated) {
        return std::unexpected(LightingError::not_found);
    }
    return {};
}

std::expected<std::int64_t, LightingError> LightingRepository::create_scene(const std::string& name)
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    sqlite3_stmt* exists = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id FROM lighting_scenes WHERE name = ?", -1, &exists, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_text(exists, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    const bool duplicate = sqlite3_step(exists) == SQLITE_ROW;
    sqlite3_finalize(exists);
    if (duplicate) {
        return std::unexpected(LightingError::duplicate_name);
    }

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "INSERT INTO lighting_scenes(name) VALUES(?)", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_text(statement, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    const bool inserted = sqlite3_step(statement) == SQLITE_DONE;
    const std::int64_t id = sqlite3_last_insert_rowid(db_);
    sqlite3_finalize(statement);
    if (!inserted) {
        return std::unexpected(LightingError::query_failed);
    }
    return id;
}

std::expected<void, LightingError> LightingRepository::delete_scene(std::int64_t id)
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM lighting_scenes WHERE id = ?", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, id);
    const bool deleted = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!deleted) {
        return std::unexpected(LightingError::not_found);
    }
    return {};
}

std::expected<std::vector<Scene>, LightingError> LightingRepository::list_scenes() const
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    std::vector<Scene> scenes;
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id,name FROM lighting_scenes ORDER BY name", -1, &statement,
                           nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    // Canales ordenados por (universe, address): orden de salida DMX estable.
    sqlite3_stmt* channels = nullptr;
    constexpr const char* kChannels =
        "SELECT universe,address,value FROM lighting_scene_channels"
        " WHERE scene_id = ? ORDER BY universe,address";
    if (sqlite3_prepare_v2(db_, kChannels, -1, &channels, nullptr) != SQLITE_OK) {
        sqlite3_finalize(statement);
        return std::unexpected(LightingError::query_failed);
    }
    while (sqlite3_step(statement) == SQLITE_ROW) {
        Scene scene;
        scene.id = sqlite3_column_int64(statement, 0);
        scene.name = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
        sqlite3_reset(channels);
        sqlite3_bind_int64(channels, 1, scene.id);
        while (sqlite3_step(channels) == SQLITE_ROW) {
            scene.channels.push_back(SceneChannel{
                .universe = static_cast<std::uint16_t>(sqlite3_column_int(channels, 0)),
                .address = static_cast<std::uint16_t>(sqlite3_column_int(channels, 1)),
                .value = static_cast<std::uint8_t>(sqlite3_column_int(channels, 2)),
            });
        }
        scenes.push_back(std::move(scene));
    }
    sqlite3_finalize(channels);
    sqlite3_finalize(statement);
    return scenes;
}

std::expected<void, LightingError>
LightingRepository::set_scene_channel(std::int64_t scene_id, SceneChannel channel)
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    // Comprobación explícita: el upsert sin escena fallaría en la FK sin distinguir not_found.
    sqlite3_stmt* exists = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id FROM lighting_scenes WHERE id = ?", -1, &exists, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_int64(exists, 1, scene_id);
    const bool found = sqlite3_step(exists) == SQLITE_ROW;
    sqlite3_finalize(exists);
    if (!found) {
        return std::unexpected(LightingError::not_found);
    }

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "INSERT INTO lighting_scene_channels(scene_id,universe,address,value)"
                           " VALUES(?,?,?,?)"
                           " ON CONFLICT(scene_id,universe,address) DO UPDATE SET value = excluded.value",
                           -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, scene_id);
    sqlite3_bind_int(statement, 2, channel.universe);
    sqlite3_bind_int(statement, 3, channel.address);
    sqlite3_bind_int(statement, 4, channel.value);
    const bool stored = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!stored) {
        return std::unexpected(LightingError::query_failed);
    }
    return {};
}

std::expected<void, LightingError> LightingRepository::clear_scene_channels(std::int64_t scene_id)
{
    if (db_ == nullptr) {
        return std::unexpected(LightingError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM lighting_scene_channels WHERE scene_id = ?", -1,
                           &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LightingError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, scene_id);
    // Escena vacía: 0 cambios es un resultado válido.
    const bool cleared = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!cleared) {
        return std::unexpected(LightingError::query_failed);
    }
    return {};
}

} // namespace ohs::lighting
