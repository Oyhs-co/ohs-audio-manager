#include <ohs/audio/audio_engine.hpp>

#include <miniaudio.h>
#include <algorithm>
#include <span>

namespace ohs::audio {

namespace {

// Callback de datos: miniaudio pre-silencia el buffer de salida, así que un
// cuerpo vacío es suficiente y seguro para tiempo real.
void silence_data_callback(ma_device*, void*, const void*, ma_uint32)
{
}

std::string device_id_to_hex(const ma_device_id& id)
{
    static constexpr char digits[] = "0123456789abcdef";
    std::string hex;
    hex.reserve(sizeof(ma_device_id) * 2);
    for (const unsigned char byte :
         std::span{reinterpret_cast<const unsigned char*>(&id), sizeof(ma_device_id)}) {
        hex.push_back(digits[byte >> 4]);
        hex.push_back(digits[byte & 0x0F]);
    }
    return hex;
}

AudioDeviceInfo make_device_info(const ma_device_info& info)
{
    // 0.11.x reporta capacidades como lista de formatos nativos; 0 = sin restricción.
    std::uint32_t max_channels = 0;
    std::uint32_t min_rate = 0;
    std::uint32_t max_rate = 0;
    for (ma_uint32 f = 0; f < info.nativeDataFormatCount; ++f) {
        const auto& format = info.nativeDataFormats[f];
        if (format.channels != 0) {
            max_channels = std::max(max_channels, format.channels);
        }
        if (format.sampleRate != 0) {
            min_rate = min_rate == 0 ? format.sampleRate : std::min(min_rate, format.sampleRate);
            max_rate = std::max(max_rate, format.sampleRate);
        }
    }
    return AudioDeviceInfo{
        .backend_id = device_id_to_hex(info.id),
        .name = info.name,
        .is_default = info.isDefault != 0,
        .max_output_channels = max_channels,
        .min_sample_rate = min_rate,
        .max_sample_rate = max_rate,
    };
}

} // namespace

struct AudioEngine::Impl
{
    ma_context context{};
    bool context_valid{false};
    ma_device device{};
    bool device_valid{false};
    AudioDeviceInfo active{};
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
    if (impl_->device_valid) {
        ma_device_uninit(&impl_->device);
        impl_->device_valid = false;
        impl_->active = {};
    }
    ma_context_uninit(&impl_->context);
    impl_->context_valid = false;
    return {};
}

bool AudioEngine::is_initialized() const noexcept
{
    return impl_->context_valid;
}

std::expected<std::vector<AudioDeviceInfo>, AudioError> AudioEngine::list_devices() const
{
    if (!impl_->context_valid) {
        return std::unexpected(AudioError::not_initialized);
    }

    ma_device_info* playback_infos = nullptr;
    ma_device_info* capture_infos = nullptr;
    ma_uint32 playback_count = 0;
    ma_uint32 capture_count = 0;
    if (ma_context_get_devices(&impl_->context, &playback_infos, &playback_count, &capture_infos, &capture_count)
        != MA_SUCCESS) {
        return std::unexpected(AudioError::enumeration_failed);
    }

    std::vector<AudioDeviceInfo> devices;
    devices.reserve(playback_count);
    for (ma_uint32 i = 0; i < playback_count; ++i) {
        devices.push_back(make_device_info(playback_infos[i]));
    }
    return devices;
}

std::expected<void, AudioError> AudioEngine::open_output(const std::string& backend_id)
{
    if (!impl_->context_valid) {
        return std::unexpected(AudioError::not_initialized);
    }
    if (impl_->device_valid) {
        if (auto closed = close_output(); !closed.has_value()) {
            return closed;
        }
    }

    // Enumerar para resolver el id solicitado (o el predeterminado si viene vacío).
    ma_device_info* playback_infos = nullptr;
    ma_device_info* capture_infos = nullptr;
    ma_uint32 playback_count = 0;
    ma_uint32 capture_count = 0;
    if (ma_context_get_devices(&impl_->context, &playback_infos, &playback_count, &capture_infos, &capture_count)
        != MA_SUCCESS) {
        return std::unexpected(AudioError::enumeration_failed);
    }

    const ma_device_info* chosen = nullptr;
    if (!backend_id.empty()) {
        for (ma_uint32 i = 0; i < playback_count; ++i) {
            if (device_id_to_hex(playback_infos[i].id) == backend_id) {
                chosen = &playback_infos[i];
                break;
            }
        }
        if (chosen == nullptr) {
            return std::unexpected(AudioError::device_not_found);
        }
    } else {
        for (ma_uint32 i = 0; i < playback_count; ++i) {
            if (playback_infos[i].isDefault != 0) {
                chosen = &playback_infos[i];
                break;
            }
        }
        if (chosen == nullptr && playback_count > 0) {
            chosen = &playback_infos[0];
        }
        if (chosen == nullptr) {
            return std::unexpected(AudioError::device_not_found);
        }
    }

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_f32;
    config.playback.channels = 2;
    config.sampleRate = 48000; // §14.2: salida estéreo 48 kHz como base de validación
    config.playback.pDeviceID = &chosen->id;
    config.dataCallback = silence_data_callback;

    if (ma_device_init(&impl_->context, &config, &impl_->device) != MA_SUCCESS) {
        return std::unexpected(AudioError::output_open_failed);
    }
    impl_->device_valid = true;
    impl_->active = make_device_info(*chosen);
    return {};
}

std::expected<void, AudioError> AudioEngine::close_output()
{
    if (!impl_->context_valid) {
        return std::unexpected(AudioError::not_initialized);
    }
    if (!impl_->device_valid) {
        return std::unexpected(AudioError::output_not_open);
    }
    ma_device_uninit(&impl_->device);
    impl_->device_valid = false;
    impl_->active = {};
    return {};
}

bool AudioEngine::is_output_open() const noexcept
{
    return impl_->device_valid;
}

std::optional<AudioDeviceInfo> AudioEngine::active_device() const
{
    if (!impl_->device_valid) {
        return std::nullopt;
    }
    return impl_->active;
}

} // namespace ohs::audio
