#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace forzero {

using FriendsTime = std::chrono::steady_clock::time_point;

struct FriendsClock {
    virtual ~FriendsClock() = default;
    virtual FriendsTime now() const = 0;
};

struct FriendsConnection {
    enum class ConnectStatus { Pending, Connected, Failed };
    enum class IoStatus { Ok, WouldBlock, Closed };

    virtual ~FriendsConnection() = default;
    virtual ConnectStatus poll_connect() = 0;
    virtual IoStatus send_bytes(const char* data, size_t size, size_t& written) = 0;
    virtual IoStatus recv_bytes(char* data, size_t size, size_t& read) = 0;
    virtual void shutdown_write() = 0;
};

struct FriendsListener {
    virtual ~FriendsListener() = default;
    virtual std::unique_ptr<FriendsConnection> accept() = 0;
};

struct FriendsTransport {
    virtual ~FriendsTransport() = default;
    virtual std::vector<std::string> local_addresses() const = 0;
    virtual std::unique_ptr<FriendsListener> listen(const std::string& ip,
                                                    std::uint16_t port,
                                                    std::uint16_t& bound_port) = 0;
    virtual std::unique_ptr<FriendsConnection> dial(const std::string& ip, std::uint16_t port) = 0;
};

} // namespace forzero
