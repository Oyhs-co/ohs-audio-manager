#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <vector>

namespace ohs::audio {

enum class Backend
{
    default_device, // auto-selección de miniaudio (WASAPI/ALSA/... según el SO)
    null,           // dispositivo silencioso interno; pruebas sin hardware
};

enum class AudioError
{
    already_initialized,
    not_initialized,
    init_failed,
    enumeration_failed,
};

// Capacidades que el backend realmente expone; 0 en canales o sample rates = sin restricción reportada.
struct AudioDeviceInfo
{
    std::string backend_id; // identificador del backend (no índice de enumeración; §7.1)
    std::string name;
    bool is_default{false};
    std::uint32_t max_output_channels{0};
    std::uint32_t min_sample_rate{0};
    std::uint32_t max_sample_rate{0};
};

class AudioEngine
{
public:
    AudioEngine();
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    [[nodiscard]] std::expected<void, AudioError> init(Backend backend = Backend::default_device);
    [[nodiscard]] std::expected<void, AudioError> shutdown();
    [[nodiscard]] bool is_initialized() const noexcept;

    // Solo dispositivos de salida (playback) en este slice.
    [[nodiscard]] std::expected<std::vector<AudioDeviceInfo>, AudioError> list_devices() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ohs::audio
