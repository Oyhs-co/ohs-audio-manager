#include <ohs/lighting/profile.hpp>

#include <ohs/lighting/fixture.hpp>
#include <ohs/lighting/scene.hpp>

#include <nlohmann/json.hpp>

#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace ohs::lighting {
namespace {

using json = nlohmann::json;

constexpr int kProfileVersion = 1;
constexpr std::string_view kImportSuffix = " (importado)";

std::string type_to_string(FixtureType type)
{
    return type == FixtureType::rgb ? "rgb" : "dimmer";
}

std::expected<FixtureType, ProfileError> type_from_string(const std::string& text)
{
    if (text == "dimmer")
        return FixtureType::dimmer;
    if (text == "rgb")
        return FixtureType::rgb;
    return std::unexpected(ProfileError::invalid_format);
}

json fixture_to_json(const Fixture& fixture)
{
    return {
        {"name", fixture.name},
        {"type", type_to_string(fixture.type)},
        {"universe", fixture.universe},
        {"address", fixture.address},
        {"channel_count", fixture.channel_count},
    };
}

json scene_to_json(const Scene& scene)
{
    json channels = json::array();
    for (const auto& channel : scene.channels) {
        channels.push_back({
            {"universe", channel.universe},
            {"address", channel.address},
            {"value", channel.value},
        });
    }
    return {{"name", scene.name}, {"channels", std::move(channels)}};
}

// Lectura entera estricta: entero no negativo en [min, max]. nlohmann acepta
// cualquier número en get<> (un negativo haría wrap al convertir), así que se
// comprueba is_number_unsigned y el rango antes de estrechar a uint16.
bool read_u16(const json& node, std::uint64_t min, std::uint64_t max, std::uint16_t& out)
{
    if (!node.is_number_unsigned())
        return false;
    const auto value = node.get<std::uint64_t>();
    if (value < min || value > max)
        return false;
    out = static_cast<std::uint16_t>(value);
    return true;
}

std::expected<Fixture, ProfileError> parse_fixture(const json& node)
{
    if (!node.is_object() || !node.contains("name") || !node.contains("type")
        || !node.contains("universe") || !node.contains("address")
        || !node.contains("channel_count"))
        return std::unexpected(ProfileError::invalid_format);

    Fixture fixture;
    if (!node["name"].is_string() || !node["type"].is_string())
        return std::unexpected(ProfileError::invalid_format);
    fixture.name = node["name"].get<std::string>();
    if (fixture.name.empty())
        return std::unexpected(ProfileError::invalid_format);

    const auto type = type_from_string(node["type"].get<std::string>());
    if (!type)
        return std::unexpected(type.error());
    fixture.type = *type;

    if (!read_u16(node["universe"], 1, 63999, fixture.universe)
        || !read_u16(node["address"], 1, 512, fixture.address)
        || !read_u16(node["channel_count"], 1, 512, fixture.channel_count))
        return std::unexpected(ProfileError::invalid_format);

    // Misma regla de validación que el resto del módulo (bloque dentro del
    // universo, etc.); cualquier rechazo es un error de formato del perfil.
    if (!validate_fixture(fixture))
        return std::unexpected(ProfileError::invalid_format);
    return fixture;
}

std::expected<SceneChannel, ProfileError> parse_channel(const json& node)
{
    if (!node.is_object() || !node.contains("universe") || !node.contains("address")
        || !node.contains("value"))
        return std::unexpected(ProfileError::invalid_format);

    SceneChannel channel;
    std::uint16_t universe = 0;
    std::uint16_t address = 0;
    std::uint16_t value = 0;
    if (!read_u16(node["universe"], 1, 65535, universe)
        || !read_u16(node["address"], 1, 512, address)
        || !read_u16(node["value"], 0, 255, value))
        return std::unexpected(ProfileError::invalid_format);
    channel.universe = universe;
    channel.address = address;
    channel.value = static_cast<std::uint8_t>(value);
    return channel;
}

std::expected<Scene, ProfileError> parse_scene(const json& node)
{
    if (!node.is_object() || !node.contains("name") || !node.contains("channels")
        || !node["name"].is_string() || !node["channels"].is_array())
        return std::unexpected(ProfileError::invalid_format);

    Scene scene;
    scene.name = node["name"].get<std::string>();
    if (scene.name.empty())
        return std::unexpected(ProfileError::invalid_format);

    for (const auto& channel_node : node["channels"]) {
        auto channel = parse_channel(channel_node);
        if (!channel)
            return std::unexpected(channel.error());
        scene.channels.push_back(*channel);
    }
    return scene;
}

// Nombre de importación: si choca con UNIQUE en la BD, se reintenta una vez con
// el sufijo; si aun así choca, error (sin bucles).
template <typename AddFn>
std::expected<std::int64_t, LightingError> add_with_import_suffix(const std::string& name,
                                                                  AddFn&& add)
{
    auto added = add(name);
    if (!added && added.error() == LightingError::duplicate_name)
        added = add(name + std::string(kImportSuffix));
    return added;
}

} // namespace

std::expected<void, ProfileError>
save_profile_json(LightingRepository& repository, const std::filesystem::path& path)
{
    const auto fixtures = repository.list_fixtures();
    if (!fixtures)
        return std::unexpected(ProfileError::cannot_read);
    const auto scenes = repository.list_scenes();
    if (!scenes)
        return std::unexpected(ProfileError::cannot_read);

    json root;
    root["profile_version"] = kProfileVersion;
    json fixtures_json = json::array();
    for (const auto& fixture : *fixtures)
        fixtures_json.push_back(fixture_to_json(fixture));
    root["fixtures"] = std::move(fixtures_json);
    json scenes_json = json::array();
    for (const auto& scene : *scenes)
        scenes_json.push_back(scene_to_json(scene));
    root["scenes"] = std::move(scenes_json);

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file)
        return std::unexpected(ProfileError::cannot_write);
    // replace: nombres con UTF-8 inválido no deben lanzar al serializar.
    file << root.dump(2, ' ', false, json::error_handler_t::replace) << '\n';
    file.flush();
    if (!file)
        return std::unexpected(ProfileError::cannot_write);
    return {};
}

std::expected<void, ProfileError>
load_profile_json(const std::filesystem::path& path, LightingRepository& repository)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return std::unexpected(ProfileError::cannot_read);

    json root;
    try {
        file >> root;
    }
    catch (const json::exception&) {
        return std::unexpected(ProfileError::invalid_format);
    }

    // Validación completa ANTES de tocar la BD: nada parcial.
    if (!root.is_object() || !root.contains("profile_version")
        || !root["profile_version"].is_number_unsigned()
        || root["profile_version"].get<std::uint64_t>() != kProfileVersion
        || !root.contains("fixtures") || !root["fixtures"].is_array()
        || !root.contains("scenes") || !root["scenes"].is_array())
        return std::unexpected(ProfileError::invalid_format);

    std::vector<Fixture> fixtures;
    for (const auto& node : root["fixtures"]) {
        auto fixture = parse_fixture(node);
        if (!fixture)
            return std::unexpected(fixture.error());
        fixtures.push_back(std::move(*fixture));
    }

    std::vector<Scene> scenes;
    for (const auto& node : root["scenes"]) {
        auto scene = parse_scene(node);
        if (!scene)
            return std::unexpected(scene.error());
        scenes.push_back(std::move(*scene));
    }

    // Aplicación: todo el perfil ya está validado. Se ejecuta dentro de UNA
    // transacción (VS-06.3): cualquier fallo a mitad hace ROLLBACK y la BD
    // queda exactamente como antes de la importación.
    LightingRepository::Transaction transaction(repository);
    for (auto& fixture : fixtures) {
        const auto name = fixture.name;
        auto added = add_with_import_suffix(name, [&](const std::string& candidate) {
            fixture.name = candidate;
            return repository.add_fixture(fixture);
        });
        if (!added)
            // El formato era válido: fallo del almacén (UNIQUE residual, E/S).
            return std::unexpected(ProfileError::cannot_read);
    }

    for (auto& scene : scenes) {
        auto created = add_with_import_suffix(scene.name, [&](const std::string& candidate) {
            return repository.create_scene(candidate);
        });
        if (!created)
            return std::unexpected(ProfileError::cannot_read);
        for (const auto& channel : scene.channels) {
            if (!repository.set_scene_channel(*created, channel))
                return std::unexpected(ProfileError::cannot_read);
        }
    }
    if (!transaction.commit())
        return std::unexpected(ProfileError::cannot_read);
    return {};
}

} // namespace ohs::lighting
