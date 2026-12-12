#include <ohs/midi/midi_engine.hpp>

#include <RtMidi.h>

namespace ohs::midi {

struct MidiEngine::Impl
{
    // RtMidi 6.1: clases en rt::midi. Enumeración sin abrir puertos.
    rt::midi::RtMidiIn input;
    rt::midi::RtMidiOut output;
    std::function<void(const MidiCommand&)> handler; // ejecutado en el hilo de RtMidi

    // Callback de RtMidi (hilo propio): parsear → mapear → entregar. Errores
    // contenidos aquí (§17): nada debe escapar del callback del backend.
    static void on_message(double /*timestamp*/, std::vector<unsigned char>* message, void* user_data)
    {
        auto* self = static_cast<Impl*>(user_data);
        if (self->handler == nullptr || message == nullptr) {
            return;
        }
        try {
            if (const auto event = parse_midi_message(*message)) {
                if (const auto command = map_midi_event(*event)) {
                    self->handler(*command);
                }
            }
        } catch (...) {
            // El callback del backend no puede lanzar (§17).
        }
    }
};

MidiEngine::MidiEngine()
    : impl_(std::make_unique<Impl>())
{
    impl_->input.setCallback(&Impl::on_message, impl_.get());
}

MidiEngine::~MidiEngine()
{
    try {
        impl_->input.cancelCallback();
        impl_->input.closePort();
    } catch (...) {
        // el destructor no lanza
    }
}

namespace {

// Las llamadas de enumeración de RtMidi pueden lanzar RtMidiError.
std::expected<std::vector<std::string>, MidiError> enumerate(rt::midi::RtMidi& api)
{
    try {
        std::vector<std::string> names;
        const unsigned int count = api.getPortCount();
        names.reserve(count);
        for (unsigned int i = 0; i < count; ++i) {
            names.push_back(api.getPortName(i));
        }
        return names;
    } catch (const rt::midi::RtMidiError&) {
        return std::unexpected(MidiError::api_error);
    }
}

} // namespace

std::expected<std::vector<std::string>, MidiError> MidiEngine::input_devices() const
{
    return enumerate(impl_->input);
}

std::expected<std::vector<std::string>, MidiError> MidiEngine::output_devices() const
{
    return enumerate(impl_->output);
}

std::optional<MidiEvent> parse_midi_message(const std::vector<unsigned char>& message)
{
    if (message.size() != 3) {
        return std::nullopt; // solo mensajes de 3 bytes (note/CC); SysEx etc. ignorados
    }
    const unsigned char status = message[0];
    const unsigned char type = status & 0xF0u;
    const int channel = static_cast<int>(status & 0x0Fu);
    const int data1 = static_cast<int>(message[1]);
    const int data2 = static_cast<int>(message[2]);

    MidiEvent event;
    event.channel = channel;
    event.data1 = data1;
    event.value = static_cast<float>(data2) / 127.0F;
    if (type == 0x90) {
        event.type = data2 == 0 ? MidiEventType::note_off : MidiEventType::note_on;
        return event;
    }
    if (type == 0x80) {
        event.type = MidiEventType::note_off;
        return event;
    }
    if (type == 0xB0) {
        event.type = MidiEventType::control_change;
        return event;
    }
    return std::nullopt;
}

namespace {

// Mapping por defecto (canal 0). Editable/persistible en VS-03.9.
constexpr struct
{
    MidiEventType type;
    int channel;
    int data1;
    MidiCommandType command;
    std::size_t deck_index;
} kDefaultBindings[] = {
    {MidiEventType::note_on, 0, 60, MidiCommandType::play_pause_deck, 0},
    {MidiEventType::note_on, 0, 61, MidiCommandType::play_pause_deck, 1},
    {MidiEventType::control_change, 0, 18, MidiCommandType::fader, 0},
    {MidiEventType::control_change, 0, 19, MidiCommandType::fader, 1},
    {MidiEventType::control_change, 0, 20, MidiCommandType::crossfader, 0},
    {MidiEventType::control_change, 0, 21, MidiCommandType::master_volume, 0},
};

} // namespace

std::optional<MidiCommand> map_midi_event(const MidiEvent& event)
{
    if (event.type != MidiEventType::note_on && event.type != MidiEventType::control_change) {
        return std::nullopt; // note_off y otros no generan comandos por defecto
    }
    for (const auto& binding : kDefaultBindings) {
        if (binding.type == event.type && binding.channel == event.channel
            && binding.data1 == event.data1) {
            return MidiCommand{binding.command, binding.deck_index, event.value};
        }
    }
    return std::nullopt;
}

bool MidiEngine::start_capture(std::function<void(const MidiCommand&)> handler)
{
    if (impl_->input.getPortCount() == 0) {
        return false;
    }
    impl_->handler = std::move(handler);
    try {
        impl_->input.openPort(0);
        impl_->input.ignoreTypes(false, false, false); // recibir todo, el parser decide
        return true;
    } catch (const rt::midi::RtMidiError&) {
        impl_->handler = nullptr;
        return false;
    }
}

void MidiEngine::stop_capture()
{
    try {
        impl_->input.closePort();
    } catch (const rt::midi::RtMidiError&) {
        // nada que hacer: el puerto ya está cerrado o el backend falló
    }
    impl_->handler = nullptr;
}

} // namespace ohs::midi
