#include <ohs/lighting/fixture.hpp>

namespace ohs::lighting {

std::expected<void, LightingError> validate_fixture(const Fixture& fixture)
{
    // La aritmética es segura: uint16 promociona a int antes de sumar.
    if (fixture.name.empty() || fixture.universe < 1 || fixture.universe > 63999
        || fixture.address < 1 || fixture.address > 512 || fixture.channel_count < 1
        || fixture.channel_count > 512 || fixture.address + fixture.channel_count - 1 > 512) {
        return std::unexpected(LightingError::invalid_fixture);
    }
    return {};
}

} // namespace ohs::lighting
