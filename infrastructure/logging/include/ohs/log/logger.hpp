#pragma once

#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>

namespace ohs::log {

enum class Level { info, warning, error };

// Logger asíncrono (PROJECT_PLAN.md §16.1): log() solo encola; un hilo propio
// drena la cola y escribe al archivo con flush por línea. No usar desde el
// callback de audio.
class Logger {
public:
    Logger() = default;
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    // Abre el archivo en APPEND e inicia el worker. false si no se pudo abrir.
    [[nodiscard]] bool start(const std::filesystem::path& file_path);

    // Drena la cola completa, cierra el archivo y detiene el worker. Idempotente.
    void stop();

    // No-op si no hay start() activo. Nunca bloquea más allá del push a la cola.
    void log(Level level, const std::string& message);
    void info(const std::string& message);
    void warning(const std::string& message);
    void error(const std::string& message);

private:
    void run();

    std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<std::string> queue_;
    std::thread worker_;
    std::ofstream file_;
    bool running_ = false;
    bool stop_requested_ = false;
};

} // namespace ohs::log
