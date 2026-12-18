#ifndef AKIRA_NETWORK_SOCKET_HPP
#define AKIRA_NETWORK_SOCKET_HPP

#include <cerrno>
#include <expected>
#include <optional>
#include <utility>

#include <sys/socket.h>
#include <unistd.h>

namespace akira::network {

class Socket {
public:
    static auto open(int domain, int type, int protocol) -> std::expected<Socket, int>
    {
        const int descriptor = ::socket(domain, type, protocol);
        if (descriptor < 0)
            return std::unexpected(errno);
        return Socket(descriptor);
    }

    static auto adopt(int descriptor) -> std::optional<Socket>
    {
        if (descriptor < 0)
            return std::nullopt;
        return Socket(descriptor);
    }

    Socket(Socket&& other) noexcept
        : held(std::exchange(other.held, -1))
    {
    }

    Socket& operator=(Socket&& other) noexcept
    {
        if (this != &other)
        {
            close();
            held = std::exchange(other.held, -1);
        }
        return *this;
    }

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    ~Socket() { close(); }

    auto descriptor() const noexcept -> int { return held; }

private:
    explicit Socket(int descriptor) noexcept
        : held(descriptor)
    {
    }

    void close() noexcept
    {
        if (held >= 0)
            ::close(std::exchange(held, -1));
    }

    int held = -1;
};

}

#endif
