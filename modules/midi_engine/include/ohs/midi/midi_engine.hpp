#pragma once

#include <expected>
#include <memory>
#include <string>
#include <vector>

namespace ohs::midi {

enum class MidiError
{
    api_error, // fallo del backend MIDI (RtMidi)
};

// Enumeración de dispositivos MIDI (VS-03.7). Solo ciclo de vida y consulta;
// la recepción de mensajes llega en VS-03.8. RtMidi lanza excepciones: se
// capturan en la frontera y se convierten en expected (§16.2).
class MidiEngine
{
public:
    MidiEngine();
    ~MidiEngine();

    MidiEngine(const MidiEngine&) = delete;
    MidiEngine& operator=(const MidiEngine&) = delete;

    [[nodiscard]] std::expected<std::vector<std::string>, MidiError> input_devices() const;
    [[nodiscard]] std::expected<std::vector<std::string>, MidiError> output_devices() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ohs::midi
