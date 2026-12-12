#pragma once

#include <ohs/lighting/repository.hpp>
#include <ohs/lighting/sacn.hpp>

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

namespace ohs::lighting {

// Paso de secuencia: escena + duración en ms.
struct SequenceStep
{
    std::int64_t scene_id{0};
    int duration_ms{0};
};

// Ejecutor de secuencias en hilo PROPIO (§9.2: fuera del callback de audio).
// Aplica cada escena sobre los buffers de universo y la envía por sACN.
class SequencePlayer {
public:
    // Repositorio para resolver escenas; sender para transmitir.
    SequencePlayer(LightingRepository& repository, SacnSender& sender);
    ~SequencePlayer(); // stop() y join

    SequencePlayer(const SequencePlayer&) = delete;
    SequencePlayer& operator=(const SequencePlayer&) = delete;

    // Inicia la secuencia. repetitions: 0 = infinita hasta stop(); >0 = N repeticiones
    // del ciclo completo. false si ya está corriendo, si la lista de pasos está vacía
    // o si alguna escena del paso no existe en el repositorio (valida antes de arrancar).
    [[nodiscard]] bool start(const std::vector<SequenceStep>& steps, int repetitions);

    // Señala el fin y hace join del hilo (bloqueante); corta el sleep en curso.
    void stop();

    [[nodiscard]] bool running() const noexcept;

private:
    // Para cada paso: cargar escena del repositorio, apply_scene sobre los buffers
    // de universo tocados por la escena, send_universe por cada universo afectado
    // (solo los que tienen datos en la escena), dormir duration_ms.
    // Cualquier error del repositorio detiene la secuencia silenciosamente.
    void run(std::vector<SequenceStep> steps, int repetitions);

    LightingRepository& repository_;
    SacnSender& sender_;
    std::jthread thread_;
    std::atomic<bool> stop_requested_{false};
    std::atomic<bool> running_{false};
};

} // namespace ohs::lighting
