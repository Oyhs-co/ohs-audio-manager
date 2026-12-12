#include <ohs/lighting/sacn.hpp>
#include <ohs/lighting/udp_socket.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

using ohs::lighting::build_data_packet;
using ohs::lighting::kDmxChannels;
using ohs::lighting::kSacnPacketSize;
using ohs::lighting::SacnSender;
using ohs::lighting::UdpSocket;

namespace {

// Offsets del paquete de datos E1.31 de 638 bytes (campos multi-byte big-endian).
constexpr std::size_t kAcnIdOffset = 4;            // "ASC-E1.17" + 3 de relleno (12 bytes)
constexpr std::size_t kRootVectorOffset = 18;      // 0x00000004
constexpr std::size_t kCidOffset = 22;             // 16 bytes
constexpr std::size_t kFramingVectorOffset = 40;   // 0x00000002
constexpr std::size_t kSourceNameOffset = 44;      // 64 bytes
constexpr std::size_t kSequenceOffset = 111;
constexpr std::size_t kUniverseOffset = 113;       // big-endian
constexpr std::size_t kPropertyValueOffset = 125;  // start code; canal N en +N

std::array<std::uint8_t, 16> test_cid()
{
    return {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08,
            0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10};
}

// Canal 1 = 255, canal 512 = 128, resto 0.
std::array<std::uint8_t, kDmxChannels> test_pattern()
{
    std::array<std::uint8_t, kDmxChannels> dmx{};
    dmx[0] = 255;
    dmx[511] = 128;
    return dmx;
}

} // namespace

TEST(SacnPacket, Builds638BytePacketWithExactStructure)
{
    const auto packet = build_data_packet(1, 42, test_pattern(), test_cid(), "OHS");

    ASSERT_EQ(packet.size(), kSacnPacketSize);

    // Identificador ACN: "ASC-E1.17" + 3 bytes de relleno.
    constexpr std::array<std::uint8_t, 9> kMagic = {0x41, 0x53, 0x43, 0x2D,
                                                    0x45, 0x31, 0x2E, 0x31, 0x37};
    for (std::size_t i = 0; i < kMagic.size(); ++i) {
        EXPECT_EQ(packet[kAcnIdOffset + i], kMagic[i]);
    }
    EXPECT_EQ(packet[kAcnIdOffset + 9], 0x00);
    EXPECT_EQ(packet[kAcnIdOffset + 10], 0x00);
    EXPECT_EQ(packet[kAcnIdOffset + 11], 0x00);

    // Flags&length de cada capa: 0x7000 | longitud (root 622, framing 600, DMP 523).
    EXPECT_EQ(packet[16], 0x72);
    EXPECT_EQ(packet[17], 0x6E);
    EXPECT_EQ(packet[38], 0x72);
    EXPECT_EQ(packet[39], 0x58);
    EXPECT_EQ(packet[115], 0x72);
    EXPECT_EQ(packet[116], 0x0B);

    // Vectores root (ROOT_E131_DATA) y framing (E131_DATA_PACKET).
    EXPECT_EQ(packet[kRootVectorOffset + 3], 0x04);
    EXPECT_EQ(packet[kFramingVectorOffset + 3], 0x02);

    // CID del emisor.
    const auto cid = test_cid();
    for (std::size_t i = 0; i < cid.size(); ++i) {
        EXPECT_EQ(packet[kCidOffset + i], cid[i]);
    }

    // Prioridad por defecto, universo de sincronización y opciones a 0.
    EXPECT_EQ(packet[108], 100);
    EXPECT_EQ(packet[109], 0);
    EXPECT_EQ(packet[110], 0);
    EXPECT_EQ(packet[112], 0);

    // Secuencia y universo en su campo.
    EXPECT_EQ(packet[kSequenceOffset], 42);
    EXPECT_EQ(packet[kUniverseOffset], 0x00);
    EXPECT_EQ(packet[kUniverseOffset + 1], 0x01);

    // Start code 0x00 y canales en su posición.
    EXPECT_EQ(packet[kPropertyValueOffset], 0x00);
    EXPECT_EQ(packet[kPropertyValueOffset + 1], 255);   // canal 1
    EXPECT_EQ(packet[kPropertyValueOffset + 512], 128); // canal 512
}

TEST(SacnPacket, SourceNameIsPaddedWithZeros)
{
    const auto packet = build_data_packet(1, 0, test_pattern(), test_cid(), "OHS");

    ASSERT_EQ(packet.size(), kSacnPacketSize);
    EXPECT_EQ(packet[kSourceNameOffset], 'O');
    EXPECT_EQ(packet[kSourceNameOffset + 1], 'H');
    EXPECT_EQ(packet[kSourceNameOffset + 2], 'S');
    for (std::size_t i = 3; i < 64; ++i) {
        EXPECT_EQ(packet[kSourceNameOffset + i], 0x00) << "byte " << i;
    }
}

TEST(SacnPacket, SourceNameIsTruncatedTo63Characters)
{
    const std::string long_name(70, 'x');
    const auto packet = build_data_packet(1, 0, test_pattern(), test_cid(), long_name);

    ASSERT_EQ(packet.size(), kSacnPacketSize);
    for (std::size_t i = 0; i < 63; ++i) {
        EXPECT_EQ(packet[kSourceNameOffset + i], 'x') << "byte " << i;
    }
    EXPECT_EQ(packet[kSourceNameOffset + 63], 0x00); // NUL garantizado
}

TEST(SacnSender, SequenceIncrementsBetweenPackets)
{
    SacnSender sender("127.0.0.1", 5555, test_cid(), "OHS");
    EXPECT_EQ(sender.last_sequence(), 0);

    static_cast<void>(sender.send_universe(1, test_pattern()));
    const auto first = sender.last_sequence();
    static_cast<void>(sender.send_universe(1, test_pattern()));
    const auto second = sender.last_sequence();

    EXPECT_EQ(first, 1);
    EXPECT_EQ(second, 2);
}

// 256 envíos: la secuencia crece 1..255 y da la vuelta a 0 (wrap natural del
// campo E1.31 de 1 byte, VS-06.4).
TEST(SacnSender, SequenceWrapsAfter255Sends)
{
    SacnSender sender("127.0.0.1", 5555, test_cid(), "OHS");

    for (int i = 1; i <= 255; ++i) {
        static_cast<void>(sender.send_universe(1, test_pattern()));
        ASSERT_EQ(sender.last_sequence(), static_cast<std::uint8_t>(i));
    }

    static_cast<void>(sender.send_universe(1, test_pattern()));
    EXPECT_EQ(sender.last_sequence(), 0);
    static_cast<void>(sender.send_universe(1, test_pattern()));
    EXPECT_EQ(sender.last_sequence(), 1);
}

// Loopback UDP sin hardware: un socket receptor efímero y un SacnSender hacia 127.0.0.1.
TEST(SacnLoopback, SenderReachesLocalReceiver)
{
    UdpSocket receiver;
    ASSERT_TRUE(receiver.bind(0));
    const auto port = receiver.bound_port();
    ASSERT_NE(port, 0);

    SacnSender sender("127.0.0.1", port, test_cid(), "OHS Test");
    ASSERT_TRUE(sender.send_universe(1, test_pattern()));

    std::array<std::uint8_t, 2048> buffer{};
    const auto received = receiver.receive(buffer.data(), buffer.size(), 2000);
    ASSERT_TRUE(received.has_value()) << "sin paquete en 2 s (error " << received.error() << ")";
    ASSERT_EQ(*received, kSacnPacketSize);

    // Magic "ASC-E1.17", universo 1 y canal 1 tal como se enviaron.
    EXPECT_EQ(buffer[kAcnIdOffset], 0x41);
    EXPECT_EQ(buffer[kAcnIdOffset + 8], 0x37);
    EXPECT_EQ(buffer[kUniverseOffset + 1], 0x01);
    EXPECT_EQ(buffer[kPropertyValueOffset + 1], 255);
}
