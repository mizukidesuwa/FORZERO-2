#pragma once
// Production Winsock2/POSIX TCP transport and steady_clock adapters used only by friends.cpp.
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "online/friends_port.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace forzero::lan {

#ifdef _WIN32
using Handle = SOCKET;
constexpr Handle invalid = INVALID_SOCKET;
inline bool network_ready() {
    struct Winsock {
        WSADATA data;
        bool ok = WSAStartup(MAKEWORD(2,2),&data)==0;
        ~Winsock() { if (ok) WSACleanup(); }
    };
    static Winsock winsock;
    return winsock.ok;
}
inline void close_socket(Handle fd) { closesocket(fd); }
inline bool pending() {
    const auto code=WSAGetLastError();
    return code==WSAEWOULDBLOCK || code==WSAEINPROGRESS;
}
inline bool nonblocking(Handle fd) {
    u_long mode=1;
    return !ioctlsocket(fd,FIONBIO,&mode);
}
#else
using Handle = int;
constexpr Handle invalid = -1;
inline bool network_ready() { return true; }
inline void close_socket(Handle fd) { ::close(fd); }
inline bool pending() { return errno==EAGAIN || errno==EWOULDBLOCK || errno==EINPROGRESS || errno==EINTR; }
inline bool nonblocking(Handle fd) {
    return fcntl(fd,F_SETFL,fcntl(fd,F_GETFL,0)|O_NONBLOCK)==0;
}
#endif

inline bool local(in_addr addr) {
    auto n = ntohl(addr.s_addr);
    return (n>>24)==127 || (n>>24)==10 || (n>>20)==0xac1 || (n>>16)==0xc0a8 || (n>>16)==0xa9fe;
}

inline std::vector<std::string> interfaces() {
    std::vector<std::string> result{"127.0.0.1"};
    if (!network_ready()) return result;
    auto add=[&](sockaddr* addr) {
        if (!addr || addr->sa_family!=AF_INET) return;
        auto ip=reinterpret_cast<sockaddr_in*>(addr)->sin_addr;
        char buf[INET_ADDRSTRLEN]{};
        if (local(ip) && inet_ntop(AF_INET,&ip,buf,sizeof(buf)) &&
            std::find(result.begin(),result.end(),buf)==result.end()) result.emplace_back(buf);
    };
#ifdef _WIN32
    ULONG bytes=0;
    const auto flags=GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER;
    if (GetAdaptersAddresses(AF_INET,flags,nullptr,nullptr,&bytes)==ERROR_BUFFER_OVERFLOW) {
        std::vector<unsigned char> data(bytes);
        auto adapters=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());
        if (GetAdaptersAddresses(AF_INET,flags,nullptr,adapters,&bytes)==NO_ERROR)
            for (auto p=adapters;p;p=p->Next) if (p->OperStatus==IfOperStatusUp)
                for (auto a=p->FirstUnicastAddress;a;a=a->Next) add(a->Address.lpSockaddr);
    }
#else
    ifaddrs* list=nullptr;
    if (!getifaddrs(&list)) {
        for (auto p=list;p;p=p->ifa_next) add(p->ifa_addr);
        freeifaddrs(list);
    }
#endif
    return result;
}

struct Socket {
    Handle fd=invalid;
    Socket() = default;
    Socket(const Socket&)=delete;
    Socket& operator=(const Socket&)=delete;
    Socket(Socket&& other) noexcept : fd(std::exchange(other.fd,invalid)) {}
    Socket& operator=(Socket&& other) noexcept {
        if (this!=&other) {
            reset();
            fd=std::exchange(other.fd,invalid);
        }
        return *this;
    }
    ~Socket() { reset(); }
    void reset() {
        if (fd!=invalid) close_socket(std::exchange(fd,invalid));
    }
    bool open(Handle accepted=invalid) {
        reset();
        fd=accepted==invalid ? ::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP) : accepted;
        if (fd==invalid || !nonblocking(fd)) { reset(); return false; }
#if defined(SO_NOSIGPIPE)
        int on=1;
        setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&on,sizeof(on));
#endif
        int one=1;
        setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&one),sizeof(one));
        return true;
    }
};

class TcpConnection final : public FriendsConnection {
public:
    TcpConnection(Socket sock, bool connecting)
        : sock_(std::move(sock)), connecting_(connecting) {}

    ConnectStatus poll_connect() override {
        if (!connecting_) return ConnectStatus::Connected;
        if (sock_.fd==invalid) return ConnectStatus::Failed;
        fd_set write,error;
        FD_ZERO(&write);
        FD_ZERO(&error);
        FD_SET(sock_.fd,&write);
        FD_SET(sock_.fd,&error);
        timeval wait{};
        const int n=::select(int(sock_.fd+1),nullptr,&write,&error,&wait);
        if (n<0 || FD_ISSET(sock_.fd,&error)) return ConnectStatus::Failed;
        if (n>0) {
            int status=0;
            socklen_t len=sizeof(status);
            if (getsockopt(sock_.fd,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&status),&len) || status)
                return ConnectStatus::Failed;
            connecting_=false;
            return ConnectStatus::Connected;
        }
        return ConnectStatus::Pending;
    }

    IoStatus send_bytes(const char* data, size_t size, size_t& written) override {
        written=0;
        if (sock_.fd==invalid) return IoStatus::Closed;
        if (size==0) return IoStatus::Ok;
#ifdef MSG_NOSIGNAL
        constexpr int flags=MSG_NOSIGNAL;
#else
        constexpr int flags=0;
#endif
        const int chunk=static_cast<int>(std::min<size_t>(size,size_t(std::numeric_limits<int>::max())));
        const int count=static_cast<int>(::send(sock_.fd,data,chunk,flags));
        if (count>0) {
            written=static_cast<size_t>(count);
            return IoStatus::Ok;
        }
        if (count<0 && pending()) return IoStatus::WouldBlock;
        return IoStatus::Closed;
    }

    IoStatus recv_bytes(char* data, size_t size, size_t& read) override {
        read=0;
        if (sock_.fd==invalid) return IoStatus::Closed;
        const int chunk=static_cast<int>(std::min<size_t>(size,size_t(std::numeric_limits<int>::max())));
        const int n=static_cast<int>(::recv(sock_.fd,data,chunk,0));
        if (n>0) {
            read=static_cast<size_t>(n);
            return IoStatus::Ok;
        }
        if (n<0 && pending()) return IoStatus::WouldBlock;
        return IoStatus::Closed;
    }

    void shutdown_write() override {
        if (sock_.fd==invalid) return;
#ifdef _WIN32
        ::shutdown(sock_.fd,SD_SEND);
#else
        ::shutdown(sock_.fd,SHUT_WR);
#endif
    }

private:
    Socket sock_;
    bool connecting_=false;
};

class TcpListener final : public FriendsListener {
public:
    explicit TcpListener(Socket sock) : sock_(std::move(sock)) {}

    std::unique_ptr<FriendsConnection> accept() override {
        if (sock_.fd==invalid) return nullptr;
        sockaddr_in addr{};
        socklen_t len=sizeof(addr);
        const auto fd=::accept(sock_.fd,reinterpret_cast<sockaddr*>(&addr),&len);
        if (fd==invalid) return nullptr;
        if (!local(addr.sin_addr)) {
            close_socket(fd);
            return nullptr;
        }
        Socket peer;
        if (!peer.open(fd)) return nullptr;
        return std::make_unique<TcpConnection>(std::move(peer),false);
    }

private:
    Socket sock_;
};

class TcpFriendsTransport final : public FriendsTransport {
public:
    std::vector<std::string> local_addresses() const override {
        return interfaces();
    }

    std::unique_ptr<FriendsListener> listen(const std::string& ip,
                                            std::uint16_t port,
                                            std::uint16_t& bound_port) override {
        sockaddr_in addr{};
        addr.sin_family=AF_INET;
        addr.sin_port=htons(port);
        if (!network_ready() || inet_pton(AF_INET,ip.c_str(),&addr.sin_addr)!=1 || !local(addr.sin_addr))
            return nullptr;
        Socket sock;
        auto* ptr=reinterpret_cast<sockaddr*>(&addr);
        socklen_t len=sizeof(addr);
        if (!sock.open() || ::bind(sock.fd,ptr,len)!=0 || ::getsockname(sock.fd,ptr,&len)!=0 ||
            ::listen(sock.fd,4)!=0)
            return nullptr;
        bound_port=ntohs(addr.sin_port);
        return std::make_unique<TcpListener>(std::move(sock));
    }

    std::unique_ptr<FriendsConnection> dial(const std::string& ip, std::uint16_t port) override {
        sockaddr_in addr{};
        addr.sin_family=AF_INET;
        addr.sin_port=htons(port);
        if (!network_ready() || inet_pton(AF_INET,ip.c_str(),&addr.sin_addr)!=1 || !local(addr.sin_addr))
            return nullptr;
        Socket sock;
        if (!sock.open()) return nullptr;
        const bool connecting=::connect(sock.fd,reinterpret_cast<const sockaddr*>(&addr),sizeof(addr))!=0;
        if (connecting && !pending()) return nullptr;
        return std::make_unique<TcpConnection>(std::move(sock),connecting);
    }
};

class SteadyFriendsClock final : public FriendsClock {
public:
    FriendsTime now() const override { return std::chrono::steady_clock::now(); }
};

inline std::shared_ptr<FriendsTransport> make_tcp_transport() {
    static auto transport=std::make_shared<TcpFriendsTransport>();
    return transport;
}

inline std::shared_ptr<FriendsClock> make_steady_clock() {
    static auto clock=std::make_shared<SteadyFriendsClock>();
    return clock;
}

} // namespace forzero::lan
