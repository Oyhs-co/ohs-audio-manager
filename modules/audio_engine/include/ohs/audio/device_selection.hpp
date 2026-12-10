#pragma once

#include <ohs/audio/audio_engine.hpp>

#include <span>
#include <string>

namespace ohs::audio {

struct DeviceResolution
{
    const AudioDeviceInfo* device = nullptr; // dispositivo elegido; nullptr solo si no hay disponibles
    bool fell_back = false;                  // el id guardado ya no existe y se usó el predeterminado
};

// Resolución pura de la selección persistida (§7.1): id guardado válido → ese;
// vacío o desaparecido → dispositivo predeterminado (o el primero disponible).
[[nodiscard]] DeviceResolution resolve_selected_device(const std::string& saved_id,
                                                       std::span<const AudioDeviceInfo> available);

} // namespace ohs::audio
