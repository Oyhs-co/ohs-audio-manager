#include <ohs/app/playback_service.hpp>

#include <utility>

namespace ohs::app {

PlaybackService::PlaybackService(ohs::audio::AudioEngine& engine)
    : engine_(engine)
    , deck_a_("A", engine)
    , deck_b_("B", engine)
{
}

ohs::deck::Deck& PlaybackService::deck(int index) noexcept
{
    return index == 1 ? deck_b_ : deck_a_;
}

const ohs::deck::Deck& PlaybackService::deck(int index) const noexcept
{
    return index == 1 ? deck_b_ : deck_a_;
}

std::expected<void, ohs::audio::LoadError>
PlaybackService::load(const std::filesystem::path& path, std::string display_name, int deck_index)
{
    return deck(deck_index).load(path, std::move(display_name));
}

std::expected<void, PlaybackCommandError> PlaybackService::play(int deck_index)
{
    if (auto result = deck(deck_index).play(); !result.has_value()) {
        return std::unexpected(map_transport_error(result.error()));
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::pause(int deck_index)
{
    if (auto result = deck(deck_index).pause(); !result.has_value()) {
        return std::unexpected(map_transport_error(result.error()));
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::resume(int deck_index)
{
    if (auto result = deck(deck_index).resume(); !result.has_value()) {
        return std::unexpected(map_transport_error(result.error()));
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::stop(int deck_index)
{
    if (auto result = deck(deck_index).stop(); !result.has_value()) {
        return std::unexpected(map_transport_error(result.error()));
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::recover(const std::string& hint_id)
{
    if (auto result = engine_.recover_output(hint_id); !result.has_value()) {
        return std::unexpected(PlaybackCommandError::playback_failed);
    }
    return {};
}

void PlaybackService::set_volume(float gain) noexcept
{
    engine_.set_volume(gain);
}

float PlaybackService::volume() const noexcept
{
    return engine_.volume();
}

void PlaybackService::set_channel_gain(int deck_index, float gain) noexcept
{
    engine_.set_channel_gain(deck_index, gain);
}

float PlaybackService::channel_gain(int deck_index) const noexcept
{
    return engine_.channel_gain(deck_index);
}

void PlaybackService::set_crossfader(float position) noexcept
{
    engine_.set_crossfader(position);
}

float PlaybackService::crossfader_position() const noexcept
{
    return engine_.crossfader_position();
}

void PlaybackService::set_eq_gain(int deck_index, int band, float gain) noexcept
{
    deck(deck_index).set_band_gain(band, gain);
}

float PlaybackService::eq_gain(int deck_index, int band) const noexcept
{
    return deck(deck_index).band_gain(band);
}

void PlaybackService::set_channel_cue(int deck_index, bool enabled) noexcept
{
    engine_.set_channel_cue(deck_index, enabled);
}

bool PlaybackService::channel_cue(int deck_index) const noexcept
{
    return engine_.channel_cue(deck_index);
}

const std::filesystem::path& PlaybackService::loaded_track_path(int deck_index) const noexcept
{
    return deck(deck_index).track_path();
}

void PlaybackService::set_limiter_enabled(bool enabled) noexcept
{
    engine_.set_limiter_enabled(enabled);
}

bool PlaybackService::limiter_enabled() const noexcept
{
    return engine_.limiter_enabled();
}

PlaybackView PlaybackService::snapshot(int deck_index) const noexcept
{
    const ohs::deck::Deck& selected = deck(deck_index);
    PlaybackView view;
    view.status = selected.status();
    view.position_seconds = static_cast<double>(selected.position_frames()) / 48000.0;
    view.duration_seconds = selected.duration_seconds();
    view.level_left = engine_.level_left();
    view.level_right = engine_.level_right();
    view.cue_level_left = engine_.cue_level_left();
    view.cue_level_right = engine_.cue_level_right();
    view.cue_active = engine_.channel_cue(0) || engine_.channel_cue(1);
    view.device_lost = engine_.device_lost();
    view.deck_id = selected.id();
    view.track_name = selected.track_name();
    return view;
}

bool PlaybackService::has_track(int deck_index) const noexcept
{
    return deck(deck_index).has_track();
}

PlaybackCommandError PlaybackService::map_transport_error(ohs::deck::TransportError error)
{
    switch (error) {
    case ohs::deck::TransportError::no_track_loaded:
        return PlaybackCommandError::no_track_loaded;
    case ohs::deck::TransportError::invalid_transition:
        return PlaybackCommandError::invalid_transition;
    }
    return PlaybackCommandError::playback_failed;
}

} // namespace ohs::app
