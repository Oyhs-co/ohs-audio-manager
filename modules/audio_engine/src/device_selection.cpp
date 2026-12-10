#include <ohs/audio/device_selection.hpp>

namespace ohs::audio {

namespace {

const AudioDeviceInfo* find_default(std::span<const AudioDeviceInfo> devices)
{
    for (const AudioDeviceInfo& device : devices) {
        if (device.is_default) {
            return &device;
        }
    }
    return devices.empty() ? nullptr : &devices.front();
}

} // namespace

DeviceResolution resolve_selected_device(const std::string& saved_id,
                                         std::span<const AudioDeviceInfo> available)
{
    if (!saved_id.empty()) {
        for (const AudioDeviceInfo& device : available) {
            if (device.backend_id == saved_id) {
                return {.device = &device, .fell_back = false};
            }
        }
        return {.device = find_default(available), .fell_back = true};
    }
    return {.device = find_default(available), .fell_back = false};
}

} // namespace ohs::audio
