#include "ohs/lighting/udp_socket.hpp"

#include <mutex>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace ohs::lighting {
namespace {

#ifdef _WIN32

SOCKET as_native(std::uintptr_t handle)
{
    return static_cast<SOCKET>(handle);
}

using socket_size_t = int; // las APIs de Winsock toman la longitud como int

int last_error()
{
    return WSAGetLastError();
}

std::mutex& wsa_mutex()
{
    static std::mutex m;
    return m;
}

int wsa_refcount = 0;

#else

int as_native(int handle)
{
    return handle;
}

using socket_size_t = std::size_t;

int last_error()
{
    return errno;
}

#endif

} // namespace

UdpSocket::UdpSocket()
{
#ifdef _WIN32
    {
        const std::lock_guard lock(wsa_mutex());
        if (wsa_refcount++ == 0) {
            WSADATA data{};
            if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
                --wsa_refcount; // restaurar: no hay referencia que liberar
                return;         // el socket queda inválido y las operaciones fallarán
            }
        }
    }
    handle_ = static_cast<native_handle_t>(::socket(AF_INET, SOCK_DGRAM, 0));
#else
    handle_ = ::socket(AF_INET, SOCK_DGRAM, 0);
#endif
}

UdpSocket::~UdpSocket()
{
#ifdef _WIN32
    if (handle_ != kInvalid) {
        ::closesocket(as_native(handle_));
    }
    const std::lock_guard lock(wsa_mutex());
    if (wsa_refcount > 0 && --wsa_refcount == 0) {
        ::WSACleanup();
    }
#else
    if (handle_ != kInvalid) {
        ::close(handle_);
    }
#endif
}

bool UdpSocket::bind(std::uint16_t port)
{
    if (handle_ == kInvalid) {
        return false;
    }

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (::bind(as_native(handle_), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        return false;
    }

    // Puerto real (relevante cuando se pidió uno efímero).
    sockaddr_in actual{};
    socklen_t length = sizeof(actual);
    if (::getsockname(as_native(handle_), reinterpret_cast<sockaddr*>(&actual), &length) == 0) {
        bound_port_ = ntohs(actual.sin_port);
    }
    return true;
}

std::uint16_t UdpSocket::bound_port() const noexcept
{
    return bound_port_;
}

std::expected<std::size_t, int>
UdpSocket::send_to(const std::string& host, std::uint16_t port, const std::uint8_t* data, std::size_t size)
{
    if (handle_ == kInvalid) {
        return std::unexpected(0); // sin socket: 0 no colisiona con códigos del sistema
    }

    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* result = nullptr;
    const std::string port_string = std::to_string(port);
    const int gai_error = ::getaddrinfo(host.c_str(), port_string.c_str(), &hints, &result);
    if (gai_error != 0) {
#ifdef _WIN32
        return std::unexpected(gai_error); // getaddrinfo devuelve códigos compatibles con WSAGetLastError
#else
        return std::unexpected(gai_error == EAI_SYSTEM ? errno : gai_error);
#endif
    }

    const auto sent = ::sendto(as_native(handle_), reinterpret_cast<const char*>(data),
                               static_cast<socket_size_t>(size), 0, result->ai_addr,
                               static_cast<socklen_t>(result->ai_addrlen));
    ::freeaddrinfo(result);
    if (sent < 0) {
        return std::unexpected(last_error());
    }
    return static_cast<std::size_t>(sent);
}

std::expected<std::size_t, int>
UdpSocket::receive(std::uint8_t* buffer, std::size_t size, int timeout_ms)
{
    if (handle_ == kInvalid) {
        return std::unexpected(0); // sin socket: 0 no colisiona con códigos del sistema
    }

    timeval timeout{};
    timeval* timeout_ptr = nullptr;
    if (timeout_ms >= 0) {
        timeout.tv_sec = timeout_ms / 1000;
        timeout.tv_usec = (timeout_ms % 1000) * 1000;
        timeout_ptr = &timeout;
    }

    fd_set read_set;
    FD_ZERO(&read_set);
#ifdef _WIN32
    FD_SET(as_native(handle_), &read_set);
    const int ready = ::select(0, &read_set, nullptr, nullptr, timeout_ptr);
#else
    FD_SET(handle_, &read_set);
    const int ready = ::select(handle_ + 1, &read_set, nullptr, nullptr, timeout_ptr);
#endif
    if (ready == 0) {
        return 0; // timeout
    }
    if (ready < 0) {
        return std::unexpected(last_error());
    }

    sockaddr_in from{};
    socklen_t from_length = sizeof(from);
    const auto received = ::recvfrom(as_native(handle_), reinterpret_cast<char*>(buffer),
                                     static_cast<socket_size_t>(size), 0,
                                     reinterpret_cast<sockaddr*>(&from), &from_length);
    if (received < 0) {
        return std::unexpected(last_error());
    }
    return static_cast<std::size_t>(received);
}

} // namespace ohs::lighting
