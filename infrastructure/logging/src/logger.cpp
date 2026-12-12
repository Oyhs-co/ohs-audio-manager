#include <ohs/log/logger.hpp>

#include <chrono>
#include <ctime>
#include <utility>

namespace ohs::log {
namespace {

// Mismo patrón UTC que modules/library_manager/src/library_manager.cpp.
std::string utc_now_iso()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &time);
#else
    gmtime_r(&time, &utc);
#endif
    std::string out(24, '\0');
    const size_t written = std::strftime(out.data(), out.size(), "%Y-%m-%dT%H:%M:%SZ", &utc);
    out.resize(written);
    return out;
}

const char* level_name(Level level)
{
    if (level == Level::warning) {
        return "warning";
    }
    if (level == Level::error) {
        return "error";
    }
    return "info";
}

std::string make_line(Level level, const std::string& message)
{
    return utc_now_iso() + " [" + level_name(level) + "] " + message;
}

} // namespace

bool Logger::start(const std::filesystem::path& file_path)
{
    std::lock_guard lock(mutex_);
    if (running_) {
        return true;
    }
    file_.open(file_path, std::ios::out | std::ios::app);
    if (!file_.is_open()) {
        return false;
    }
    stop_requested_ = false;
    running_ = true;
    worker_ = std::thread(&Logger::run, this);
    return true;
}

void Logger::stop()
{
    std::thread worker;
    {
        std::lock_guard lock(mutex_);
        if (!running_) {
            return;
        }
        stop_requested_ = true;
        worker = std::move(worker_);
        running_ = false;
    }
    cv_.notify_all();
    worker.join(); // el worker drena toda la cola antes de cerrar el archivo
}

void Logger::log(Level level, const std::string& message)
{
    {
        std::lock_guard lock(mutex_);
        if (!running_) {
            return;
        }
        queue_.push(make_line(level, message));
    }
    cv_.notify_one();
}

void Logger::info(const std::string& message)
{
    log(Level::info, message);
}

void Logger::warning(const std::string& message)
{
    log(Level::warning, message);
}

void Logger::error(const std::string& message)
{
    log(Level::error, message);
}

Logger::~Logger()
{
    stop();
}

void Logger::run()
{
    for (;;) {
        std::queue<std::string> batch;
        {
            std::unique_lock lock(mutex_);
            cv_.wait_for(lock, std::chrono::milliseconds(500),
                         [this] { return stop_requested_ || !queue_.empty(); });
            batch.swap(queue_);
            if (stop_requested_ && batch.empty()) {
                break;
            }
        }
        while (!batch.empty()) {
            file_ << batch.front() << '\n';
            file_.flush();
            batch.pop();
        }
    }
    file_.flush();
    file_.close();
}

} // namespace ohs::log
