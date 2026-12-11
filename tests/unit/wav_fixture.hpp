#pragma once

// Fixture compartido: genera un WAV PCM16 mono 8 kHz en el directorio temporal.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

namespace ohs::test {

inline void append_u16(std::string& out, std::uint16_t value)
{
    out.push_back(static_cast<char>(value & 0xFF));
    out.push_back(static_cast<char>((value >> 8) & 0xFF));
}

inline void append_u32(std::string& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<char>((value >> (i * 8)) & 0xFF));
    }
}

inline std::string make_wav_bytes(int frames)
{
    const std::uint32_t data_size = static_cast<std::uint32_t>(frames) * 2;
    std::string bytes;
    bytes += "RIFF";
    append_u32(bytes, 36 + data_size);
    bytes += "WAVEfmt ";
    append_u32(bytes, 16);
    append_u16(bytes, 1);  // PCM
    append_u16(bytes, 1);  // mono
    append_u32(bytes, 8000);
    append_u32(bytes, 16000);
    append_u16(bytes, 2);
    append_u16(bytes, 16);
    bytes += "data";
    append_u32(bytes, data_size);
    for (int i = 0; i < frames; ++i) {
        append_u16(bytes, static_cast<std::uint16_t>((i % 100) * 300));
    }
    return bytes;
}

inline std::filesystem::path write_fixture(const std::string& filename, const std::string& bytes)
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() / filename;
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return path;
}

} // namespace ohs::test
