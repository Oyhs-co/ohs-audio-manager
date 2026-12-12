// VS-05.7: prueba prolongada de estabilidad y recuperación (§14.1 tipo 6,
// §14.3 casos críticos). Backend null (sin hardware, CI-safe), ~60 s:
//   Fase A: reproducción sostenida con manipulación aleatoria de mixer/cue.
//   Fase B: 3 ciclos stop → close_output → open_output → play (recuperación).
//   Fase C: estrés de carga repetida de la pista más larga.
// Invariantes cada 5 s; cualquier fallo termina con código 1.

#include <ohs/app/playback_service.hpp>
#include <ohs/audio/audio_engine.hpp>
#include <ohs/deck/deck.hpp>
#include <ohs/library/library_manager.hpp>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

constexpr auto kPhaseA = 30s;
constexpr auto kPhaseB = 15s;
constexpr auto kPhaseC = 15s;
constexpr auto kInvariantPeriod = 5s;
constexpr std::uint32_t kSeed = 42; // determinismo

// --- Generación de WAV (copiado de tests/unit/wav_fixture.hpp; fuera del dir) ---

void append_u16(std::string& out, std::uint16_t value)
{
    out.push_back(static_cast<char>(value & 0xFF));
    out.push_back(static_cast<char>((value >> 8) & 0xFF));
}

void append_u32(std::string& out, std::uint32_t value)
{
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<char>((value >> (i * 8)) & 0xFF));
    }
}

std::string make_wav_bytes(int frames)
{
    const std::uint32_t data_size = static_cast<std::uint32_t>(frames) * 2;
    std::string bytes;
    bytes += "RIFF";
    append_u32(bytes, 36 + data_size);
    bytes += "WAVEfmt ";
    append_u32(bytes, 16);
    append_u16(bytes, 1); // PCM
    append_u16(bytes, 1); // mono
    append_u32(bytes, 8000);
    append_u32(bytes, 16000);
    append_u16(bytes, 2);
    append_u16(bytes, 16);
    bytes += "data";
    append_u32(bytes, data_size);
    for (int i = 0; i < frames; ++i) {
        append_u16(bytes, static_cast<std::uint16_t>((i % 100) * 300));
    }
    return bytes;
}

std::filesystem::path write_fixture(const std::string& filename, const std::string& bytes)
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() / filename;
    std::ofstream file(path, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return path;
}

// --- Utilidades ---

[[nodiscard]] std::filesystem::path unique_temp_dir()
{
    const auto base = std::filesystem::temp_directory_path();
    const auto dir = base / ("ohs_soak_" + std::to_string(std::chrono::steady_clock::now()
                                                        .time_since_epoch()
                                                        .count()));
    std::filesystem::create_directories(dir);
    return dir;
}

// Invariantes globales (§14.3): deck sonando ⇒ tiene pista; motor inicializado.
[[nodiscard]] bool check_invariants(const ohs::app::PlaybackService& service,
                                    const ohs::audio::AudioEngine& engine)
{
    if (!engine.is_initialized()) {
        std::printf("[INVARIANTE] engine.is_initialized() == false\n");
        return false;
    }
    for (const int deck_index : {0, 1}) {
        const auto view = service.snapshot(deck_index);
        if (view.status == ohs::audio::PlaybackStatus::playing && !service.has_track(deck_index)) {
            std::printf("[INVARIANTE] deck %d suena sin pista cargada\n", deck_index);
            return false;
        }
    }
    return true;
}

struct Clock
{
    std::chrono::steady_clock::time_point last_invariant{std::chrono::steady_clock::now()};

    // Verifica invariantes cada kInvariantPeriod; devuelve false si alguna falla.
    [[nodiscard]] bool tick_invariants(const ohs::app::PlaybackService& service,
                                       const ohs::audio::AudioEngine& engine)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - last_invariant < kInvariantPeriod) {
            return true;
        }
        last_invariant = now;
        return check_invariants(service, engine);
    }
};

[[nodiscard]] int run()
{
    const auto temp_dir = unique_temp_dir();
    std::printf("[SETUP] directorio temporal: %s\n", temp_dir.string().c_str());

    ohs::audio::AudioEngine engine;
    if (auto result = engine.init(ohs::audio::Backend::null); !result) {
        std::printf("[FALLO] engine.init: %d\n", static_cast<int>(result.error()));
        return 1;
    }
    if (auto result = engine.open_output(); !result) {
        std::printf("[FALLO] engine.open_output: %d\n", static_cast<int>(result.error()));
        return 1;
    }
    if (!engine.is_output_open()) {
        std::printf("[FALLO] la salida no quedó abierta tras open_output\n");
        return 1;
    }
    std::printf("[SETUP] motor inicializado con backend null\n");

    ohs::app::PlaybackService service(engine);

    // Genera 3 WAVs de prueba (8000/16000/24000 frames, mono 8 kHz PCM16).
    std::vector<std::filesystem::path> wav_paths;
    wav_paths.push_back(write_fixture("soak_t1.wav", make_wav_bytes(8000)));
    wav_paths.push_back(write_fixture("soak_t2.wav", make_wav_bytes(16000)));
    wav_paths.push_back(write_fixture("soak_t3.wav", make_wav_bytes(24000)));

    {
        ohs::library::LibraryManager library(temp_dir / "soak_library.db");
        auto imported = library.import(wav_paths);
        if (!imported || *imported != 3) {
            std::printf("[FALLO] import de biblioteca: %d pistas\n",
                        imported ? *imported : -1);
            return 1;
        }

        // Deck 0 = pista 1, deck 1 = pista 2.
        if (auto result = service.load(wav_paths[0], "soak_t1", 0); !result) {
            std::printf("[FALLO] load deck 0: %d\n", static_cast<int>(result.error()));
            return 1;
        }
        if (auto result = service.load(wav_paths[1], "soak_t2", 1); !result) {
            std::printf("[FALLO] load deck 1: %d\n", static_cast<int>(result.error()));
            return 1;
        }
        std::printf("[SETUP] 3 WAVs importados; decks 0 y 1 cargados\n");

        std::mt19937 rng(kSeed);
        std::uniform_real_distribution<float> unit(0.0F, 1.0F);
        std::uniform_int_distribution<int> deck_pick(0, 1);
        Clock clock;

        // ===== Fase A: reproducción sostenida (~30 s) =====
        std::printf("[FASE A] reproducción sostenida ~%d s\n",
                    static_cast<int>(kPhaseA.count()));
        for (const int deck_index : {0, 1}) {
            if (auto result = service.play(deck_index); !result) {
                std::printf("[FALLO] play deck %d: %d\n", deck_index,
                            static_cast<int>(result.error()));
                return 1;
            }
        }
        bool alternate = false; // pausa/reanudación alternada
        const auto phase_a_end = std::chrono::steady_clock::now() + kPhaseA;
        int tick = 0;
        while (std::chrono::steady_clock::now() < phase_a_end) {
            // Volumen master aleatorio [0,1].
            service.set_volume(unit(rng));
            // Faders aleatorios (canales + crossfader).
            for (const int channel : {0, 1}) {
                service.set_channel_gain(channel, unit(rng));
            }
            service.set_crossfader(unit(rng));
            // Cue aleatorio en la posición actual de un deck.
            const int cue_deck = deck_pick(rng);
            if (service.has_track(cue_deck)) {
                const auto view = service.snapshot(cue_deck);
                const auto path = service.loaded_track_path(cue_deck);
                if (auto track_id = library.track_id_by_path(path); track_id) {
                    const std::string cue_name = "soak_" + std::to_string(tick);
                    if (auto cue = library.add_cue_point(*track_id, view.position_seconds,
                                                         cue_name);
                        !cue) {
                        std::printf("[FALLO] add_cue_point deck %d: %d\n", cue_deck,
                                    static_cast<int>(cue.error()));
                        return 1;
                    }
                }
            }
            // Pausar/reanudar alternadamente.
            const int tr_deck = deck_pick(rng);
            const auto status = service.snapshot(tr_deck).status;
            if (alternate) {
                if (status == ohs::audio::PlaybackStatus::playing) {
                    (void)service.pause(tr_deck);
                }
            }
            else if (status == ohs::audio::PlaybackStatus::paused) {
                (void)service.resume(tr_deck);
            }
            alternate = !alternate;
            ++tick;
            if (!clock.tick_invariants(service, engine)) {
                return 1;
            }
            std::this_thread::sleep_for(500ms);
        }
        std::printf("[FASE A] OK: %d ticks de manipulación\n", tick);

        // ===== Fase B: recuperación de salida (~15 s, 3 ciclos) =====
        std::printf("[FASE B] recuperación: 3 ciclos stop/close/open/play ~%d s\n",
                    static_cast<int>(kPhaseB.count()));
        const auto cycle = kPhaseB / 3;
        for (int i = 0; i < 3; ++i) {
            const auto cycle_end = std::chrono::steady_clock::now() + cycle;
            for (const int deck_index : {0, 1}) {
                if (auto result = service.stop(deck_index); !result) {
                    std::printf("[FALLO] stop deck %d (ciclo %d): %d\n", deck_index, i,
                                static_cast<int>(result.error()));
                    return 1;
                }
            }
            if (auto result = engine.close_output(); !result) {
                std::printf("[FALLO] close_output (ciclo %d): %d\n", i,
                            static_cast<int>(result.error()));
                return 1;
            }
            if (auto result = engine.open_output(); !result) {
                std::printf("[FALLO] open_output (ciclo %d): %d\n", i,
                            static_cast<int>(result.error()));
                return 1;
            }
            if (!engine.is_output_open()) {
                std::printf("[FALLO] salida no abierta tras recuperación (ciclo %d)\n", i);
                return 1;
            }
            for (const int deck_index : {0, 1}) {
                if (auto result = service.play(deck_index); !result) {
                    std::printf("[FALLO] play tras recuperación, deck %d (ciclo %d): %d\n",
                                deck_index, i, static_cast<int>(result.error()));
                    return 1;
                }
            }
            std::printf("[FASE B] ciclo %d OK\n", i + 1);
            while (std::chrono::steady_clock::now() < cycle_end) {
                if (!clock.tick_invariants(service, engine)) {
                    return 1;
                }
                std::this_thread::sleep_for(500ms);
            }
        }

        // ===== Fase C: estrés de carga (~15 s) =====
        std::printf("[FASE C] estrés de carga de la pista más larga ~%d s\n",
                    static_cast<int>(kPhaseC.count()));
        auto tracks = library.list();
        if (!tracks || tracks->empty()) {
            std::printf("[FALLO] list de biblioteca vacío o con error\n");
            return 1;
        }
        const ohs::library::LibraryTrack* longest = &(*tracks)[0];
        for (const auto& track : *tracks) {
            if (track.duration_seconds > longest->duration_seconds) {
                longest = &track;
            }
        }
        std::printf("[FASE C] pista más larga: %s (%.1f s)\n", longest->title.c_str(),
                    longest->duration_seconds);
        const std::filesystem::path longest_path(longest->path);
        const auto phase_c_end = std::chrono::steady_clock::now() + kPhaseC;
        int loads = 0;
        while (std::chrono::steady_clock::now() < phase_c_end) {
            const int deck_index = loads % 2; // carga alternada en deck 0 y 1
            if (auto result = service.load(longest_path, longest->title, deck_index); !result) {
                std::printf("[FALLO] load estrés deck %d: %d\n", deck_index,
                            static_cast<int>(result.error()));
                return 1;
            }
            ++loads;
            if (!clock.tick_invariants(service, engine)) {
                return 1;
            }
            std::this_thread::sleep_for(200ms);
        }
        std::printf("[FASE C] OK: %d cargas\n", loads);
    } // LibraryManager se destruye antes de borrar los archivos temporales.

    // ===== Limpieza =====
    for (const int deck_index : {0, 1}) {
        (void)service.stop(deck_index);
    }
    if (auto result = engine.shutdown(); !result) {
        std::printf("[FALLO] engine.shutdown: %d\n", static_cast<int>(result.error()));
        return 1;
    }
    std::error_code ec;
    std::filesystem::remove_all(temp_dir, ec);
    std::printf("[LIMPIEZA] archivos temporales eliminados\n");
    std::printf("[OK] soak completado sin fallos (~60 s)\n");
    return 0;
}

} // namespace

int main()
{
    try {
        return run();
    }
    catch (const std::exception& error) {
        std::printf("[EXCEPCION] %s\n", error.what());
        return 1;
    }
    catch (...) {
        std::printf("[EXCEPCION] desconocida\n");
        return 1;
    }
}
