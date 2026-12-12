#include <ohs/lighting/repository.hpp>
#include <ohs/lighting/sacn.hpp>
#include <ohs/lighting/sequence.hpp>
#include <ohs/lighting/udp_socket.hpp>

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <system_error>
#include <thread>
#include <vector>

using ohs::lighting::kSacnPacketSize;
using ohs::lighting::LightingRepository;
using ohs::lighting::SacnSender;
using ohs::lighting::SequencePlayer;
using ohs::lighting::SequenceStep;
using ohs::lighting::UdpSocket;

namespace {

std::array<std::uint8_t, 16> test_cid()
{
    return {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,
            0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20};
}

// BD temporal con la escena "pulso" (universo 1, dirección 1 = 255) ya creada.
struct DbHarness
{
    std::filesystem::path path;
    std::unique_ptr<LightingRepository> repository;
    std::int64_t scene_id = 0;

    DbHarness()
        : path(std::filesystem::temp_directory_path() / "ohs_test_lighting_sequence.db")
    {
        std::error_code ec;
        std::filesystem::remove(path, ec); // resto de una ejecución anterior
        repository = std::make_unique<LightingRepository>(path);
        auto scene = repository->create_scene("pulso");
        if (scene.has_value()) {
            scene_id = *scene;
            static_cast<void>(repository->set_scene_channel(
                scene_id, {.universe = 1, .address = 1, .value = 255}));
        }
    }

    ~DbHarness()
    {
        repository.reset(); // cerrar la BD antes de borrar los archivos
        std::error_code ec;
        std::filesystem::remove(path, ec);
        std::filesystem::remove(path.string() + "-wal", ec);
        std::filesystem::remove(path.string() + "-shm", ec);
    }
};

} // namespace

// La secuencia aplica la escena y envía un paquete sACN por repetición.
TEST(SequencePlayer, RunsSequenceAndSendsPackets)
{
    DbHarness h;
    ASSERT_NE(h.scene_id, 0);

    UdpSocket receiver;
    ASSERT_TRUE(receiver.bind(0));
    SacnSender sender("127.0.0.1", receiver.bound_port(), test_cid(), "OHS Seq Test");
    SequencePlayer player(*h.repository, sender);

    ASSERT_TRUE(player.start({SequenceStep{h.scene_id, 60}}, 2));

    // Recibir ≥2 paquetes de 638 bytes en <2 s (timeout de 200 ms por intento).
    int packets = 0;
    std::array<std::uint8_t, 2048> buffer{};
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (packets < 2 && std::chrono::steady_clock::now() < deadline) {
        const auto received = receiver.receive(buffer.data(), buffer.size(), 200);
        if (received.has_value() && *received > 0) {
            ASSERT_EQ(*received, kSacnPacketSize);
            ++packets;
        }
    }
    EXPECT_GE(packets, 2);

    // Al agotarse las repeticiones, running() pasa a false.
    const auto stopped = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (player.running() && std::chrono::steady_clock::now() < stopped) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    EXPECT_FALSE(player.running());
}

// stop() desde otro hilo corta el sleep y hace join sin colgarse.
TEST(SequencePlayer, StopInterruptsInfiniteSequence)
{
    DbHarness h;
    ASSERT_NE(h.scene_id, 0);

    UdpSocket receiver;
    ASSERT_TRUE(receiver.bind(0));
    SacnSender sender("127.0.0.1", receiver.bound_port(), test_cid(), "OHS Seq Test");
    SequencePlayer player(*h.repository, sender);

    ASSERT_TRUE(player.start({SequenceStep{h.scene_id, 100}}, 0)); // 0 = infinita
    std::this_thread::sleep_for(std::chrono::milliseconds{150});
    ASSERT_TRUE(player.running());

    player.stop();
    EXPECT_FALSE(player.running());
}

// Un paso con escena inexistente se rechaza antes de arrancar.
TEST(SequencePlayer, StartRejectsUnknownScene)
{
    DbHarness h;
    ASSERT_NE(h.scene_id, 0);

    UdpSocket receiver;
    ASSERT_TRUE(receiver.bind(0));
    SacnSender sender("127.0.0.1", receiver.bound_port(), test_cid(), "OHS Seq Test");
    SequencePlayer player(*h.repository, sender);

    EXPECT_FALSE(player.start({SequenceStep{12345, 10}}, 1));
    EXPECT_FALSE(player.running());
}

// No se permite un segundo start() mientras corre la secuencia.
TEST(SequencePlayer, StartRejectsWhileRunning)
{
    DbHarness h;
    ASSERT_NE(h.scene_id, 0);

    UdpSocket receiver;
    ASSERT_TRUE(receiver.bind(0));
    SacnSender sender("127.0.0.1", receiver.bound_port(), test_cid(), "OHS Seq Test");
    SequencePlayer player(*h.repository, sender);

    ASSERT_TRUE(player.start({SequenceStep{h.scene_id, 100}}, 0));
    EXPECT_FALSE(player.start({SequenceStep{h.scene_id, 100}}, 0));
    EXPECT_TRUE(player.running());
    player.stop();
    EXPECT_FALSE(player.running());
}

// Varios start() concurrentes: exactamente uno arranca, el resto se rechaza
// (el CAS sobre running_ cierra la ventana de doble arranque, VS-06.4).
TEST(SequencePlayer, ConcurrentStartOnlyOneWins)
{
    DbHarness h;
    ASSERT_NE(h.scene_id, 0);

    UdpSocket receiver;
    ASSERT_TRUE(receiver.bind(0));
    SacnSender sender("127.0.0.1", receiver.bound_port(), test_cid(), "OHS Seq Test");
    SequencePlayer player(*h.repository, sender);

    std::atomic<int> started{0};
    std::vector<std::jthread> starters;
    starters.reserve(8);
    for (int i = 0; i < 8; ++i) {
        starters.emplace_back([&] {
            if (player.start({SequenceStep{h.scene_id, 50}}, 0)) {
                started.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }
    starters.clear(); // join de todos los candidatos

    EXPECT_EQ(started.load(), 1);
    EXPECT_TRUE(player.running());
    player.stop();
    EXPECT_FALSE(player.running());
}
