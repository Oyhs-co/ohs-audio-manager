#include <ohs/app/lighting_service.hpp>

#include <algorithm>
#include <random>
#include <utility>

namespace ohs::app {

LightingService::LightingService(const std::filesystem::path& db_path, std::string sacn_host,
                                 std::uint16_t sacn_port)
    : sacn_host_(std::move(sacn_host))
    , sacn_port_(sacn_port)
    , repository_(db_path)
{
    // CID de 16 bytes aleatorio, generado una vez por ejecución (identifica al
    // emisor E1.31); el nombre de fuente usa el default del header.
    std::random_device device;
    std::ranges::generate(cid_, [&device] { return static_cast<std::uint8_t>(device()); });
    sender_ = std::make_unique<ohs::lighting::SacnSender>(sacn_host_, sacn_port_, cid_, source_name_);
    player_ = std::make_unique<ohs::lighting::SequencePlayer>(repository_, *sender_);
}

void LightingService::set_destination(const std::string& host, std::uint16_t port)
{
    if (host == sacn_host_ && port == sacn_port_) {
        return;
    }
    // El hilo de la secuencia referencia al emisor: nunca destruirlo corriendo.
    stop_sequence();
    sacn_host_ = host;
    sacn_port_ = port;
    sender_ = std::make_unique<ohs::lighting::SacnSender>(host, port, cid_, source_name_);
    player_ = std::make_unique<ohs::lighting::SequencePlayer>(repository_, *sender_);
}

const std::string& LightingService::destination_host() const noexcept
{
    return sacn_host_;
}

std::uint16_t LightingService::destination_port() const noexcept
{
    return sacn_port_;
}

std::expected<std::vector<ohs::lighting::Fixture>, ohs::lighting::LightingError>
LightingService::list_fixtures() const
{
    return repository_.list_fixtures();
}

std::expected<std::int64_t, ohs::lighting::LightingError>
LightingService::create_fixture(const ohs::lighting::Fixture& fixture)
{
    return repository_.add_fixture(fixture);
}

std::expected<void, ohs::lighting::LightingError>
LightingService::update_fixture(const ohs::lighting::Fixture& fixture)
{
    return repository_.update_fixture(fixture);
}

std::expected<void, ohs::lighting::LightingError> LightingService::delete_fixture(std::int64_t id)
{
    return repository_.remove_fixture(id);
}

std::expected<std::vector<ohs::lighting::Scene>, ohs::lighting::LightingError>
LightingService::list_scenes() const
{
    return repository_.list_scenes();
}

std::expected<std::int64_t, ohs::lighting::LightingError>
LightingService::create_scene(const std::string& name)
{
    return repository_.create_scene(name);
}

std::expected<void, ohs::lighting::LightingError> LightingService::delete_scene(std::int64_t id)
{
    return repository_.delete_scene(id);
}

std::expected<int, ohs::lighting::LightingError>
LightingService::assign_fixture_channels(std::int64_t scene_id, std::uint8_t value)
{
    auto fixtures = repository_.list_fixtures();
    if (!fixtures.has_value()) {
        return std::unexpected(fixtures.error());
    }
    if (auto cleared = repository_.clear_scene_channels(scene_id); !cleared.has_value()) {
        return std::unexpected(cleared.error());
    }
    // validate_fixture garantiza que address..address+channel_count-1 no cruza 512.
    int written = 0;
    for (const auto& fixture : *fixtures) {
        for (std::uint16_t offset = 0; offset < fixture.channel_count; ++offset) {
            const auto address = static_cast<std::uint16_t>(fixture.address + offset);
            auto stored = repository_.set_scene_channel(
                scene_id, {.universe = fixture.universe, .address = address, .value = value});
            if (!stored.has_value()) {
                return std::unexpected(stored.error());
            }
            ++written;
        }
    }
    return written;
}

std::expected<SceneSendSummary, ohs::lighting::LightingError>
LightingService::apply_scene_now(std::int64_t scene_id)
{
    auto scenes = repository_.list_scenes();
    if (!scenes.has_value()) {
        return std::unexpected(scenes.error());
    }
    const auto scene = std::ranges::find(*scenes, scene_id, &ohs::lighting::Scene::id);
    if (scene == scenes->end()) {
        return std::unexpected(ohs::lighting::LightingError::not_found);
    }

    std::array<ohs::lighting::UniverseBuffer, ohs::lighting::kMaxUniverses> universes{};
    apply_scene(universes, *scene);
    SceneSendSummary summary;
    for (std::size_t index = 0; index < ohs::lighting::kMaxUniverses; ++index) {
        const bool touched = std::ranges::any_of(
            scene->channels, [index](const ohs::lighting::SceneChannel& channel) {
                return channel.universe == static_cast<std::uint16_t>(index + 1);
            });
        if (!touched) {
            continue;
        }
        if (sender_->send_universe(static_cast<std::uint16_t>(index + 1), universes[index])) {
            ++summary.universes_sent;
        } else {
            ++summary.universes_failed;
        }
    }
    return summary;
}

bool LightingService::start_sequence(int step_duration_ms, int repetitions)
{
    auto scenes = repository_.list_scenes();
    if (!scenes.has_value() || scenes->empty()) {
        return false;
    }
    // list_scenes ya ordena por nombre: orden alfabético sin trabajo extra.
    std::vector<ohs::lighting::SequenceStep> steps;
    steps.reserve(scenes->size());
    for (const auto& scene : *scenes) {
        steps.push_back({.scene_id = scene.id, .duration_ms = step_duration_ms});
    }
    return player_->start(steps, repetitions);
}

void LightingService::stop_sequence()
{
    player_->stop();
}

bool LightingService::sequence_running() const noexcept
{
    return player_->running();
}

} // namespace ohs::app
