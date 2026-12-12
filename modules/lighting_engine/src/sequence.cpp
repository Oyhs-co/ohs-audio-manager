#include <ohs/lighting/sequence.hpp>

#include <ohs/lighting/scene.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <utility>

namespace ohs::lighting {

namespace {

// El sleep se corta en tramos para que stop() no espere un paso largo completo.
constexpr auto kSleepSlice = std::chrono::milliseconds{10};

} // namespace

SequencePlayer::SequencePlayer(LightingRepository& repository, SacnSender& sender)
    : repository_{repository}
    , sender_{sender}
{
}

SequencePlayer::~SequencePlayer()
{
    stop();
}

bool SequencePlayer::start(const std::vector<SequenceStep>& steps, int repetitions)
{
    if (steps.empty() || repetitions < 0) {
        return false;
    }
    // CAS y no load+store: con dos start() concurrentes solo uno reclama el
    // arranque (VS-06.4); el perdedor no toca nada.
    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        return false;
    }

    // Validar antes de arrancar: todas las escenas deben existir.
    const auto scenes = repository_.list_scenes();
    if (!scenes) {
        running_ = false;
        return false;
    }
    for (const auto& step : steps) {
        if (std::ranges::find(*scenes, step.scene_id, &Scene::id) == scenes->end()) {
            running_ = false;
            return false;
        }
    }

    stop_requested_ = false;
    try {
        thread_ = std::jthread([this, steps, repetitions] mutable {
            // Frontera de hilo jthread: una excepción que escape sería
            // std::terminate (p. ej. bad_alloc en list_scenes).
            try {
                run(std::move(steps), repetitions);
            } catch (...) {
                running_ = false;
            }
        });
    } catch (...) { // sin recursos para el hilo: no se propaga fuera de la frontera
        running_ = false;
        return false;
    }
    return true;
}

void SequencePlayer::stop()
{
    stop_requested_ = true;
    if (thread_.joinable()) {
        thread_.join();
    }
    running_ = false;
}

bool SequencePlayer::running() const noexcept
{
    return running_.load();
}

void SequencePlayer::run(std::vector<SequenceStep> steps, int repetitions)
{
    for (int repetition = 0; repetitions == 0 || repetition < repetitions; ++repetition) {
        for (const auto& step : steps) {
            if (stop_requested_.load()) {
                running_ = false;
                return;
            }

            const auto scenes = repository_.list_scenes();
            if (!scenes) {
                running_ = false; // error del repositorio: parar silenciosamente
                return;
            }
            const auto scene = std::ranges::find(*scenes, step.scene_id, &Scene::id);
            if (scene == scenes->end()) {
                running_ = false; // borrada mientras corría
                return;
            }

            std::array<UniverseBuffer, kMaxUniverses> universes{};
            apply_scene(universes, *scene);
            std::array<bool, kMaxUniverses> touched{};
            for (const auto& channel : scene->channels) {
                if (channel.universe >= 1 && channel.universe <= kMaxUniverses) {
                    touched[channel.universe - 1] = true;
                }
            }
            for (std::size_t u = 0; u < kMaxUniverses; ++u) {
                if (touched[u]) {
                    static_cast<void>(sender_.send_universe(static_cast<std::uint16_t>(u + 1),
                                                            universes[u]));
                }
            }

            auto remaining = std::chrono::milliseconds{std::max(step.duration_ms, 0)};
            while (remaining > std::chrono::milliseconds::zero()
                   && !stop_requested_.load()) {
                const auto slice = std::min(remaining, kSleepSlice);
                std::this_thread::sleep_for(slice);
                remaining -= slice;
            }
        }
    }
    running_ = false; // repeticiones agotadas
}

} // namespace ohs::lighting
