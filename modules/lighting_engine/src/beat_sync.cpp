#include <ohs/lighting/beat_sync.hpp>

#include <chrono>
#include <cmath>

namespace ohs::lighting {
namespace {

using namespace std::chrono_literals;

constexpr auto kPollInterval = 10ms;
// Límite de beats disparados por iteración: un salto mayor (seek, bpm absurdo)
// se resincroniza sin disparar en ráfaga.
constexpr std::uint64_t kMaxBurst = 32;

} // namespace

BeatSync::BeatSync(PositionProvider position, PlayingProvider playing, BeatHandler on_beat)
    : position_(std::move(position))
    , playing_(std::move(playing))
    , on_beat_(std::move(on_beat))
{
}

BeatSync::~BeatSync()
{
    stop_.store(true, std::memory_order_relaxed);
    if (thread_.joinable())
        thread_.join();
}

void BeatSync::set_bpm(double bpm) noexcept
{
    bpm_.store(bpm, std::memory_order_relaxed);
    // Mismo predicado que el bucle: NaN/inf no arrancan el análisis (VS-06.4).
    if (std::isfinite(bpm) && bpm >= 30.0 && !thread_.joinable()) {
        try {
            thread_ = std::jthread([this] { run(); });
        }
        catch (...) {
            // Sin hilo no hay beats; set_bpm es noexcept y no propaga.
        }
    }
}

double BeatSync::bpm() const noexcept
{
    return bpm_.load(std::memory_order_relaxed);
}

std::uint64_t BeatSync::beats_fired() const noexcept
{
    return beats_fired_.load(std::memory_order_relaxed);
}

void BeatSync::run()
{
    std::uint64_t last_beat = 0;
    bool have_last = false;

    while (!stop_.load(std::memory_order_relaxed)) {
        std::this_thread::sleep_for(kPollInterval);
        if (stop_.load(std::memory_order_relaxed))
            break;

        const double bpm = bpm_.load(std::memory_order_relaxed);
        // `bpm < 30` deja pasar NaN e inf (la comparación es false con NaN, inf
        // supera el umbral): sin el predicado completo, period no sería finito y
        // el cast de position/period sería UB (VS-06.4).
        if (!(std::isfinite(bpm) && bpm >= 30.0)) {
            have_last = false; // al reactivar, se resincroniza sin disparar
            continue;
        }

        const double period = 60.0 / bpm;
        const double position = position_ ? position_() : 0.0;
        // El provider es externo: un valor no finito se trata como pausa.
        if (!std::isfinite(position)) {
            have_last = false;
            continue;
        }
        // beat_index = floor((position - offset) / period), con offset 0.
        // El tope evita el cast UB si el provider devuelve un valor finito absurdo.
        const double beat_index = position / period;
        const std::uint64_t current =
            position > 0.0 && beat_index < 9.0e15 ? static_cast<std::uint64_t>(beat_index) : 0;

        const bool playing = playing_ ? playing_() : false;
        if (!playing || !have_last) {
            last_beat = current; // sincroniza sin disparar
            have_last = true;
            continue;
        }

        if (current > last_beat && current - last_beat <= kMaxBurst) {
            for (std::uint64_t beat = last_beat + 1; beat <= current; ++beat) {
                if (on_beat_) {
                    try {
                        on_beat_(beat);
                    }
                    catch (...) {
                        // Frontera de hilo: la excepción del handler no puede
                        // terminar el proceso; el beat ya se disparó y se cuenta.
                    }
                }
                beats_fired_.fetch_add(1, std::memory_order_relaxed);
            }
        }
        last_beat = current;
    }
}

} // namespace ohs::lighting
