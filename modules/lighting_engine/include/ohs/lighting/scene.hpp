#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace ohs::lighting {

// Canal de escena (VS-04.2): (universo, dirección DMX 1-512) → valor 0-255.
struct SceneChannel
{
    std::uint16_t universe{1};
    std::uint16_t address{1};
    std::uint8_t value{0};
};

// Escena: conjunto de valores DMX que se activa de una sola pieza.
struct Scene
{
    std::int64_t id{0};
    std::string name;
    std::vector<SceneChannel> channels;
};

constexpr std::size_t kMaxUniverses = 8;
using UniverseBuffer = std::array<std::uint8_t, 512>;

// Activa la escena volcando sus canales sobre los universos
// (buffer[universe-1][address-1] = value). Los universos válidos son los
// índices 0..kMaxUniverses-1 del array (universo DMX 1..kMaxUniverses): un canal
// con universe > kMaxUniverses queda fuera del búfer gestionado por este motor
// y se ignora silenciosamente, igual que una dirección fuera de 1-512.
void apply_scene(std::array<UniverseBuffer, kMaxUniverses>& universes, const Scene& scene);

} // namespace ohs::lighting
