#include <ohs/library/library_manager.hpp>

#include <chrono>
#include <ctime>
#include <sqlite3.h>

namespace ohs::library {

namespace {
constexpr int kCurrentSchemaVersion = 5;

std::string utc_now_iso()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    std::string out(24, '\0');
    const size_t written = std::strftime(out.data(), out.size(), "%Y-%m-%dT%H:%M:%SZ", &utc);
    out.resize(written);
    return out;
}

std::string stem_as_title(const std::filesystem::path& path)
{
#ifdef _WIN32
    const auto stem = path.stem().u8string();
    return std::string(reinterpret_cast<const char*>(stem.c_str()), stem.size());
#else
    return path.stem().string();
#endif
}

int open_database(const std::filesystem::path& path, sqlite3** db)
{
#ifdef _WIN32
    return sqlite3_open16(path.c_str(), db); // wchar_t → UTF-16 interno de SQLite
#else
    return sqlite3_open_v2(path.c_str(), db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
#endif
}

// Transacción RAII mínima: ROLLBACK salvo commit() explícito.
class Transaction
{
public:
    explicit Transaction(sqlite3* db)
        : db_(db)
    {
        sqlite3_exec(db_, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr);
    }

    void commit() noexcept
    {
        sqlite3_exec(db_, "COMMIT", nullptr, nullptr, nullptr);
        committed_ = true;
    }

    ~Transaction()
    {
        if (!committed_) {
            sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        }
    }

private:
    sqlite3* db_;
    bool committed_ = false;
};

LibraryTrack read_track_row(sqlite3_stmt* statement)
{
    LibraryTrack track;
    track.id = sqlite3_column_int64(statement, 0);
    track.path = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
    track.title = reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));
    track.duration_seconds = sqlite3_column_double(statement, 3);
    track.sample_rate = static_cast<std::uint32_t>(sqlite3_column_int(statement, 4));
    track.channels = static_cast<std::uint32_t>(sqlite3_column_int(statement, 5));
    track.added_at = reinterpret_cast<const char*>(sqlite3_column_text(statement, 6));
    return track;
}

} // namespace

LibraryManager::LibraryManager(const std::filesystem::path& db_path)
{
    if (open_database(db_path, &db_) != SQLITE_OK) {
        db_ = nullptr; // el estado se consulta con las operaciones (expected)
        return;
    }
    // Cascadas de claves foráneas (borrar playlist borra sus pistas).
    sqlite3_exec(db_, "PRAGMA foreign_keys=ON", nullptr, nullptr, nullptr);

    // Migraciones encadenadas desde schema_version (§10). v1: tracks. v2: playlists.
    const auto fail = [this] {
        sqlite3_close(db_);
        db_ = nullptr;
    };
    if (sqlite3_exec(db_, "CREATE TABLE IF NOT EXISTS schema_version(version INTEGER NOT NULL)", nullptr,
                     nullptr, nullptr)
        != SQLITE_OK) {
        fail();
        return;
    }
    const auto version = schema_version();
    if (!version.has_value()) {
        fail();
        return;
    }
    if (*version > kCurrentSchemaVersion) {
        fail(); // BD escrita por una versión futura: no hacer downgrade a ciegas
        return;
    }
    if (*version < 1) {
        constexpr const char* kV1 =
            "CREATE TABLE IF NOT EXISTS tracks("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " path TEXT NOT NULL UNIQUE,"
            " title TEXT NOT NULL,"
            " duration_seconds REAL NOT NULL,"
            " sample_rate INTEGER NOT NULL,"
            " channels INTEGER NOT NULL,"
            " added_at TEXT NOT NULL);"
            "INSERT INTO schema_version(version) VALUES(1);";
        if (sqlite3_exec(db_, kV1, nullptr, nullptr, nullptr) != SQLITE_OK) {
            fail();
            return;
        }
    }
    if (*version < 2) {
        // VS-03.3: playlists con pistas ordenadas (sin duplicar pista en la lista).
        constexpr const char* kV2 =
            "CREATE TABLE IF NOT EXISTS playlists("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " name TEXT NOT NULL UNIQUE);"
            "CREATE TABLE IF NOT EXISTS playlist_tracks("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " playlist_id INTEGER NOT NULL REFERENCES playlists(id) ON DELETE CASCADE,"
            " track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
            " position INTEGER NOT NULL,"
            " UNIQUE(playlist_id, track_id));"
            "INSERT INTO schema_version(version) VALUES(2);";
        if (sqlite3_exec(db_, kV2, nullptr, nullptr, nullptr) != SQLITE_OK) {
            fail();
            return;
        }
    }
    if (*version < 3) {
        // VS-03.4: cue points y loops; validación de rango en la aplicación.
        // VS-03.4: cue points y loops; validación de rango en la aplicación.
        constexpr const char* kV3 =
            "CREATE TABLE IF NOT EXISTS cue_points("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
            " position_seconds REAL NOT NULL CHECK(position_seconds >= 0),"
            " name TEXT NOT NULL DEFAULT '');"
            "CREATE TABLE IF NOT EXISTS loops("
            " id INTEGER PRIMARY KEY AUTOINCREMENT,"
            " track_id INTEGER NOT NULL REFERENCES tracks(id) ON DELETE CASCADE,"
            " start_seconds REAL NOT NULL CHECK(start_seconds >= 0),"
            " end_seconds REAL NOT NULL CHECK(end_seconds > start_seconds),"
            " name TEXT NOT NULL DEFAULT '');"
            "INSERT INTO schema_version(version) VALUES(3);";
        if (sqlite3_exec(db_, kV3, nullptr, nullptr, nullptr) != SQLITE_OK) {
            fail();
            return;
        }
    }
    if (*version < 4) {
        // VS-03.5: waveform de vista previa cacheada (pares min/max como floats).
        constexpr const char* kV4 =
            "CREATE TABLE IF NOT EXISTS waveforms("
            " track_id INTEGER PRIMARY KEY REFERENCES tracks(id) ON DELETE CASCADE,"
            " data BLOB NOT NULL);"
            "INSERT INTO schema_version(version) VALUES(4);";
        if (sqlite3_exec(db_, kV4, nullptr, nullptr, nullptr) != SQLITE_OK) {
            fail();
            return;
        }
    }
    if (*version < 5) {
        // VS-03.6: BPM y offset de rejilla; NULL = sin analizar. Editables.
        constexpr const char* kV5 =
            "ALTER TABLE tracks ADD COLUMN bpm REAL;"
            "ALTER TABLE tracks ADD COLUMN beat_first_offset REAL;"
            "INSERT INTO schema_version(version) VALUES(5);";
        if (sqlite3_exec(db_, kV5, nullptr, nullptr, nullptr) != SQLITE_OK) {
            fail();
            return;
        }
    }
}

LibraryManager::~LibraryManager()
{
    if (db_ != nullptr) {
        sqlite3_close(db_);
    }
}

std::expected<int, LibraryError> LibraryManager::schema_version() const
{
    // MAX: cada migración añade una fila de historial; la versión vigente es la mayor.
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT COALESCE(MAX(version), 0) FROM schema_version", -1, &statement,
                           nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    int version = 0;
    if (sqlite3_step(statement) == SQLITE_ROW) {
        version = sqlite3_column_int(statement, 0);
    }
    sqlite3_finalize(statement);
    return version;
}

std::expected<int, LibraryError> LibraryManager::import(const std::vector<std::filesystem::path>& files)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }

    sqlite3_stmt* statement = nullptr;
    constexpr const char* kInsert =
        "INSERT OR IGNORE INTO tracks(path,title,duration_seconds,sample_rate,channels,added_at)"
        " VALUES(?,?,?,?,?,?)";
    if (sqlite3_prepare_v2(db_, kInsert, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }

    int imported = 0;
    const std::string now = utc_now_iso();
    for (const auto& file : files) {
        auto info = ohs::audio::probe_audio_file(file);
        if (!info.has_value()) {
            continue; // archivo ilegible o no soportado: se omite (§14.3)
        }
#ifdef _WIN32
        const auto u8 = file.generic_u8string();
        const std::string path_str(reinterpret_cast<const char*>(u8.c_str()), u8.size());
#else
        const std::string path_str = file.generic_string();
#endif
        sqlite3_reset(statement);
        sqlite3_bind_text(statement, 1, path_str.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(statement, 2, stem_as_title(file).c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_double(statement, 3, info->duration_seconds);
        sqlite3_bind_int(statement, 4, static_cast<int>(info->sample_rate));
        sqlite3_bind_int(statement, 5, static_cast<int>(info->channels));
        sqlite3_bind_text(statement, 6, now.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0) {
            ++imported;
        }
    }
    sqlite3_finalize(statement);
    return imported;
}

std::expected<std::vector<LibraryTrack>, LibraryError> LibraryManager::list() const
{
    return search("");
}

std::expected<std::vector<LibraryTrack>, LibraryError>
LibraryManager::search(const std::string& query) const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    std::vector<LibraryTrack> tracks;
    sqlite3_stmt* statement = nullptr;
    // LIKE en SQLite es case-insensitive solo para ASCII (límite documentado).
    // Los comodines del usuario se escapan para que busquen literalmente.
    constexpr const char* kSelect =
        "SELECT id,path,title,duration_seconds,sample_rate,channels,added_at FROM tracks"
        " WHERE title LIKE ? ESCAPE '\\' ORDER BY title";
    if (sqlite3_prepare_v2(db_, kSelect, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    std::string pattern = "%";
    for (const char character : query) {
        if (character == '%' || character == '_' || character == '\\') {
            pattern.push_back('\\');
        }
        pattern.push_back(character);
    }
    pattern.push_back('%');
    sqlite3_bind_text(statement, 1, pattern.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        tracks.push_back(read_track_row(statement));
    }
    sqlite3_finalize(statement);
    return tracks;
}

std::expected<std::int64_t, LibraryError> LibraryManager::create_playlist(const std::string& name)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* exists = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id FROM playlists WHERE name = ?", -1, &exists, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_text(exists, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    const bool duplicate = sqlite3_step(exists) == SQLITE_ROW;
    sqlite3_finalize(exists);
    if (duplicate) {
        return std::unexpected(LibraryError::duplicate_name);
    }

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "INSERT INTO playlists(name) VALUES(?)", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_text(statement, 1, name.c_str(), -1, SQLITE_TRANSIENT);
    const bool inserted = sqlite3_step(statement) == SQLITE_DONE;
    const std::int64_t id = sqlite3_last_insert_rowid(db_);
    sqlite3_finalize(statement);
    if (!inserted) {
        return std::unexpected(LibraryError::query_failed);
    }
    return id;
}

std::expected<void, LibraryError> LibraryManager::rename_playlist(std::int64_t playlist_id,
                                                                  const std::string& new_name)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* exists = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id FROM playlists WHERE name = ? AND id != ?", -1, &exists,
                           nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_text(exists, 1, new_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(exists, 2, playlist_id);
    const bool duplicate = sqlite3_step(exists) == SQLITE_ROW;
    sqlite3_finalize(exists);
    if (duplicate) {
        return std::unexpected(LibraryError::duplicate_name);
    }

    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "UPDATE playlists SET name = ? WHERE id = ?", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_text(statement, 1, new_name.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(statement, 2, playlist_id);
    const bool updated = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!updated) {
        return std::unexpected(LibraryError::not_found);
    }
    return {};
}

std::expected<void, LibraryError> LibraryManager::delete_playlist(std::int64_t playlist_id)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM playlists WHERE id = ?", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, playlist_id);
    const bool deleted = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!deleted) {
        return std::unexpected(LibraryError::not_found);
    }
    return {};
}

std::expected<std::vector<Playlist>, LibraryError> LibraryManager::list_playlists() const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    std::vector<Playlist> playlists;
    sqlite3_stmt* statement = nullptr;
    constexpr const char* kSelect =
        "SELECT p.id, p.name, COUNT(pt.id) FROM playlists p"
        " LEFT JOIN playlist_tracks pt ON pt.playlist_id = p.id"
        " GROUP BY p.id, p.name ORDER BY p.name";
    if (sqlite3_prepare_v2(db_, kSelect, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    while (sqlite3_step(statement) == SQLITE_ROW) {
        playlists.push_back(Playlist{
            .id = sqlite3_column_int64(statement, 0),
            .name = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1)),
            .track_count = sqlite3_column_int(statement, 2),
        });
    }
    sqlite3_finalize(statement);
    return playlists;
}

std::expected<void, LibraryError>
LibraryManager::add_track_to_playlist(std::int64_t playlist_id, std::int64_t track_id)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    // La pista no puede repetirse en la playlist (UNIQUE playlist_id+track_id).
    sqlite3_stmt* statement = nullptr;
    constexpr const char* kInsert =
        "INSERT INTO playlist_tracks(playlist_id, track_id, position)"
        " SELECT ?, ?, COALESCE(MAX(position) + 1, 0) FROM playlist_tracks WHERE playlist_id = ?";
    if (sqlite3_prepare_v2(db_, kInsert, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, playlist_id);
    sqlite3_bind_int64(statement, 2, track_id);
    sqlite3_bind_int64(statement, 3, playlist_id);
    const bool inserted = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!inserted) {
        return std::unexpected(LibraryError::duplicate_track); // duplicada o FK inexistente
    }
    return {};
}

std::expected<void, LibraryError>
LibraryManager::remove_track_from_playlist(std::int64_t playlist_id, std::int64_t track_id)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    // Borrar y renumerar en una transacción (sin huecos de posición).
    Transaction transaction(db_);
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM playlist_tracks WHERE playlist_id = ? AND track_id = ?",
                           -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, playlist_id);
    sqlite3_bind_int64(statement, 2, track_id);
    const bool deleted = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!deleted) {
        return std::unexpected(LibraryError::not_found);
    }
    // Renumerar por rowid: 0..n-1, sin huecos.
    sqlite3_stmt* renumber = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "UPDATE playlist_tracks SET position = (SELECT COUNT(*) FROM playlist_tracks pt2"
                           " WHERE pt2.playlist_id = playlist_tracks.playlist_id"
                           " AND pt2.rowid < playlist_tracks.rowid) WHERE playlist_id = ?",
                           -1, &renumber, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(renumber, 1, playlist_id);
    const bool renumbered = sqlite3_step(renumber) == SQLITE_DONE;
    sqlite3_finalize(renumber);
    if (!renumbered) {
        return std::unexpected(LibraryError::query_failed);
    }
    transaction.commit();
    return {};
}

std::expected<void, LibraryError> LibraryManager::move_track(std::int64_t playlist_id,
                                                             std::int64_t track_id, int delta)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    // Reordenar = intercambiar posiciones con el vecino; fuera de rango es no-op.
    Transaction transaction(db_);
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "SELECT position FROM playlist_tracks WHERE playlist_id = ? AND track_id = ?",
                           -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, playlist_id);
    sqlite3_bind_int64(statement, 2, track_id);
    int position = -1;
    if (sqlite3_step(statement) == SQLITE_ROW) {
        position = sqlite3_column_int(statement, 0);
    }
    sqlite3_finalize(statement);
    if (position < 0) {
        return std::unexpected(LibraryError::not_found);
    }

    int max_position = 0;
    sqlite3_stmt* max_statement = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "SELECT COALESCE(MAX(position), -1) FROM playlist_tracks WHERE playlist_id = ?",
                           -1, &max_statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(max_statement, 1, playlist_id);
    if (sqlite3_step(max_statement) == SQLITE_ROW) {
        max_position = sqlite3_column_int(max_statement, 0);
    }
    sqlite3_finalize(max_statement);

    const int target = position + delta;
    if (target < 0 || target > max_position || target == position) {
        transaction.commit();
        return {}; // fuera de rango: no-op documentado
    }

    // Intercambio con posición temporal negativa para no chocar con el vecino.
    sqlite3_stmt* swap = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "UPDATE playlist_tracks SET position = ? WHERE playlist_id = ? AND position = ?",
                           -1, &swap, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int(swap, 1, -1);
    sqlite3_bind_int64(swap, 2, playlist_id);
    sqlite3_bind_int(swap, 3, position);
    sqlite3_step(swap);
    sqlite3_reset(swap);
    sqlite3_bind_int(swap, 1, position);
    sqlite3_bind_int64(swap, 2, playlist_id);
    sqlite3_bind_int(swap, 3, target);
    sqlite3_step(swap);
    sqlite3_reset(swap);
    sqlite3_bind_int(swap, 1, target);
    sqlite3_bind_int64(swap, 2, playlist_id);
    sqlite3_bind_int(swap, 3, -1);
    sqlite3_step(swap);
    sqlite3_finalize(swap);
    transaction.commit();
    return {};
}

std::expected<std::vector<LibraryTrack>, LibraryError>
LibraryManager::playlist_tracks(std::int64_t playlist_id) const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    std::vector<LibraryTrack> tracks;
    sqlite3_stmt* statement = nullptr;
    constexpr const char* kSelect =
        "SELECT t.id,t.path,t.title,t.duration_seconds,t.sample_rate,t.channels,t.added_at"
        " FROM playlist_tracks pt JOIN tracks t ON t.id = pt.track_id"
        " WHERE pt.playlist_id = ? ORDER BY pt.position";
    if (sqlite3_prepare_v2(db_, kSelect, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, playlist_id);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        tracks.push_back(read_track_row(statement));
    }
    sqlite3_finalize(statement);
    return tracks;
}

std::expected<double, LibraryError> LibraryManager::track_duration(std::int64_t track_id) const
{
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT duration_seconds FROM tracks WHERE id = ?", -1, &statement,
                           nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    double duration = -1.0;
    if (sqlite3_step(statement) == SQLITE_ROW) {
        duration = sqlite3_column_double(statement, 0);
    }
    sqlite3_finalize(statement);
    if (duration < 0.0) {
        return std::unexpected(LibraryError::not_found);
    }
    return duration;
}

std::expected<void, LibraryError>
LibraryManager::add_cue_point(std::int64_t track_id, double position_seconds, const std::string& name)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    const auto duration = track_duration(track_id);
    if (!duration.has_value()) {
        return std::unexpected(duration.error());
    }
    // Validación (VS-03.4): el cue debe caer dentro de la pista.
    if (position_seconds < 0.0 || position_seconds > *duration) {
        return std::unexpected(LibraryError::out_of_range);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "INSERT INTO cue_points(track_id,position_seconds,name) VALUES(?,?,?)",
                           -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    sqlite3_bind_double(statement, 2, position_seconds);
    sqlite3_bind_text(statement, 3, name.c_str(), -1, SQLITE_TRANSIENT);
    const bool inserted = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!inserted) {
        return std::unexpected(LibraryError::query_failed);
    }
    return {};
}

std::expected<void, LibraryError> LibraryManager::remove_cue_point(std::int64_t cue_id)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM cue_points WHERE id = ?", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, cue_id);
    const bool deleted = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!deleted) {
        return std::unexpected(LibraryError::not_found);
    }
    return {};
}

std::expected<std::vector<CuePoint>, LibraryError> LibraryManager::cue_points(std::int64_t track_id) const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    std::vector<CuePoint> cues;
    sqlite3_stmt* statement = nullptr;
    constexpr const char* kSelect =
        "SELECT id,track_id,position_seconds,name FROM cue_points"
        " WHERE track_id = ? ORDER BY position_seconds";
    if (sqlite3_prepare_v2(db_, kSelect, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        cues.push_back(CuePoint{
            .id = sqlite3_column_int64(statement, 0),
            .track_id = sqlite3_column_int64(statement, 1),
            .position_seconds = sqlite3_column_double(statement, 2),
            .name = reinterpret_cast<const char*>(sqlite3_column_text(statement, 3)),
        });
    }
    sqlite3_finalize(statement);
    return cues;
}

std::expected<void, LibraryError>
LibraryManager::add_loop(std::int64_t track_id, double start_seconds, double end_seconds,
                         const std::string& name)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    if (end_seconds <= start_seconds) {
        return std::unexpected(LibraryError::invalid_range);
    }
    const auto duration = track_duration(track_id);
    if (!duration.has_value()) {
        return std::unexpected(duration.error());
    }
    if (start_seconds < 0.0 || end_seconds > *duration) {
        return std::unexpected(LibraryError::out_of_range);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_,
                           "INSERT INTO loops(track_id,start_seconds,end_seconds,name) VALUES(?,?,?,?)",
                           -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    sqlite3_bind_double(statement, 2, start_seconds);
    sqlite3_bind_double(statement, 3, end_seconds);
    sqlite3_bind_text(statement, 4, name.c_str(), -1, SQLITE_TRANSIENT);
    const bool inserted = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!inserted) {
        return std::unexpected(LibraryError::query_failed);
    }
    return {};
}

std::expected<void, LibraryError> LibraryManager::remove_loop(std::int64_t loop_id)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "DELETE FROM loops WHERE id = ?", -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, loop_id);
    const bool deleted = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!deleted) {
        return std::unexpected(LibraryError::not_found);
    }
    return {};
}

std::expected<std::vector<Loop>, LibraryError> LibraryManager::loops(std::int64_t track_id) const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    std::vector<Loop> loops;
    sqlite3_stmt* statement = nullptr;
    constexpr const char* kSelect =
        "SELECT id,track_id,start_seconds,end_seconds,name FROM loops"
        " WHERE track_id = ? ORDER BY start_seconds";
    if (sqlite3_prepare_v2(db_, kSelect, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    while (sqlite3_step(statement) == SQLITE_ROW) {
        loops.push_back(Loop{
            .id = sqlite3_column_int64(statement, 0),
            .track_id = sqlite3_column_int64(statement, 1),
            .start_seconds = sqlite3_column_double(statement, 2),
            .end_seconds = sqlite3_column_double(statement, 3),
            .name = reinterpret_cast<const char*>(sqlite3_column_text(statement, 4)),
        });
    }
    sqlite3_finalize(statement);
    return loops;
}

std::expected<std::int64_t, LibraryError>
LibraryManager::track_id_by_path(const std::filesystem::path& path) const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
#ifdef _WIN32
    const auto u8 = path.generic_u8string();
    const std::string path_str(reinterpret_cast<const char*>(u8.c_str()), u8.size());
#else
    const std::string path_str = path.generic_string();
#endif
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT id FROM tracks WHERE path = ?", -1, &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_text(statement, 1, path_str.c_str(), -1, SQLITE_TRANSIENT);
    std::int64_t id = -1;
    if (sqlite3_step(statement) == SQLITE_ROW) {
        id = sqlite3_column_int64(statement, 0);
    }
    sqlite3_finalize(statement);
    if (id < 0) {
        return std::unexpected(LibraryError::not_found);
    }
    return id;
}

std::expected<std::optional<std::vector<float>>, LibraryError>
LibraryManager::waveform(std::int64_t track_id) const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT data FROM waveforms WHERE track_id = ?", -1, &statement,
                           nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    std::optional<std::vector<float>> buckets;
    if (sqlite3_step(statement) == SQLITE_ROW) {
        const auto* data = static_cast<const float*>(sqlite3_column_blob(statement, 0));
        const size_t bytes = static_cast<size_t>(sqlite3_column_bytes(statement, 0));
        buckets = std::vector<float>(reinterpret_cast<const float*>(data),
                                     reinterpret_cast<const float*>(data) + bytes / sizeof(float));
    }
    sqlite3_finalize(statement);
    return buckets;
}

std::expected<void, LibraryError>
LibraryManager::store_waveform(std::int64_t track_id, const std::vector<float>& buckets)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    if (buckets.empty()) {
        return {}; // nada que cachear
    }
    // Upsert: recalcular sobrescribe la caché anterior.
    sqlite3_stmt* statement = nullptr;
    constexpr const char* kUpsert =
        "INSERT INTO waveforms(track_id,data) VALUES(?,?)"
        " ON CONFLICT(track_id) DO UPDATE SET data = excluded.data";
    if (sqlite3_prepare_v2(db_, kUpsert, -1, &statement, nullptr) != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    sqlite3_bind_blob(statement, 2, buckets.data(), static_cast<int>(buckets.size() * sizeof(float)),
                      SQLITE_TRANSIENT);
    const bool stored = sqlite3_step(statement) == SQLITE_DONE;
    sqlite3_finalize(statement);
    if (!stored) {
        return std::unexpected(LibraryError::query_failed);
    }
    return {};
}

std::expected<std::optional<LibraryManager::TrackBpm>, LibraryError>
LibraryManager::bpm_info(std::int64_t track_id) const
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT bpm, beat_first_offset FROM tracks WHERE id = ?", -1,
                           &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    sqlite3_bind_int64(statement, 1, track_id);
    std::optional<TrackBpm> info;
    if (sqlite3_step(statement) == SQLITE_ROW) {
        const bool has_bpm = sqlite3_column_type(statement, 0) != SQLITE_NULL;
        if (has_bpm) {
            info = TrackBpm{
                .bpm = sqlite3_column_double(statement, 0),
                .first_beat_offset = sqlite3_column_type(statement, 1) != SQLITE_NULL
                                        ? sqlite3_column_double(statement, 1)
                                        : 0.0,
            };
        }
    }
    sqlite3_finalize(statement);
    return info;
}

std::expected<void, LibraryError> LibraryManager::store_bpm(std::int64_t track_id, const TrackBpm& info)
{
    if (db_ == nullptr) {
        return std::unexpected(LibraryError::cannot_open);
    }
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "UPDATE tracks SET bpm = ?, beat_first_offset = ? WHERE id = ?", -1,
                           &statement, nullptr)
        != SQLITE_OK) {
        return std::unexpected(LibraryError::query_failed);
    }
    if (info.bpm > 0.0) {
        sqlite3_bind_double(statement, 1, info.bpm);
        sqlite3_bind_double(statement, 2, info.first_beat_offset);
    } else {
        // BPM no positivo = "sin analizar".
        sqlite3_bind_null(statement, 1);
        sqlite3_bind_null(statement, 2);
    }
    sqlite3_bind_int64(statement, 3, track_id);
    const bool updated = sqlite3_step(statement) == SQLITE_DONE && sqlite3_changes(db_) > 0;
    sqlite3_finalize(statement);
    if (!updated) {
        return std::unexpected(LibraryError::not_found);
    }
    return {};
}

} // namespace ohs::library
