#include <ohs/library/library_manager.hpp>

#include <chrono>
#include <ctime>
#include <sqlite3.h>

namespace ohs::library {

namespace {
constexpr int kCurrentSchemaVersion = 1;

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
    std::filesystem::path stem = path.stem();
    return std::string(reinterpret_cast<const char*>(stem.u8string().c_str()),
                       stem.u8string().size());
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

} // namespace

LibraryManager::LibraryManager(const std::filesystem::path& db_path)
{
    if (open_database(db_path, &db_) != SQLITE_OK) {
        db_ = nullptr; // el estado se consulta con las operaciones (expected)
        return;
    }

    // Migraciones encadenadas desde schema_version (§10): v1 crea el esquema inicial.
    const auto fail = [this] {
        sqlite3_close(db_);
        db_ = nullptr;
    };
    if (sqlite3_exec(db_, "CREATE TABLE IF NOT EXISTS schema_version(version INTEGER NOT NULL)", nullptr,
                     nullptr, nullptr)
        != SQLITE_OK) {
        return;
    }
    const auto version = schema_version();
    if (!version.has_value()) {
        return;
    }
    if (*version > kCurrentSchemaVersion) {
        return; // BD escrita por una versión futura: no hacer downgrade a ciegas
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
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db_, "SELECT version FROM schema_version", -1, &statement, nullptr) != SQLITE_OK) {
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
        LibraryTrack track;
        track.id = sqlite3_column_int64(statement, 0);
        track.path = reinterpret_cast<const char*>(sqlite3_column_text(statement, 1));
        track.title = reinterpret_cast<const char*>(sqlite3_column_text(statement, 2));
        track.duration_seconds = sqlite3_column_double(statement, 3);
        track.sample_rate = static_cast<std::uint32_t>(sqlite3_column_int(statement, 4));
        track.channels = static_cast<std::uint32_t>(sqlite3_column_int(statement, 5));
        track.added_at = reinterpret_cast<const char*>(sqlite3_column_text(statement, 6));
        tracks.push_back(std::move(track));
    }
    sqlite3_finalize(statement);
    return tracks;
}

// Migraciones: definidas en el .cpp para mantener juntas la lógica de esquema.
// v1: tabla tracks. Futuras versiones añaden pasos encadenados.

} // namespace ohs::library
