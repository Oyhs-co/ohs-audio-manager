#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>

namespace ohs::lighting {

// Socket UDP envolvente multiplataforma (winsock2 en Windows, POSIX en Linux).
// Sin excepciones: las operaciones fallidas devuelven false o std::expected con
// el código de error del sistema (WSAGetLastError / errno) como int.
class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();

    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    // Asocia el socket a un puerto local (para receptores); 0 = efímero.
    [[nodiscard]] bool bind(std::uint16_t port);

    // Puerto local real tras un bind() correcto; 0 si el socket no está asociado.
    [[nodiscard]] std::uint16_t bound_port() const noexcept;

    // Envía un datagrama al host indicado (resuelve nombres IPv4 con getaddrinfo).
    [[nodiscard]] std::expected<std::size_t, int>
    send_to(const std::string& host, std::uint16_t port, const std::uint8_t* data, std::size_t size);

    // Recibe un datagrama con timeout en ms mediante select(); devuelve 0 si expira
    // sin datos. timeout_ms negativo bloquea sin límite.
    [[nodiscard]] std::expected<std::size_t, int>
    receive(std::uint8_t* buffer, std::size_t size, int timeout_ms);

private:
#ifdef _WIN32
    using native_handle_t = std::uintptr_t; // SOCKET, sin incluir windows.h aquí
    static constexpr native_handle_t kInvalid = ~static_cast<native_handle_t>(0);
#else
    using native_handle_t = int;
    static constexpr native_handle_t kInvalid = -1;
#endif

    native_handle_t handle_{kInvalid};
    std::uint16_t bound_port_{0};
};

} // namespace ohs::lighting
