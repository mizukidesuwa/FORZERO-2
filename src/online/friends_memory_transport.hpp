#pragma once
// Deterministic in-memory transport hub and controllable virtual clock for testing FriendsRoom.
#include "online/friends_port.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace forzero::friends_test {

class VirtualFriendsClock final : public FriendsClock {
public:
    explicit VirtualFriendsClock(FriendsTime start = FriendsTime{} + std::chrono::hours(1))
        : now_(start) {}

    FriendsTime now() const override { return now_; }

    void advance(std::chrono::milliseconds delta) { now_ += delta; }
    void advance_ms(std::int64_t ms) { now_ += std::chrono::milliseconds(ms); }
    void set(FriendsTime t) { now_ = t; }

private:
    FriendsTime now_;
};

class MemoryNetworkHub : public std::enable_shared_from_this<MemoryNetworkHub> {
public:
    std::vector<std::string> addresses{"127.0.0.1"};
    bool block_dials = false;
    bool drop_traffic = false;
    size_t max_chunk = 0;

    std::shared_ptr<FriendsTransport> make_transport() {
        return std::make_shared<Transport>(shared_from_this());
    }

private:
    struct Pipe {
        std::string buffer;
        bool write_closed = false;
        bool read_closed = false;
    };

    class Connection final : public FriendsConnection {
    public:
        Connection(std::weak_ptr<MemoryNetworkHub> hub,
                   std::shared_ptr<Pipe> tx,
                   std::shared_ptr<Pipe> rx,
                   bool failed = false)
            : hub_(std::move(hub)), tx_(std::move(tx)), rx_(std::move(rx)), failed_(failed) {}

        ~Connection() override {
            if (tx_) tx_->write_closed = true;
            if (rx_) rx_->read_closed = true;
        }

        ConnectStatus poll_connect() override {
            return failed_ ? ConnectStatus::Failed : ConnectStatus::Connected;
        }

        IoStatus send_bytes(const char* data, size_t size, size_t& written) override {
            written = 0;
            if (failed_ || !tx_ || tx_->write_closed || tx_->read_closed) return IoStatus::Closed;
            if (size == 0) return IoStatus::Ok;
            const auto hub = hub_.lock();
            size_t n = size;
            if (hub && hub->max_chunk > 0 && n > hub->max_chunk) n = hub->max_chunk;
            if (!hub || !hub->drop_traffic) tx_->buffer.append(data, n);
            written = n;
            return IoStatus::Ok;
        }

        IoStatus recv_bytes(char* data, size_t size, size_t& read) override {
            read = 0;
            if (failed_ || !rx_) return IoStatus::Closed;
            if (!rx_->buffer.empty()) {
                size_t n = std::min(size, rx_->buffer.size());
                if (const auto hub = hub_.lock(); hub && hub->max_chunk > 0 && n > hub->max_chunk)
                    n = hub->max_chunk;
                std::memcpy(data, rx_->buffer.data(), n);
                rx_->buffer.erase(0, n);
                read = n;
                return IoStatus::Ok;
            }
            if (rx_->write_closed) return IoStatus::Closed;
            return IoStatus::WouldBlock;
        }

        void shutdown_write() override {
            if (tx_) tx_->write_closed = true;
        }

    private:
        std::weak_ptr<MemoryNetworkHub> hub_;
        std::shared_ptr<Pipe> tx_;
        std::shared_ptr<Pipe> rx_;
        bool failed_ = false;
    };

    struct ListenerState {
        std::deque<std::unique_ptr<FriendsConnection>> pending;
    };

    using Key = std::pair<std::string, std::uint16_t>;

    class Listener final : public FriendsListener {
    public:
        Listener(std::weak_ptr<MemoryNetworkHub> hub, Key key, std::shared_ptr<ListenerState> state)
            : hub_(std::move(hub)), key_(std::move(key)), state_(std::move(state)) {}

        ~Listener() override {
            if (const auto hub = hub_.lock()) {
                auto it = hub->listeners_.find(key_);
                if (it != hub->listeners_.end() && it->second == state_) hub->listeners_.erase(it);
            }
            if (state_) state_->pending.clear();
        }

        std::unique_ptr<FriendsConnection> accept() override {
            if (!state_ || state_->pending.empty()) return nullptr;
            auto conn = std::move(state_->pending.front());
            state_->pending.pop_front();
            return conn;
        }

    private:
        std::weak_ptr<MemoryNetworkHub> hub_;
        Key key_;
        std::shared_ptr<ListenerState> state_;
    };

    class Transport final : public FriendsTransport {
    public:
        explicit Transport(std::shared_ptr<MemoryNetworkHub> hub) : hub_(std::move(hub)) {}

        std::vector<std::string> local_addresses() const override {
            return hub_->addresses.empty() ? std::vector<std::string>{"127.0.0.1"} : hub_->addresses;
        }

        std::unique_ptr<FriendsListener> listen(const std::string& ip,
                                                std::uint16_t port,
                                                std::uint16_t& bound_port) override {
            std::uint16_t chosen = port;
            if (chosen == 0) {
                for (int tries = 0; tries < 25000; ++tries) {
                    const std::uint16_t candidate = hub_->next_port_;
                    hub_->next_port_ = hub_->next_port_ >= 65000 ? 40000 : std::uint16_t(hub_->next_port_ + 1);
                    if (!hub_->listeners_.contains({ip, candidate})) {
                        chosen = candidate;
                        break;
                    }
                }
                if (chosen == 0) return nullptr;
            } else if (hub_->listeners_.contains({ip, chosen})) {
                return nullptr;
            }
            auto state = std::make_shared<ListenerState>();
            Key key{ip, chosen};
            hub_->listeners_[key] = state;
            bound_port = chosen;
            return std::make_unique<Listener>(hub_, std::move(key), std::move(state));
        }

        std::unique_ptr<FriendsConnection> dial(const std::string& ip, std::uint16_t port) override {
            if (hub_->block_dials) return std::make_unique<Connection>(hub_, nullptr, nullptr, true);
            const auto it = hub_->listeners_.find({ip, port});
            if (it == hub_->listeners_.end()) return std::make_unique<Connection>(hub_, nullptr, nullptr, true);
            auto c2s = std::make_shared<Pipe>();
            auto s2c = std::make_shared<Pipe>();
            it->second->pending.push_back(std::make_unique<Connection>(hub_, s2c, c2s, false));
            return std::make_unique<Connection>(hub_, c2s, s2c, false);
        }

    private:
        std::shared_ptr<MemoryNetworkHub> hub_;
    };

    std::uint16_t next_port_ = 40000;
    std::map<Key, std::shared_ptr<ListenerState>> listeners_;
};

} // namespace forzero::friends_test
