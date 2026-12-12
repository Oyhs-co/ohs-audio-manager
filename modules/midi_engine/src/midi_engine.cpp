#include <ohs/midi/midi_engine.hpp>

#include <RtMidi.h>

namespace ohs::midi {

struct MidiEngine::Impl
{
    // RtMidi 6.1: clases en rt::midi. Enumeración sin abrir puertos.
    rt::midi::RtMidiIn input;
    rt::midi::RtMidiOut output;
};

MidiEngine::MidiEngine()
    : impl_(std::make_unique<Impl>())
{
}

MidiEngine::~MidiEngine() = default;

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

} // namespace ohs::midi
