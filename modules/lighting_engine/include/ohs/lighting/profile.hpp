#pragma once

#include <ohs/lighting/repository.hpp>

#include <expected>
#include <filesystem>

namespace ohs::lighting {

// Perfil audiovisual (VS-04.6): fixture + escenas exportables/importables en
// JSON con nlohmann. Validación estricta: cualquier desviación → error, sin
// aplicar nada parcialmente.
enum class ProfileError
{
    cannot_write,
    cannot_read,
    invalid_format,
};

// Vuelca list_fixtures() y list_scenes() (+ sus canales) a path.
[[nodiscard]] std::expected<void, ProfileError>
save_profile_json(LightingRepository& repository, const std::filesystem::path& path);

// Import: añade fixtures y escenas del perfil a la BD (nombres duplicados → se
// renombran añadiendo sufijo " (importado)" para no chocar con UNIQUE; los
// canales de escena se copian tal cual con los nuevos ids).
[[nodiscard]] std::expected<void, ProfileError>
load_profile_json(const std::filesystem::path& path, LightingRepository& repository);

} // namespace ohs::lighting
