#include <ohs/app/playback_service.hpp>

#include <utility>

namespace ohs::app {

std::unexpected<PlaybackCommandError> PlaybackService::map_command_error(ohs::audio::AudioError error)
{
    switch (error) {
    case ohs::audio::AudioError::not_initialized:
        return std::unexpected(PlaybackCommandError::not_initialized);
    case ohs::audio::AudioError::output_not_open:
        return std::unexpected(PlaybackCommandError::output_not_open);
    case ohs::audio::AudioError::invalid_transition:
        return std::unexpected(PlaybackCommandError::invalid_transition);
    default:
        return std::unexpected(PlaybackCommandError::playback_failed);
    }
}

PlaybackService::PlaybackService(ohs::audio::AudioEngine& engine)
    : engine_(engine)
{
}

std::expected<void, ohs::audio::LoadError>
PlaybackService::load(const std::filesystem::path& path, std::string display_name)
{
    auto audio = ohs::audio::load_audio_file(path);
    if (!audio.has_value()) {
        return std::unexpected(audio.error());
    }
    track_ = std::move(*audio);
    track_name_ = std::move(display_name);
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::play()
{
    if (!track_.has_value()) {
        return std::unexpected(PlaybackCommandError::no_track_loaded);
    }
    if (auto result = engine_.play(*track_); !result.has_value()) {
        return map_command_error(result.error());
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::pause()
{
    if (auto result = engine_.pause(); !result.has_value()) {
        return map_command_error(result.error());
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::resume()
{
    if (auto result = engine_.resume(); !result.has_value()) {
        return map_command_error(result.error());
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::stop()
{
    if (auto result = engine_.stop(); !result.has_value()) {
        return map_command_error(result.error());
    }
    return {};
}

std::expected<void, PlaybackCommandError> PlaybackService::recover(const std::string& hint_id)
{
    if (auto result = engine_.recover_output(hint_id); !result.has_value()) {
        return map_command_error(result.error());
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
    view.status = engine_.playback_status();
    view.position_seconds = static_cast<double>(engine_.playback_position_frames()) / 48000.0;
    view.duration_seconds = track_.has_value() ? track_->duration_seconds : 0.0;
    view.level_left = engine_.level_left();
    view.level_right = engine_.level_right();
    view.device_lost = engine_.device_lost();
    view.track_name = track_name_;
    return view;
}

void PlaybackService::clear_track()
{
    track_.reset();
    track_name_.clear();
}

bool PlaybackService::has_track() const noexcept
{
    return track_.has_value();
}

const std::string& PlaybackService::track_name() const noexcept
{
    return track_name_;
}

ohs::audio::PlaybackStatus PlaybackService::playback_status() const noexcept
{
    return engine_.playback_status();
}

} // namespace ohs::app
