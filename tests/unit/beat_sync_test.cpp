#include <ohs/lighting/beat_sync.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <thread>

using ohs::lighting::BeatSync;

namespace {

using namespace std::chrono_literals;

// Avanza la posición compartida y deja varias ventanas de sondeo (~10 ms) al
// hilo de BeatSync para detectar el cruce; 50 ms da margen sin ser flaky.
void advance_to(double& position, double value)
{
    position = value;
    std::this_thread::sleep_for(50ms);
}

} // namespace

TEST(BeatSync, FiresBeatOnBoundaryCrossing)
{
    double position = 0.0;
    bool playing = true;
    std::atomic<std::uint64_t> fired{0};

    BeatSync sync([&] { return position; },
                  [&] { return playing; },
                  [&](std::uint64_t) { fired.fetch_add(1, std::memory_order_relaxed); });
    sync.set_bpm(120.0); // periodo 0.5 s
    EXPECT_DOUBLE_EQ(sync.bpm(), 120.0);

    // Latencia de arranque (~2 ventanas): este primer paso también la absorbe.
    advance_to(position, 0.25);  // sin frontera
    advance_to(position, 0.51);  // cruza 0.5 → beat 1
    advance_to(position, 0.76);  // sin frontera
    advance_to(position, 1.01);  // cruza 1.0 → beat 2

    EXPECT_EQ(sync.beats_fired(), 2u);
    EXPECT_EQ(fired.load(), 2u);
}

TEST(BeatSync, DoesNotFireWhenPaused)
{
    double position = 0.0;
    bool playing = false;
    std::atomic<std::uint64_t> fired{0};

    BeatSync sync([&] { return position; },
                  [&] { return playing; },
                  [&](std::uint64_t) { fired.fetch_add(1, std::memory_order_relaxed); });
    sync.set_bpm(120.0);

    advance_to(position, 1.3); // cruzaría 2 beats si estuviera reproduciendo
    EXPECT_EQ(sync.beats_fired(), 0u);

    // Reanudar desde la nueva posición no dispara retroactivamente.
    playing = true;
    std::this_thread::sleep_for(50ms);
    EXPECT_EQ(sync.beats_fired(), 0u);
}

TEST(BeatSync, IgnoresBpmBelowMinimum)
{
    double position = 0.0;
    bool playing = true;
    std::atomic<std::uint64_t> fired{0};

    BeatSync sync([&] { return position; },
                  [&] { return playing; },
                  [&](std::uint64_t) { fired.fetch_add(1, std::memory_order_relaxed); });

    sync.set_bpm(120.0); // el hilo arranca
    sync.set_bpm(0.0);   // detiene el análisis
    advance_to(position, 1.2);
    EXPECT_EQ(sync.beats_fired(), 0u);

    sync.set_bpm(29.0); // por debajo del umbral también se ignora
    advance_to(position, 2.1);
    EXPECT_EQ(sync.beats_fired(), 0u);
    EXPECT_DOUBLE_EQ(sync.bpm(), 29.0);
}

// BPM no finitos y 0/1000: ni UB ni crash; el contador queda estable (VS-06.4).
TEST(BeatSync, NonFiniteAndExtremeBpmAreRejected)
{
    double position = 0.0;
    bool playing = true;
    std::atomic<std::uint64_t> fired{0};

    BeatSync sync([&] { return position; },
                  [&] { return playing; },
                  [&](std::uint64_t) { fired.fetch_add(1, std::memory_order_relaxed); });

    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto inf = std::numeric_limits<double>::infinity();
    for (const double invalid : {nan, inf, -inf, 0.0}) {
        sync.set_bpm(invalid);
        advance_to(position, position + 0.6);
        EXPECT_EQ(sync.beats_fired(), 0u);
        EXPECT_EQ(fired.load(), 0u);
    }

    // BPM válido con salto de posición enorme: resincroniza sin ráfaga ni UB.
    sync.set_bpm(1000.0);
    advance_to(position, 1.0e6);
    EXPECT_EQ(sync.beats_fired(), 0u);
    EXPECT_EQ(fired.load(), 0u);
    EXPECT_DOUBLE_EQ(sync.bpm(), 1000.0);
}

// Un callback que lanza no mata el hilo: el beat se cuenta y los siguientes
// siguen disparando (VS-06.4).
TEST(BeatSync, ThrowingCallbackDoesNotKillThread)
{
    double position = 0.0;
    bool playing = true;
    std::atomic<std::uint64_t> fired{0};
    std::atomic<bool> throw_next{true};

    BeatSync sync([&] { return position; },
                  [&] { return playing; },
                  [&](std::uint64_t) {
                      fired.fetch_add(1, std::memory_order_relaxed);
                      if (throw_next.exchange(false)) {
                          throw std::runtime_error{"callback roto"};
                      }
                  });
    sync.set_bpm(120.0); // periodo 0.5 s

    // Latencia de arranque (~2 ventanas), igual que en FiresPerBeatBoundary.
    advance_to(position, 0.25);  // sin frontera
    advance_to(position, 0.51); // beat 1: el callback lanza, el hilo sobrevive
    EXPECT_EQ(sync.beats_fired(), 1u);
    EXPECT_EQ(fired.load(), 1u);

    advance_to(position, 1.01); // beat 2: sigue disparando tras la excepción
    EXPECT_EQ(sync.beats_fired(), 2u);
    EXPECT_EQ(fired.load(), 2u);
}
