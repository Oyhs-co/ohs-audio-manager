#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>

namespace ohs::lighting {

// Adaptador de sincronización (VS-04.5, §9.2): sondea la posición de
// reproducción de un deck (vía callbacks-provider inyectados, NUNCA el callback
// de audio) y dispara un callback en cada beat según el BPM. Hilo propio;
// nunca toca el motor de audio: los providers leen atómicos del motor y el
// handler se ejecuta en el hilo de BeatSync (publicar a la UI es cosa del
// llamador, p. ej. con CallAfter).
class BeatSync
{
public:
    using PositionProvider = std::function<double()>; // segundos de reproducción actuales
    using PlayingProvider = std::function<bool()>;    // ¿está reproduciendo?
    using BeatHandler = std::function<void(std::uint64_t beat_number)>;

    BeatSync(PositionProvider position, PlayingProvider playing, BeatHandler on_beat);
    ~BeatSync(); // detiene el hilo y hace join

    BeatSync(const BeatSync&) = delete;
    BeatSync& operator=(const BeatSync&) = delete;

    // bpm no finito o < 30 (incluido 0) detiene/previene el análisis; la
    // reanudación tiene una latencia de ~2 ventanas de sondeo.
    void set_bpm(double bpm) noexcept;
    [[nodiscard]] double bpm() const noexcept;
    [[nodiscard]] std::uint64_t beats_fired() const noexcept;

private:
    void run();

    PositionProvider position_;
    PlayingProvider playing_;
    BeatHandler on_beat_;
    std::atomic<double> bpm_{0.0};
    std::atomic<std::uint64_t> beats_fired_{0};
    std::atomic<bool> stop_{false};
    std::jthread thread_; // creado en set_bpm la primera vez que bpm es finito y >= 30
};

} // namespace ohs::lighting
