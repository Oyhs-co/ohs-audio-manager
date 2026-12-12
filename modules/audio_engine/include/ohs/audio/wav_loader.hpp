#pragma once

#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <vector>

namespace ohs::audio {

// Audio decodificado al formato destino de la salida: f32 estéreo 48 kHz (§14.2).
struct DecodedAudio
{
    std::vector<float> samples; // intercalado L,R
    std::uint32_t channels{0};
    std::uint32_t sample_rate{0};
    double duration_seconds{0.0};
};

enum class LoadError
{
    file_not_found,
    decode_failed,
    empty,
};

// Decodifica WAV/MP3 (decodificadores integrados de miniaudio) al formato destino.
// Carga completa a memoria; streaming por bloques llega con los decks (Fase 02) si hace falta.
[[nodiscard]] std::expected<DecodedAudio, LoadError> load_audio_file(const std::filesystem::path& path);

// Metadatos sin decodificar muestras (VS-03.1): solo cabecera. Duración calculada
// en el formato destino (48 kHz); 0 si el formato no la declara (algunos MP3).
struct AudioFileInfo
{
    std::uint32_t channels{0};
    std::uint32_t sample_rate{0};
    double duration_seconds{0.0};
};
[[nodiscard]] std::expected<AudioFileInfo, LoadError> probe_audio_file(const std::filesystem::path& path);

// Waveform de vista previa (VS-03.5): pares [min,max] por cubo sobre la pista
// decodificada (ambos canales). `buckets` cubos; audio vacío → vector vacío.
[[nodiscard]] std::vector<float> compute_waveform(const DecodedAudio& audio, std::uint32_t bucket_count);

// BPM y offset del primer beat (VS-03.6), estimados por autocorrelación de la
// envolvente de energía. Rango de búsqueda 70-180 BPM (evita mitad/doble);
// susceptible de error en material de tempo ambiguo → editable por el usuario.
// bpm = 0 si no hay material suficiente.
struct BeatInfo
{
    double bpm{0.0};
    double first_beat_offset{0.0};
};
[[nodiscard]] BeatInfo estimate_bpm(const DecodedAudio& audio);

} // namespace ohs::audio
