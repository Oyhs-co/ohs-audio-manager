#include <ohs/audio/wav_loader.hpp>

#include <miniaudio.h>
#include <algorithm>

namespace ohs::audio {

namespace {
constexpr ma_uint32 kTargetChannels = 2;
constexpr ma_uint32 kTargetSampleRate = 48000;
constexpr ma_uint64 kBlockFrames = 8192;
} // namespace

std::expected<DecodedAudio, LoadError> load_audio_file(const std::filesystem::path& path)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return std::unexpected(LoadError::file_not_found);
    }

    // f32 estéreo 48 kHz: el decodificador convierte sample rate y canales sobre la marcha.
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, kTargetChannels, kTargetSampleRate);
    ma_decoder decoder;
#ifdef _WIN32
    if (ma_decoder_init_file_w(path.c_str(), &config, &decoder) != MA_SUCCESS) {
#else
    if (ma_decoder_init_file(path.c_str(), &config, &decoder) != MA_SUCCESS) {
#endif
        return std::unexpected(LoadError::decode_failed);
    }

    DecodedAudio audio;
    audio.channels = kTargetChannels;
    audio.sample_rate = kTargetSampleRate;

    // Lectura por bloques: sirve tanto si la longitud es conocida como desconocida (MP3).
    for (;;) {
        const size_t offset = audio.samples.size();
        audio.samples.resize(offset + static_cast<size_t>(kBlockFrames) * kTargetChannels);
        ma_uint64 frames_read = 0;
        const ma_result result =
            ma_decoder_read_pcm_frames(&decoder, audio.samples.data() + offset, kBlockFrames, &frames_read);
        audio.samples.resize(offset + static_cast<size_t>(frames_read) * kTargetChannels);
        if (result != MA_SUCCESS) {
            break; // MA_AT_END u otro fin de datos
        }
    }
    ma_decoder_uninit(&decoder);

    if (audio.samples.empty()) {
        return std::unexpected(LoadError::empty);
    }
    const double frames = static_cast<double>(audio.samples.size() / kTargetChannels);
    audio.duration_seconds = frames / static_cast<double>(kTargetSampleRate);
    return audio;
}

std::expected<AudioFileInfo, LoadError> probe_audio_file(const std::filesystem::path& path)
{
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return std::unexpected(LoadError::file_not_found);
    }

    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, kTargetChannels, kTargetSampleRate);
    ma_decoder decoder;
#ifdef _WIN32
    if (ma_decoder_init_file_w(path.c_str(), &config, &decoder) != MA_SUCCESS) {
#else
    if (ma_decoder_init_file(path.c_str(), &config, &decoder) != MA_SUCCESS) {
#endif
        return std::unexpected(LoadError::decode_failed);
    }

    AudioFileInfo info;
    info.channels = kTargetChannels;
    info.sample_rate = kTargetSampleRate;
    ma_uint64 length_frames = 0;
    if (ma_decoder_get_length_in_pcm_frames(&decoder, &length_frames) == MA_SUCCESS) {
        info.duration_seconds = static_cast<double>(length_frames) / static_cast<double>(kTargetSampleRate);
    }
    ma_decoder_uninit(&decoder);
    return info;
}

std::vector<float> compute_waveform(const DecodedAudio& audio, std::uint32_t bucket_count)
{
    if (bucket_count == 0 || audio.samples.empty()) {
        return {};
    }
    const size_t channels = audio.channels > 0 ? audio.channels : 1;
    const size_t total_frames = audio.samples.size() / channels;
    const size_t frames_per_bucket = std::max<size_t>(1, total_frames / bucket_count);

    std::vector<float> buckets;
    buckets.reserve(static_cast<size_t>(bucket_count) * 2);
    for (std::uint32_t bucket = 0; bucket < bucket_count; ++bucket) {
        const size_t begin = bucket * frames_per_bucket;
        const size_t end = std::min(total_frames, begin + frames_per_bucket);
        if (begin >= total_frames) {
            break; // pista más corta que los cubos pedidos
        }
        float min_value = 1.0F;
        float max_value = -1.0F;
        for (size_t frame = begin; frame < end; ++frame) {
            for (size_t c = 0; c < channels; ++c) {
                const float sample = audio.samples[frame * channels + c];
                min_value = std::min(min_value, sample);
                max_value = std::max(max_value, sample);
            }
        }
        buckets.push_back(min_value);
        buckets.push_back(max_value);
    }
    return buckets;
}

} // namespace ohs::audio
