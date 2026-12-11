#include <ohs/app/playback_service.hpp>

#include <utility>

namespace ohs::app {

PlaybackService::PlaybackService(ohs::audio::AudioEngine& engine)
    : engine_(engine)
    , deck_("A", engine)
{
}

std::expected<void, ohs::audio::LoadError>
PlaybackService::load(const std::filesystem::path& path, std::string display_name)
{
    return deck_.load(path, std::move(display_name));
}

std::expected<void, PlaybackCommandError> PlaybackService::play()
{
    if (auto result = deck_.play(); !result.has_value()) {
        return std::unexpected(map_transport_error(result.error()));
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::pause()
{
    if (auto result = deck_.pause(); !result.has_value()) {
        return std::unexpected(map_transport_error(result.error()));
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::resume()
{
    if (auto result = deck_.resume(); !result.has_value()) {
        return std::unexpected(map_transport_error(result.error()));
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::stop()
{
    if (auto result = deck_.stop(); !result.has_value()) {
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

PlaybackView PlaybackService::snapshot() const noexcept
{
    PlaybackView view;
    view.status = deck_.status();
    view.position_seconds = static_cast<double>(deck_.position_frames()) / 48000.0;
    view.duration_seconds = deck_.duration_seconds();
    view.level_left = engine_.level_left();
    view.level_right = engine_.level_right();
    view.device_lost = engine_.device_lost();
    view.deck_id = deck_.id();
    view.track_name = deck_.track_name();
    return view;
}

bool PlaybackService::has_track() const noexcept
{
    return deck_.has_track();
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
