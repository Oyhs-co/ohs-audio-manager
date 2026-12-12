#include <ohs/event/event_manager.hpp>

#include <nlohmann/json.hpp>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace ohs::event {
namespace {

// El nombre es nombre de archivo (<name>.json): sin vacíos ni caracteres de ruta.
bool name_is_valid(const std::string& name)
{
    static constexpr std::string_view kForbidden = R"(/\:*?"<>|)";
    return !name.empty() && name.find_first_of(kForbidden) == std::string_view::npos;
}

std::filesystem::path file_path(const std::filesystem::path& dir, const std::string& name)
{
    return dir / (name + ".json");
}

nlohmann::json profile_to_json(const EventProfile& profile)
{
    nlohmann::json json;
    json["name"] = profile.name;
    json["date"] = profile.date;
    json["equipment"] = nlohmann::json::array();
    for (const auto& entry : profile.equipment) {
        json["equipment"].push_back(nlohmann::json{{"kind", entry.kind}, {"name", entry.name}});
    }
    json["checklist"] = nlohmann::json::array();
    for (const auto& item : profile.checklist) {
        json["checklist"].push_back(nlohmann::json{{"text", item.text}, {"done", item.done}});
    }
    return json;
}

std::expected<EventProfile, EventError> profile_from_json(const nlohmann::json& json)
{
    // Validación estricta: objeto raíz con exactamente las 4 claves del formato.
    if (!json.is_object() || json.size() != 4 || !json.contains("name") || !json.contains("date")
        || !json.contains("equipment") || !json.contains("checklist") || !json["name"].is_string()
        || !json["date"].is_string() || !json["equipment"].is_array()
        || !json["checklist"].is_array()) {
        return std::unexpected(EventError::invalid_format);
    }

    EventProfile profile;
    profile.name = json["name"];
    profile.date = json["date"];
    if (profile.name.empty()) {
        return std::unexpected(EventError::invalid_format);
    }

    for (const auto& entry : json["equipment"]) {
        if (!entry.is_object() || entry.size() != 2 || !entry.contains("kind")
            || !entry.contains("name") || !entry["kind"].is_string()
            || !entry["name"].is_string()) {
            return std::unexpected(EventError::invalid_format);
        }
        profile.equipment.push_back(EquipmentEntry{entry["kind"], entry["name"]});
    }

    for (const auto& item : json["checklist"]) {
        if (!item.is_object() || item.size() != 2 || !item.contains("text")
            || !item.contains("done") || !item["text"].is_string()
            || !item["done"].is_boolean()) {
            return std::unexpected(EventError::invalid_format);
        }
        profile.checklist.push_back(ChecklistItem{item["text"], item["done"]});
    }
    return profile;
}

std::expected<void, EventError> write_profile(const std::filesystem::path& path,
                                              const EventProfile& profile)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return std::unexpected(EventError::cannot_write);
    }
    file << profile_to_json(profile).dump(2) << '\n';
    if (!file) {
        return std::unexpected(EventError::cannot_write);
    }
    return {};
}

} // namespace

EventManager::EventManager(const std::filesystem::path& events_dir)
    : dir_(events_dir)
{
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec); // si falla, las operaciones lo reportan
}

std::expected<void, EventError> EventManager::create(const std::string& name)
{
    if (!name_is_valid(name)) {
        return std::unexpected(EventError::invalid_format);
    }
    const auto path = file_path(dir_, name);
    std::error_code ec;
    if (std::filesystem::exists(path, ec) || ec) {
        return std::unexpected(EventError::duplicate_name);
    }
    return write_profile(path, EventProfile{name, {}, {}, {}});
}

std::expected<std::vector<std::string>, EventError> EventManager::list() const
{
    std::error_code ec;
    const std::filesystem::directory_iterator it(dir_, ec);
    if (ec) {
        return std::unexpected(EventError::cannot_read);
    }
    std::vector<std::string> names;
    for (const auto& entry : it) {
        std::error_code file_ec;
        if (!entry.is_regular_file(file_ec) || file_ec) {
            continue;
        }
        const std::string stem = entry.path().stem().string();
        if (name_is_valid(stem)) { // coherente con create/load: solo nombres válidos
            names.push_back(stem);
        }
    }
    std::ranges::sort(names);
    return names;
}

std::expected<EventProfile, EventError> EventManager::load(const std::string& name) const
{
    // Un nombre imposible de crear no corresponde a ningún evento guardado.
    if (!name_is_valid(name)) {
        return std::unexpected(EventError::not_found);
    }
    const auto path = file_path(dir_, name);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        return std::unexpected(EventError::not_found);
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::unexpected(EventError::cannot_read);
    }
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(file);
    } catch (const nlohmann::json::exception&) {
        return std::unexpected(EventError::invalid_format);
    }
    return profile_from_json(json);
}

std::expected<void, EventError> EventManager::save(const EventProfile& profile)
{
    if (!name_is_valid(profile.name)) {
        return std::unexpected(EventError::invalid_format);
    }
    return write_profile(file_path(dir_, profile.name), profile);
}

std::expected<void, EventError> EventManager::remove(const std::string& name)
{
    if (!name_is_valid(name)) {
        return std::unexpected(EventError::not_found);
    }
    const auto path = file_path(dir_, name);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || ec) {
        return std::unexpected(EventError::not_found);
    }
    std::filesystem::remove(path, ec);
    if (ec) {
        return std::unexpected(EventError::cannot_write);
    }
    return {};
}

bool EventManager::checklist_complete(const EventProfile& profile)
{
    return std::ranges::all_of(profile.checklist,
                               [](const ChecklistItem& item) { return item.done; });
}

} // namespace ohs::event
