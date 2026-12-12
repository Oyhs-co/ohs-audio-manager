#pragma once

#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace ohs::event {

enum class EventError
{
    cannot_write,
    cannot_read,
    duplicate_name,
    not_found,
    invalid_format,
};

// Ítem del checklist operativo (VS-05.3): preparación y validación del evento.
struct ChecklistItem
{
    std::string text;
    bool done{false};
};

// Entrada del inventario de equipo disponible (VS-05.2): snapshot informativo
// de lo que habrá en el evento (dispositivos de audio, MIDI, fixtures...).
struct EquipmentEntry
{
    std::string kind; // "audio" | "midi-in" | "midi-out" | "fixture"
    std::string name;
};

// Perfil de evento (VS-05.1): configuración/preset de un evento.
struct EventProfile
{
    std::string name;                      // único entre eventos
    std::string date;                      // libre (ISO o texto)
    std::vector<EquipmentEntry> equipment; // VS-05.2
    std::vector<ChecklistItem> checklist;  // VS-05.3
};

// Un JSON por evento (<name>.json) en la carpeta indicada. Carga con
// validación estricta; errores como expected, sin excepciones hacia fuera.
class EventManager
{
public:
    // Carpeta donde vive un JSON por evento (<name>.json). Crea el dir si no existe.
    explicit EventManager(const std::filesystem::path& events_dir);

    // Duplicado → duplicate_name; nombre vacío o con caracteres de ruta → invalid_format.
    [[nodiscard]] std::expected<void, EventError> create(const std::string& name);

    // Nombres de eventos, ordenados.
    [[nodiscard]] std::expected<std::vector<std::string>, EventError> list() const;

    // Evento inexistente → not_found; JSON inválido → invalid_format.
    [[nodiscard]] std::expected<EventProfile, EventError> load(const std::string& name) const;

    // Guarda <name>.json (sobrescribe). Nombre vacío o con caracteres de ruta → invalid_format.
    [[nodiscard]] std::expected<void, EventError> save(const EventProfile& profile);

    // Evento inexistente → not_found.
    [[nodiscard]] std::expected<void, EventError> remove(const std::string& name);

    // VS-05.3: validación operativa — true si todos los ítems del checklist están done.
    [[nodiscard]] static bool checklist_complete(const EventProfile& profile);

private:
    std::filesystem::path dir_;
};

} // namespace ohs::event
