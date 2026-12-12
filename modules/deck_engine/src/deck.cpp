#include <ohs/deck/deck.hpp>

namespace ohs::deck {

Deck::Deck(std::string id, ohs::audio::AudioEngine& engine)
    : id_(std::move(id))
    , engine_(engine)
{
    engine_.register_deck(state_, &eq_);
}

Deck::~Deck()
{
    engine_.unregister_deck(state_);
}

std::expected<void, ohs::audio::LoadError>
Deck::load(const std::filesystem::path& path, std::string display_name)
{
    auto audio = ohs::audio::load_audio_file(path);
    if (!audio.has_value()) {
        return std::unexpected(audio.error());
    }
    // Sustituir la pista con el callback leyendo el estado anterior exige que
    // el deck esté detenido; lo garantizamos parando el transporte primero.
    state_.status.store(ohs::audio::PlaybackStatus::idle, std::memory_order_release);
    state_.read_frame.store(0, std::memory_order_relaxed);
    track_ = std::move(*audio);
    track_name_ = std::move(display_name);
    track_path_ = path;
    return {};
}

std::expected<void, TransportError> Deck::play()
{
    if (!track_.has_value()) {
        return std::unexpected(TransportError::no_track_loaded);
    }
    state_.begin_playback(track_->samples.data(), track_->samples.size());
    return {};
}

std::expected<void, TransportError> Deck::pause()
{
    if (state_.status.load(std::memory_order_acquire) != ohs::audio::PlaybackStatus::playing) {
        return std::unexpected(TransportError::invalid_transition);
    }
    state_.status.store(ohs::audio::PlaybackStatus::paused, std::memory_order_release);
    return {};
}

std::expected<void, TransportError> Deck::resume()
{
    if (state_.status.load(std::memory_order_acquire) != ohs::audio::PlaybackStatus::paused) {
        return std::unexpected(TransportError::invalid_transition);
    }
    state_.status.store(ohs::audio::PlaybackStatus::playing, std::memory_order_release);
    return {};
}

std::expected<void, TransportError> Deck::stop()
{
    if (state_.status.load(std::memory_order_acquire) == ohs::audio::PlaybackStatus::idle) {
        return std::unexpected(TransportError::invalid_transition);
    }
    state_.status.store(ohs::audio::PlaybackStatus::idle, std::memory_order_release);
    state_.read_frame.store(0, std::memory_order_relaxed);
    return {};
}

void Deck::set_volume(float gain) noexcept
{
    state_.gain.store(ohs::audio::clamp_gain(gain), std::memory_order_relaxed);
}

float Deck::volume() const noexcept
{
    return state_.gain.load(std::memory_order_acquire);
}

void Deck::set_band_gain(int band, float gain) noexcept
{
    eq_.set_band_gain(band, gain);
}

float Deck::band_gain(int band) const noexcept
{
    return eq_.band_gain(band);
}

const std::string& Deck::id() const noexcept
{
    return id_;
}

bool Deck::has_track() const noexcept
{
    return track_.has_value();
}

const std::string& Deck::track_name() const noexcept
{
    return track_name_;
}

const std::filesystem::path& Deck::track_path() const noexcept
{
    return track_path_;
}

ohs::audio::PlaybackStatus Deck::status() const noexcept
{
    return state_.status.load(std::memory_order_acquire);
}

std::uint64_t Deck::position_frames() const noexcept
{
    return state_.read_frame.load(std::memory_order_relaxed);
}

double Deck::duration_seconds() const noexcept
{
    return track_.has_value() ? track_->duration_seconds : 0.0;
}

ohs::audio::PlaybackState& Deck::state() noexcept
{
    return state_;
}

} // namespace ohs::deck
