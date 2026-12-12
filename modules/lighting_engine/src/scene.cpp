#include <ohs/lighting/scene.hpp>

namespace ohs::lighting {

void apply_scene(std::array<UniverseBuffer, kMaxUniverses>& universes, const Scene& scene)
{
    for (const auto& channel : scene.channels) {
        // universe/address 1-based; toda entrada fuera del búfer se descarta sin error.
        if (channel.universe >= 1 && channel.universe <= kMaxUniverses && channel.address >= 1
            && channel.address <= 512) {
            universes[channel.universe - 1][channel.address - 1] = channel.value;
        }
    }
}

} // namespace ohs::lighting
