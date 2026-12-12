#include <ohs/audio/audio_engine.hpp>

#include <ohs/dsp/limiter.hpp>
#include <ohs/mix/mixer.hpp>

#include <miniaudio.h>
#include <algorithm>
#include <span>

namespace ohs::audio {

namespace {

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

// Telemetría y mixer compartidos con los callbacks de audio (§6.1: solo atómicos).
struct EngineTelemetry
{
    ohs::mix::Mixer mixer;
    ohs::dsp::Limiter limiter;
    std::atomic<float> master_gain{1.0F};
    std::atomic<float> level_left{0.0F};
    std::atomic<float> level_right{0.0F};
    std::atomic<float> cue_level_left{0.0F};
    std::atomic<float> cue_level_right{0.0F};
    std::atomic<bool> device_lost{false};
    // Bus cue preasignado (VS-02.7): sin salida física; capacidad de un tramo
    // (8192 frames) y se reutiliza en cada tramo del bloque (VS-06.2).
    static constexpr size_t kCueFrames = 8192;
    std::vector<float> cue_buffer = std::vector<float>(kCueFrames * 2, 0.0F);
};

// Callback de audio (§6.1): mezcla de buses master+cue y limitador, solo
// atómicos y copia. El bloque se procesa en tramos acotados al bus cue
// preasignado (VS-06.2): un bloque mayor que kCueFrames se renderiza y limita
// entero por segmentos, sin dejar salida sin inicializar.
void playback_data_callback(ma_device* device, void* output, const void* /*input*/, ma_uint32 frame_count)
{
    auto* telemetry = static_cast<EngineTelemetry*>(device->pUserData);
    const float master_gain = telemetry->master_gain.load(std::memory_order_relaxed);
    const auto render_segment = [&](float* master, float* cue, size_t frames) {
        return telemetry->mixer.render(master_gain, master, cue, frames, device->playback.channels);
    };
    const auto peaks = render_buses_segmented(render_segment, &telemetry->limiter,
                                              static_cast<float*>(output), telemetry->cue_buffer.data(),
                                              frame_count, device->playback.channels,
                                              EngineTelemetry::kCueFrames);
    telemetry->level_left.store(peaks.master.left, std::memory_order_relaxed);
    telemetry->level_right.store(peaks.master.right, std::memory_order_relaxed);
    telemetry->cue_level_left.store(peaks.cue.left, std::memory_order_relaxed);
    telemetry->cue_level_right.store(peaks.cue.right, std::memory_order_relaxed);
}

// Notificaciones de dispositivo (VS-01.9): solo escrituras atómicas.
void device_notification_callback(const ma_device_notification* notification)
{
    auto* telemetry = static_cast<EngineTelemetry*>(notification->pDevice->pUserData);
    DeviceEventType event = DeviceEventType::other;
    switch (notification->type) {
    case ma_device_notification_type_started:
        event = DeviceEventType::started;
        break;
    case ma_device_notification_type_stopped:
        event = DeviceEventType::stopped;
        break;
    case ma_device_notification_type_rerouted:
        event = DeviceEventType::rerouted;
        break;
    default:
        event = DeviceEventType::other;
        break;
    }
    process_device_notification(telemetry->mixer.sources(), telemetry->device_lost, event);
}

} // namespace

struct AudioEngine::Impl
{
    ma_context context{};
    bool context_valid{false};
    ma_device device{};
    bool device_valid{false};
    AudioDeviceInfo active{};
    std::string last_output_id; // último dispositivo abierto con éxito (para recuperación)
    EngineTelemetry telemetry;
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
    config.dataCallback = playback_data_callback;
    config.notificationCallback = device_notification_callback;
    config.pUserData = &impl_->telemetry;

    if (ma_device_init(&impl_->context, &config, &impl_->device) != MA_SUCCESS) {
        return std::unexpected(AudioError::output_open_failed);
    }
    // El dispositivo corre siempre que está abierto; sin decks sonando sale
    // silencio (§6.1). Elimina start/stop por transporte y sus carreras.
    if (ma_device_start(&impl_->device) != MA_SUCCESS) {
        ma_device_uninit(&impl_->device);
        return std::unexpected(AudioError::output_open_failed);
    }
    impl_->device_valid = true;
    impl_->active = make_device_info(*chosen);
    impl_->last_output_id = impl_->active.backend_id;
    impl_->telemetry.device_lost.store(false, std::memory_order_release);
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

std::expected<void, AudioError> AudioEngine::recover_output(const std::string& hint_id)
{
    if (!impl_->context_valid) {
        return std::unexpected(AudioError::not_initialized);
    }

    // Cadena de recuperación (§7.1): hint → último válido → predeterminado.
    if (!hint_id.empty() && open_output(hint_id).has_value()) {
        return {};
    }
    if (!impl_->last_output_id.empty() && open_output(impl_->last_output_id).has_value()) {
        return {};
    }
    if (open_output().has_value()) {
        return {};
    }
    impl_->telemetry.device_lost.store(true, std::memory_order_release);
    return std::unexpected(AudioError::recovery_failed);
}

bool AudioEngine::register_deck(PlaybackState& state, ChannelProcessor* processor)
{
    // Vincula el deck al primer canal libre del mixer (VS-02.3).
    for (int i = 0; i < static_cast<int>(ohs::mix::kMixerChannelCount); ++i) {
        if (impl_->telemetry.mixer.bind(i, state, processor)) {
            return true;
        }
    }
    return false;
}

void AudioEngine::unregister_deck(PlaybackState& state)
{
    impl_->telemetry.mixer.unbind_source(state);
}

void AudioEngine::set_volume(float gain) noexcept
{
    impl_->telemetry.master_gain.store(clamp_gain(gain), std::memory_order_relaxed);
}

float AudioEngine::volume() const noexcept
{
    return impl_->telemetry.master_gain.load(std::memory_order_acquire);
}

void AudioEngine::set_channel_gain(int channel, float gain) noexcept
{
    impl_->telemetry.mixer.set_gain(channel, gain);
}

float AudioEngine::channel_gain(int channel) const noexcept
{
    return impl_->telemetry.mixer.gain(channel);
}

void AudioEngine::set_crossfader(float position) noexcept
{
    impl_->telemetry.mixer.set_crossfader(position, ohs::mix::CrossfadeCurve::constant_power);
}

float AudioEngine::crossfader_position() const noexcept
{
    return impl_->telemetry.mixer.crossfader_position();
}

void AudioEngine::set_channel_cue(int channel, bool enabled) noexcept
{
    impl_->telemetry.mixer.set_cue(channel, enabled);
}

bool AudioEngine::channel_cue(int channel) const noexcept
{
    return impl_->telemetry.mixer.cue(channel);
}

float AudioEngine::cue_level_left() const noexcept
{
    return impl_->telemetry.cue_level_left.load(std::memory_order_relaxed);
}

float AudioEngine::cue_level_right() const noexcept
{
    return impl_->telemetry.cue_level_right.load(std::memory_order_relaxed);
}

void AudioEngine::set_limiter_enabled(bool enabled) noexcept
{
    impl_->telemetry.limiter.set_enabled(enabled);
}

bool AudioEngine::limiter_enabled() const noexcept
{
    return impl_->telemetry.limiter.enabled();
}

bool AudioEngine::device_lost() const noexcept
{
    return impl_->telemetry.device_lost.load(std::memory_order_acquire);
}

float AudioEngine::level_left() const noexcept
{
    return impl_->telemetry.level_left.load(std::memory_order_relaxed);
}

float AudioEngine::level_right() const noexcept
{
    return impl_->telemetry.level_right.load(std::memory_order_relaxed);
}

} // namespace ohs::audio
