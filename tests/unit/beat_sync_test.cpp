#include <ohs/lighting/beat_sync.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdint>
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
