#pragma once

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ohs::midi {

enum class MidiError
{
    api_error, // fallo del backend MIDI (RtMidi)
};

// Evento MIDI tipado (VS-03.8), normalizado: valor en [0,1].
enum class MidiEventType
{
    note_on,
    note_off,
    control_change,
};

struct MidiEvent
{
    MidiEventType type;
    int channel{0};
    int data1{0};   // nota o número de controlador
    float value{0}; // velocidad o valor CC normalizado [0,1]
};

// Mensajes no reconocidos o malformados → nullopt.
[[nodiscard]] std::optional<MidiEvent>
parse_midi_message(const std::vector<unsigned char>& message);

enum class MidiCommandType
{
    play_pause_deck,
    fader,          // ganancia de canal del deck
    crossfader,
    master_volume,
};

// Comando de aplicación (§8): destino deck + valor. La UI lo ejecuta en el
// hilo de UI; el mixer/deck no conocen el origen MIDI (§5.4).
struct MidiCommand
{
    MidiCommandType type;
    std::size_t deck_index{0};
    float value{0};
};

// Mapping por defecto (VS-03.8), fijo: el guardado/exportación JSON llega en VS-03.9.
// Nota 60 → play/pause A · 61 → play/pause B · CC 18/19 → faders A/B
// CC 20 → crossfader · CC 21 → master. Canal 0.
[[nodiscard]] std::optional<MidiCommand> map_midi_event(const MidiEvent& event);

// Enumeración (VS-03.7) + recepción (VS-03.8). RtMidi lanza excepciones: se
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

    // Abre el primer puerto de entrada y entrega comandos mapeados por el
    // handler (que debe publicar al hilo de UI). false si no hay puertos.
    [[nodiscard]] bool start_capture(std::function<void(const MidiCommand&)> handler);
    void stop_capture();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace ohs::midi
