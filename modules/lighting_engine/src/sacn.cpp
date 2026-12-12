#include "ohs/lighting/sacn.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace ohs::lighting {
namespace {

// Identificador ACN: "ASC-E1.17" (9 bytes ASCII) rellenado con 0 hasta 12 bytes.
constexpr std::size_t kAcnIdentifierSize = 12;
constexpr std::array<std::uint8_t, 9> kAcnIdentifier = {0x41, 0x53, 0x43, 0x2D,
                                                        0x45, 0x31, 0x2E, 0x31, 0x37};
constexpr std::uint8_t kDefaultPriority = 100;

// Longitud de cada capa PDU (incluye sus propios 2 bytes de flags&length).
// DMP: flags(2) + vector(1) + tipo dirección/datos(1) + primera dirección(2)
//      + incremento(2) + recuento(2) + start code(1) + 512 canales.
constexpr std::uint16_t kDmpLayerLength = 2 + 1 + 1 + 2 + 2 + 2 + 1 + 512; // 523
// Framing: flags(2) + vector(4) + nombre(64) + prioridad(1) + universo síncrono(2)
//          + secuencia(1) + opciones(1) + universo(2) + capa DMP.
constexpr std::uint16_t kFramingLayerLength = 2 + 4 + 64 + 1 + 2 + 1 + 1 + 2 + kDmpLayerLength; // 600
// Root: flags(2) + vector(4) + CID(16) + capa framing.
constexpr std::uint16_t kRootLayerLength = 2 + 4 + 16 + kFramingLayerLength; // 622
constexpr std::uint16_t kRootPreambleSize = 16;
static_assert(kRootPreambleSize + kRootLayerLength == kSacnPacketSize);
static_assert(kDmpLayerLength == 523 && kFramingLayerLength == 600 && kRootLayerLength == 622);

void write_u16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
    out.push_back(static_cast<std::uint8_t>(value >> 8));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

void write_u32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    out.push_back(static_cast<std::uint8_t>(value >> 24));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFFu));
    out.push_back(static_cast<std::uint8_t>(value & 0xFFu));
}

// Campo flags&length de una capa: 0x7000 | longitud de la capa en 12 bits.
void write_flags_length(std::vector<std::uint8_t>& out, std::uint16_t layer_length)
{
    write_u16(out, static_cast<std::uint16_t>(0x7000u | (layer_length & 0x0FFFu)));
}

} // namespace

std::vector<std::uint8_t>
build_data_packet(std::uint16_t universe, std::uint8_t sequence,
                  const std::array<std::uint8_t, kDmxChannels>& dmx,
                  const std::array<std::uint8_t, 16>& cid,
                  const std::string& source_name)
{
    std::vector<std::uint8_t> packet;
    packet.reserve(kSacnPacketSize);

    // Capa root.
    write_u16(packet, kRootPreambleSize); // tamaño del preámbulo: 0x0010
    write_u16(packet, 0x0000);            // post-ámbulo
    packet.insert(packet.end(), kAcnIdentifier.begin(), kAcnIdentifier.end());
    packet.insert(packet.end(), kAcnIdentifierSize - kAcnIdentifier.size(), std::uint8_t{0});
    write_flags_length(packet, kRootLayerLength); // 0x7000 | 622
    write_u32(packet, 0x00000004);                // vector root: ROOT_E131_DATA
    packet.insert(packet.end(), cid.begin(), cid.end());

    // Capa framing.
    write_flags_length(packet, kFramingLayerLength); // 0x7000 | 600
    write_u32(packet, 0x00000002);                   // vector framing: E131_DATA_PACKET
    const auto name_size = std::min(source_name.size(), std::size_t{63});
    packet.insert(packet.end(), source_name.begin(),
                  source_name.begin() + static_cast<std::ptrdiff_t>(name_size));
    packet.insert(packet.end(), 64 - name_size, std::uint8_t{0});
    packet.push_back(kDefaultPriority);
    write_u16(packet, 0x0000); // universo de sincronización: ninguno
    packet.push_back(sequence);
    packet.push_back(0x00); // opciones
    write_u16(packet, universe);

    // Capa DMP.
    write_flags_length(packet, kDmpLayerLength); // 0x7000 | 523
    packet.push_back(0x02);                      // vector DMP: SET_PROPERTY
    packet.push_back(0xA1);                      // tipo de dirección y datos
    write_u16(packet, 0x0000);                   // primera dirección de propiedad
    write_u16(packet, 0x0001);                   // incremento de dirección
    write_u16(packet, 0x0201);                   // recuento: start code + 512 canales
    packet.push_back(0x00);                      // start code DMX
    packet.insert(packet.end(), dmx.begin(), dmx.end());

    return packet;
}

SacnSender::SacnSender(std::string host, std::uint16_t port, std::array<std::uint8_t, 16> cid,
                       std::string source_name)
    : host_(std::move(host))
    , port_(port)
    , cid_(std::move(cid))
    , source_name_(std::move(source_name))
{
}

bool SacnSender::send_universe(std::uint16_t universe,
                               const std::array<std::uint8_t, kDmxChannels>& dmx)
{
    // fetch_add y no ++: el contador se comparte entre hilos. Avanza aunque el
    // envío falle: E1.31 exige secuencia estrictamente creciente.
    const auto sequence =
        static_cast<std::uint8_t>(sequence_.fetch_add(1, std::memory_order_relaxed) + 1);
    const auto packet = build_data_packet(universe, sequence, dmx, cid_, source_name_);
    const auto sent = socket_.send_to(host_, port_, packet.data(), packet.size());
    return sent.has_value() && *sent == packet.size();
}

std::uint8_t SacnSender::last_sequence() const noexcept
{
    return sequence_.load(std::memory_order_relaxed);
}

} // namespace ohs::lighting
