#pragma once

#include <ohs/audio/wav_loader.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

struct sqlite3;

namespace ohs::library {

enum class LibraryError
{
    cannot_open,
    query_failed,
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

// Biblioteca persistente en SQLite (VS-03.1). Abre/crea la BD con migraciones
// (schema_version). No es thread-safe para uso concurrente del mismo hilo de
// trabajo: import en worker, list en UI, nunca solapados (§10).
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

private:
    [[nodiscard]] std::expected<int, LibraryError> schema_version() const;

    sqlite3* db_ = nullptr;
};

} // namespace ohs::library
