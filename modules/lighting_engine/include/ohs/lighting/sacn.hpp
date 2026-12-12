#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ohs/lighting/udp_socket.hpp"

namespace ohs::lighting {

inline constexpr std::size_t kDmxChannels = 512;

// Paquete de datos E1.31 con universo completo (512 slots).
inline constexpr std::size_t kSacnPacketSize = 638;

// Construye un paquete de datos E1.31 para un universo a partir de los 512 canales.
// Todos los campos multi-byte van en big-endian. `sequence` debe incrementarse en
// cada envío; `cid` son los 16 bytes que identifican al emisor; `source_name` se
// trunca a 63 caracteres y se rellena con 0 hasta los 64 bytes del campo.
[[nodiscard]] std::vector<std::uint8_t>
build_data_packet(std::uint16_t universe, std::uint8_t sequence,
                  const std::array<std::uint8_t, kDmxChannels>& dmx,
                  const std::array<std::uint8_t, 16>& cid,
                  const std::string& source_name);

// Emisor sACN unicast hacia un destino fijo (IP del bridge o broadcast;
// multicast fuera de este slice). No lanza excepciones: los fallos de envío
// devuelven false.
class SacnSender {
public:
    SacnSender(std::string host, std::uint16_t port, std::array<std::uint8_t, 16> cid,
               std::string source_name);

    // Envía el universo con secuencia automática creciente (se envuelve en módulo 256).
    // Devuelve true si el datagrama completo se entregó al socket.
    [[nodiscard]] bool send_universe(std::uint16_t universe,
                                     const std::array<std::uint8_t, kDmxChannels>& dmx);

    // Secuencia usada en el último send_universe; 0 si aún no se ha enviado nada.
    [[nodiscard]] std::uint8_t last_sequence() const noexcept;

private:
    std::string host_;
    std::uint16_t port_;
    std::array<std::uint8_t, 16> cid_;
    std::string source_name_;
    UdpSocket socket_;
    // Atómico (VS-06.4): UI y secuencias pueden enviar a la vez. El wrap natural
    // de uint8 (255 → 0) es el comportamiento correcto del campo E1.31.
    std::atomic<std::uint8_t> sequence_{0};
};

} // namespace ohs::lighting
