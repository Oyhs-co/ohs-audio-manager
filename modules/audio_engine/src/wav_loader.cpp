#include <ohs/audio/wav_loader.hpp>

#include <miniaudio.h>
#include <algorithm>
#include <cmath>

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

BeatInfo estimate_bpm(const DecodedAudio& audio)
{
    BeatInfo info;
    if (audio.samples.empty() || audio.channels == 0) {
        return info;
    }
    const size_t channels = audio.channels;
    const size_t total_frames = audio.samples.size() / channels;
    if (total_frames < static_cast<size_t>(audio.sample_rate)) {
        return info; // menos de 1 s: material insuficiente
    }

    // Envolvente RMS por bloques (≈187.5 ventanas/s a 48 kHz).
    constexpr size_t kBlock = 256;
    std::vector<float> envelope;
    envelope.reserve(total_frames / kBlock + 1);
    for (size_t begin = 0; begin + kBlock <= total_frames; begin += kBlock) {
        double acc = 0.0;
        for (size_t i = begin; i < begin + kBlock; ++i) {
            for (size_t c = 0; c < channels; ++c) {
                const float s = audio.samples[i * channels + c];
                acc += double(s) * s;
            }
        }
        envelope.push_back(static_cast<float>(std::sqrt(acc / double(kBlock * channels))));
    }
    if (envelope.size() < 64) {
        return info;
    }

    // Onsets: derivada rectificada y normalizada de la envolvente.
    std::vector<float> onset(envelope.size(), 0.0F);
    float max_onset = 0.0F;
    for (size_t i = 1; i < envelope.size(); ++i) {
        onset[i] = std::max(0.0F, envelope[i] - envelope[i - 1]);
        max_onset = std::max(max_onset, onset[i]);
    }
    if (max_onset <= 0.0F) {
        return info;
    }
    for (auto& value : onset) {
        value /= max_onset;
    }

    // Autocorrelación sobre el rango 70-180 BPM (evita mitad/doble).
    const float rate = static_cast<float>(audio.sample_rate) / static_cast<float>(kBlock);
    const int min_lag = static_cast<int>(rate * 60.0F / 180.0F);
    const int max_lag = static_cast<int>(rate * 60.0F / 70.0F);
    auto autocorr_at = [&](int lag) {
        if (lag < min_lag || lag > max_lag || lag >= static_cast<int>(onset.size())) {
            return 0.0F;
        }
        double score = 0.0;
        for (size_t i = 0; i + static_cast<size_t>(lag) < onset.size(); ++i) {
            score += double(onset[i]) * onset[i + static_cast<size_t>(lag)];
        }
        return static_cast<float>(score / double(onset.size() - static_cast<size_t>(lag)));
    };

    int best_lag = min_lag;
    float best_score = -1.0F;
    for (int lag = min_lag; lag <= max_lag; ++lag) {
        const float score = autocorr_at(lag);
        if (score > best_score) {
            best_score = score;
            best_lag = lag;
        }
    }

    // Refinado parabólico del pico (precisión sub-lag).
    const float y_prev = autocorr_at(best_lag - 1);
    const float y = best_score;
    const float y_next = autocorr_at(best_lag + 1);
    float lag_f = static_cast<float>(best_lag);
    const float denom = y_prev - 2.0F * y + y_next;
    if (std::abs(denom) > 1e-9F) {
        lag_f += 0.5F * (y_prev - y_next) / denom;
    }
    info.bpm = 60.0 * double(rate) / double(lag_f);
    if (info.bpm < 1.0) {
        info.bpm = 0.0;
        return info;
    }

    // Offset del primer beat: posición del onset más fuerte (cae sobre un beat).
    size_t best_onset = 0;
    float max_value = 0.0F;
    for (size_t i = 0; i < onset.size(); ++i) {
        if (onset[i] > max_value) {
            max_value = onset[i];
            best_onset = i;
        }
    }
    info.first_beat_offset = double(best_onset) * double(kBlock) / double(audio.sample_rate);
    return info;
}

} // namespace ohs::audio
