#pragma once

#include <ohs/audio/wav_loader.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

struct sqlite3;

namespace ohs::library {

enum class LibraryError
{
    cannot_open,
    query_failed,
    duplicate_name,
    duplicate_track,
    not_found,
    out_of_range,
    invalid_range,
};

// Pista de la biblioteca (VS-03.1): metadatos iniciales; los archivos siguen en
// el filesystem, la BD solo guarda referencias y metadatos (§10).
struct LibraryTrack
{
    std::int64_t id{0};
    std::string path; // ruta del archivo (clave única)
    std::string title;
    double duration_seconds{0.0};
    std::uint32_t sample_rate{0};
    std::uint32_t channels{0};
    std::string added_at; // ISO-8601 UTC
};

// Cue point (VS-03.4): marcador de posición dentro de una pista.
struct CuePoint
{
    std::int64_t id{0};
    std::int64_t track_id{0};
    double position_seconds{0.0};
    std::string name;
};

// Loop (VS-03.4): tramo [inicio, fin) dentro de una pista.
struct Loop
{
    std::int64_t id{0};
    std::int64_t track_id{0};
    double start_seconds{0.0};
    double end_seconds{0.0};
    std::string name;
};

// Playlist (VS-03.3): nombre único y pistas ordenadas (sin duplicar pista).
struct Playlist
{
    std::int64_t id{0};
    std::string name;
    int track_count{0};
};

// Biblioteca persistente en SQLite (VS-03.1/03.3). Abre/crea la BD con
// migraciones encadenadas (schema_version). No es thread-safe para uso
// concurrente: import en worker, listas en UI, nunca solapados (§10).
class LibraryManager
{
public:
    explicit LibraryManager(const std::filesystem::path& db_path); // abre/crea + migraciones
    ~LibraryManager();

    LibraryManager(const LibraryManager&) = delete;
    LibraryManager& operator=(const LibraryManager&) = delete;

    // Importa archivos con metadatos vía probe (sin decodificar). Los duplicados
    // (misma ruta) se omiten. Devuelve el número de pistas añadidas.
    [[nodiscard]] std::expected<int, LibraryError>
    import(const std::vector<std::filesystem::path>& files);

    // Listado completo ordenado por título.
    [[nodiscard]] std::expected<std::vector<LibraryTrack>, LibraryError> list() const;

    // Búsqueda por subcadena del título, insensible a mayúsculas (VS-03.2).
    // Los comodines LIKE del usuario (% _) se escapan. Consulta vacía = todo.
    [[nodiscard]] std::expected<std::vector<LibraryTrack>, LibraryError>
    search(const std::string& query) const;

    // Playlists (VS-03.3): CRUD + orden de pistas.
    [[nodiscard]] std::expected<std::int64_t, LibraryError> create_playlist(const std::string& name);
    [[nodiscard]] std::expected<void, LibraryError> rename_playlist(std::int64_t playlist_id,
                                                                    const std::string& new_name);
    [[nodiscard]] std::expected<void, LibraryError> delete_playlist(std::int64_t playlist_id);
    [[nodiscard]] std::expected<std::vector<Playlist>, LibraryError> list_playlists() const;

    // Añade la pista al final; la misma pista no puede repetirse en la playlist.
    [[nodiscard]] std::expected<void, LibraryError>
    add_track_to_playlist(std::int64_t playlist_id, std::int64_t track_id);
    [[nodiscard]] std::expected<void, LibraryError>
    remove_track_from_playlist(std::int64_t playlist_id, std::int64_t track_id);
    // Mueve la pista `delta` posiciones (±1); fuera de rango es no-op.
    [[nodiscard]] std::expected<void, LibraryError>
    move_track(std::int64_t playlist_id, std::int64_t track_id, int delta);
    [[nodiscard]] std::expected<std::vector<LibraryTrack>, LibraryError>
    playlist_tracks(std::int64_t playlist_id) const;

    // Cue points y loops (VS-03.4): validados contra la duración de la pista.
    [[nodiscard]] std::expected<void, LibraryError>
    add_cue_point(std::int64_t track_id, double position_seconds, const std::string& name);
    [[nodiscard]] std::expected<void, LibraryError> remove_cue_point(std::int64_t cue_id);
    [[nodiscard]] std::expected<std::vector<CuePoint>, LibraryError>
    cue_points(std::int64_t track_id) const;

    [[nodiscard]] std::expected<void, LibraryError>
    add_loop(std::int64_t track_id, double start_seconds, double end_seconds, const std::string& name);
    [[nodiscard]] std::expected<void, LibraryError> remove_loop(std::int64_t loop_id);
    [[nodiscard]] std::expected<std::vector<Loop>, LibraryError> loops(std::int64_t track_id) const;

    // Localiza una pista de la biblioteca por su ruta (para vincular decks).
    [[nodiscard]] std::expected<std::int64_t, LibraryError>
    track_id_by_path(const std::filesystem::path& path) const;

    // Waveform cacheada (VS-03.5): pares [min,max] por cubo como blob de floats.
    // nullopt = aún no calculada. `buckets` vacío o corrupto no se almacena.
    [[nodiscard]] std::expected<std::optional<std::vector<float>>, LibraryError>
    waveform(std::int64_t track_id) const;
    [[nodiscard]] std::expected<void, LibraryError>
    store_waveform(std::int64_t track_id, const std::vector<float>& buckets);

    // BPM y offset de rejilla (VS-03.6): nullopt = sin analizar. Editable por el usuario.
    struct TrackBpm
    {
        double bpm{0.0};
        double first_beat_offset{0.0};
    };
    [[nodiscard]] std::expected<std::optional<TrackBpm>, LibraryError>
    bpm_info(std::int64_t track_id) const;
    [[nodiscard]] std::expected<void, LibraryError> store_bpm(std::int64_t track_id, const TrackBpm& info);

private:
    [[nodiscard]] std::expected<int, LibraryError> schema_version() const;
    [[nodiscard]] std::expected<double, LibraryError> track_duration(std::int64_t track_id) const;

    sqlite3* db_ = nullptr;
};

} // namespace ohs::library
