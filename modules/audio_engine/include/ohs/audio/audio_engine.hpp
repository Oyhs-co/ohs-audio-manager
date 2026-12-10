#pragma once

#include <expected>
#include <memory>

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

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ohs::audio
