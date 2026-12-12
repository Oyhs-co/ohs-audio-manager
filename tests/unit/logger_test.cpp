#include <ohs/log/logger.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace {

std::filesystem::path temp_log_path()
{
    static const std::filesystem::path path = std::filesystem::temp_directory_path()
        / ("ohs_logger_test_" + std::to_string(std::random_device{}()) + ".log");
    return path;
}

std::vector<std::string> read_lines(const std::filesystem::path& path)
{
    std::ifstream file(path);
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(file, line)) {
        lines.push_back(line);
    }
    return lines;
}

std::size_t count_containing(const std::vector<std::string>& lines, const std::string& needle)
{
    return static_cast<std::size_t>(std::ranges::count_if(
        lines, [&](const std::string& line) { return line.find(needle) != std::string::npos; }));
}

class LoggerTest : public ::testing::Test {
protected:
    void SetUp() override
    {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove(path_, ec);
    }

    const std::filesystem::path path_ = temp_log_path();
};

TEST_F(LoggerTest, WritesAllMessagesFromMultipleThreadsWithLevels)
{
    ohs::log::Logger logger;
    ASSERT_TRUE(logger.start(path_));

    constexpr int kMessagesPerThread = 5;
    static constexpr std::array<const char*, 3> kLevelNames{"info", "warning", "error"};

    auto worker = [&logger](int thread_index) {
        for (int i = 0; i < kMessagesPerThread; ++i) {
            const std::string message = std::string("hilo") + std::to_string(thread_index)
                + "-msg" + std::to_string(i) + ":" + kLevelNames[static_cast<std::size_t>(i % 3)];
            switch (i % 3) {
            case 0:
                logger.info(message);
                break;
            case 1:
                logger.warning(message);
                break;
            default:
                logger.error(message);
                break;
            }
        }
    };

    std::thread thread1(worker, 0);
    std::thread thread2(worker, 1);
    thread1.join();
    thread2.join();
    logger.stop();

    const auto lines = read_lines(path_);
    ASSERT_EQ(lines.size(), std::size_t{10});
    EXPECT_EQ(count_containing(lines, "[info]"), std::size_t{4});
    EXPECT_EQ(count_containing(lines, "[warning]"), std::size_t{4});
    EXPECT_EQ(count_containing(lines, "[error]"), std::size_t{2});

    for (const auto& line : lines) {
        // Formato "2026-12-12T10:00:00Z [nivel] mensaje".
        ASSERT_GT(line.size(), std::size_t{21});
        EXPECT_EQ(line[10], 'T');
        EXPECT_EQ(line[19], 'Z');
        // El nivel del prefijo coincide con el nivel anotado en el mensaje.
        for (const char* level_name : kLevelNames) {
            if (line.find(':' + std::string(level_name)) != std::string::npos) {
                EXPECT_NE(line.find('[' + std::string(level_name) + ']'), std::string::npos)
                    << line;
            }
        }
    }
}

TEST_F(LoggerTest, LogWithoutStartIsNoOp)
{
    ohs::log::Logger logger;
    logger.info("sin start");
    logger.warning("sin start");
    logger.error("sin start");
    logger.log(ohs::log::Level::error, "sin start");

    std::error_code ec;
    EXPECT_FALSE(std::filesystem::exists(path_, ec));
}

TEST_F(LoggerTest, StopIsIdempotent)
{
    ohs::log::Logger logger;
    ASSERT_TRUE(logger.start(path_));
    logger.info("antes");
    logger.stop();
    logger.stop();

    const auto lines = read_lines(path_);
    ASSERT_EQ(lines.size(), std::size_t{1});
    EXPECT_NE(lines[0].find("[info] antes"), std::string::npos);
}

TEST_F(LoggerTest, RestartAfterStopAppends)
{
    ohs::log::Logger logger;
    ASSERT_TRUE(logger.start(path_));
    logger.info("primero");
    logger.stop();

    ASSERT_TRUE(logger.start(path_)); // reapertura en APPEND
    logger.warning("segundo");
    logger.error("tercero");
    logger.stop();

    const auto lines = read_lines(path_);
    ASSERT_EQ(lines.size(), std::size_t{3});
    EXPECT_NE(lines[0].find("[info] primero"), std::string::npos);
    EXPECT_NE(lines[1].find("[warning] segundo"), std::string::npos);
    EXPECT_NE(lines[2].find("[error] tercero"), std::string::npos);
}

} // namespace
