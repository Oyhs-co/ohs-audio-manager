#include <ohs/midi/midi_engine.hpp>

#include <RtMidi.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <iterator>
#include <utility>

namespace ohs::midi {

struct MidiEngine::Impl
{
    // RtMidi 6.1: clases en rt::midi. Enumeración sin abrir puertos.
    rt::midi::RtMidiIn input;
    rt::midi::RtMidiOut output;
    std::function<void(const MidiCommand&)> handler; // ejecutado en el hilo de RtMidi
    std::atomic<std::shared_ptr<const MidiMapping>> mapping =
        std::make_shared<const MidiMapping>(default_mapping());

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
                if (const auto command = map_midi_event(*event, *self->mapping.load(std::memory_order_acquire))) {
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

// Mapping por defecto (canal 0). Editable/persistible desde VS-03.9.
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

constexpr std::pair<const char*, MidiEventType> kEventTypeNames[] = {
    {"note_on", MidiEventType::note_on},
    {"control_change", MidiEventType::control_change},
};

constexpr std::pair<const char*, MidiCommandType> kCommandNames[] = {
    {"play_pause_deck", MidiCommandType::play_pause_deck},
    {"fader", MidiCommandType::fader},
    {"crossfader", MidiCommandType::crossfader},
    {"master_volume", MidiCommandType::master_volume},
};

} // namespace

MidiMapping default_mapping()
{
    MidiMapping mapping;
    for (const auto& binding : kDefaultBindings) {
        mapping.push_back(MidiBinding{
            .type = binding.type,
            .channel = binding.channel,
            .data1 = binding.data1,
            .command = binding.command,
            .deck_index = binding.deck_index,
        });
    }
    return mapping;
}

std::optional<MidiCommand> map_midi_event(const MidiEvent& event)
{
    return map_midi_event(event, default_mapping());
}

std::optional<MidiCommand> map_midi_event(const MidiEvent& event, const MidiMapping& mapping)
{
    if (event.type != MidiEventType::note_on && event.type != MidiEventType::control_change) {
        return std::nullopt; // note_off y otros no generan comandos
    }
    for (const auto& binding : mapping) {
        if (binding.type == event.type && binding.channel == event.channel
            && binding.data1 == event.data1) {
            return MidiCommand{binding.command, binding.deck_index, event.value};
        }
    }
    return std::nullopt;
}

void MidiEngine::set_bindings(MidiMapping mapping)
{
    impl_->mapping.store(std::make_shared<const MidiMapping>(std::move(mapping)),
                         std::memory_order_release);
}

MidiMapping MidiEngine::bindings() const
{
    const auto current = impl_->mapping.load(std::memory_order_acquire);
    return *current;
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

std::expected<void, MappingError>
save_mapping_json(const MidiMapping& mapping, const std::filesystem::path& path)
{
    nlohmann::json json;
    for (const auto& binding : mapping) {
        const char* event_name = nullptr;
        for (const auto& [text, type] : kEventTypeNames) {
            if (type == binding.type) {
                event_name = text;
            }
        }
        const char* command_name = nullptr;
        for (const auto& [text, command] : kCommandNames) {
            if (command == binding.command) {
                command_name = text;
            }
        }
        if (event_name == nullptr || command_name == nullptr) {
            return std::unexpected(MappingError::invalid_format);
        }
        json["mappings"].push_back(nlohmann::json{
            {"event", event_name},
            {"channel", binding.channel},
            {"data1", binding.data1},
            {"command", command_name},
            {"deck", binding.deck_index},
        });
    }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return std::unexpected(MappingError::cannot_write);
    }
    file << json.dump(2) << '\n';
    if (!file) {
        return std::unexpected(MappingError::cannot_write);
    }
    return {};
}

std::expected<MidiMapping, MappingError> load_mapping_json(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::unexpected(MappingError::cannot_read);
    }
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(file);
    } catch (const nlohmann::json::exception&) {
        return std::unexpected(MappingError::invalid_format);
    }

    // Validación estricta: objeto raíz con "mappings" array; cada entrada con
    // exactamente las claves esperadas y valores en rango.
    if (!json.is_object() || !json.contains("mappings") || !json["mappings"].is_array()) {
        return std::unexpected(MappingError::invalid_format);
    }
    MidiMapping mapping;
    for (const auto& entry : json["mappings"]) {
        if (!entry.is_object() || entry.size() != 5 || !entry.contains("event")
            || !entry.contains("channel") || !entry.contains("data1") || !entry.contains("command")
            || !entry.contains("deck") || !entry["event"].is_string() || !entry["command"].is_string()
            || !entry["channel"].is_number_integer() || !entry["data1"].is_number_integer()
            || !entry["deck"].is_number_integer()) {
            return std::unexpected(MappingError::invalid_format);
        }
        const std::string event_name = entry["event"];
        const std::string command_name = entry["command"];
        const int channel = entry["channel"];
        const int data1 = entry["data1"];
        const int deck = entry["deck"];
        if (channel < 0 || channel > 15 || data1 < 0 || data1 > 127 || deck < 0 || deck > 1) {
            return std::unexpected(MappingError::invalid_format);
        }
        const auto event_it =
            std::find_if(std::begin(kEventTypeNames), std::end(kEventTypeNames),
                         [&](const auto& pair) { return event_name == pair.first; });
        const auto command_it =
            std::find_if(std::begin(kCommandNames), std::end(kCommandNames),
                         [&](const auto& pair) { return command_name == pair.first; });
        if (event_it == std::end(kEventTypeNames) || command_it == std::end(kCommandNames)) {
            return std::unexpected(MappingError::invalid_format);
        }
        mapping.push_back(MidiBinding{
            .type = event_it->second,
            .channel = channel,
            .data1 = data1,
            .command = command_it->second,
            .deck_index = static_cast<std::size_t>(deck),
        });
    }
    return mapping;
}

} // namespace ohs::midi
