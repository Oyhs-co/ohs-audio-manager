#pragma once

#include <cstdint>
#include <expected>
#include <string>

namespace ohs::lighting {

enum class FixtureType
{
    dimmer,
    rgb,
};

// Fixture (VS-04.1): dispositivo de iluminación con dirección DMX inicial y
// número de canales. id 0 = aún sin persistir.
struct Fixture
{
    std::int64_t id{0};
    std::string name; // único entre fixtures (validado en el store)
    FixtureType type{FixtureType::dimmer};
    std::uint16_t universe{1};      // sACN: 1-63999
    std::uint16_t address{1};       // dirección DMX inicial: 1-512
    std::uint16_t channel_count{1}; // dimmer=1 típico, rgb=3; máx 512
};

// Errores recuperables del módulo de iluminación (VS-04.1/04.2).
enum class LightingError
{
    cannot_open,
    query_failed,
    invalid_fixture,
    duplicate_name,
    not_found,
};

// Reglas: name no vacío; universe 1-63999; address 1-512; channel_count 1-512;
// el bloque address..address+channel_count-1 no puede cruzar el universo.
[[nodiscard]] std::expected<void, LightingError> validate_fixture(const Fixture& fixture);

} // namespace ohs::lighting
