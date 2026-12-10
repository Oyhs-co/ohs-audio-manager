#include <ohs/audio/audio_engine.hpp>

#include <miniaudio.h>

namespace ohs::audio {

struct AudioEngine::Impl
{
    ma_context context{};
    bool context_valid{false};
};

AudioEngine::AudioEngine()
    : impl_(std::make_unique<Impl>())
{
}

AudioEngine::~AudioEngine()
{
    (void)shutdown();
}

std::expected<void, AudioError> AudioEngine::init(Backend backend)
{
    if (impl_->context_valid) {
        return std::unexpected(AudioError::already_initialized);
    }

    ma_context_config config = ma_context_config_init();
    ma_result result = MA_ERROR;
    if (backend == Backend::null) {
        ma_backend null_backend = ma_backend_null;
        result = ma_context_init(&null_backend, 1, &config, &impl_->context);
    } else {
        // Auto-selección: miniaudio prueba los backends disponibles del SO.
        result = ma_context_init(nullptr, 0, &config, &impl_->context);
    }

    if (result != MA_SUCCESS) {
        return std::unexpected(AudioError::init_failed);
    }
    impl_->context_valid = true;
    return {};
}

std::expected<void, AudioError> AudioEngine::shutdown()
{
    if (!impl_->context_valid) {
        return std::unexpected(AudioError::not_initialized);
    }
    ma_context_uninit(&impl_->context);
    impl_->context_valid = false;
    return {};
}

bool AudioEngine::is_initialized() const noexcept
{
    return impl_->context_valid;
}

} // namespace ohs::audio
