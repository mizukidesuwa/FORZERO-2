#pragma once
// Nonblocking, bounded line transport used only by friends.cpp.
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
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace forzero::lan {

using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
inline double ms(Time t, Time first) {
    return std::chrono::duration<double,std::milli>(t-first).count();
}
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
inline void close_socket(Handle fd) { close(fd); }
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

struct Endpoint {
    sockaddr_in addr{};
    std::string code;

    bool set(const std::string& ip,int port) {
        addr.sin_family=AF_INET;
        addr.sin_port=htons(static_cast<unsigned short>(port));
        return network_ready() && inet_pton(AF_INET,ip.c_str(),&addr.sin_addr)==1 && local(addr.sin_addr);
    }
    bool parse(std::string s) {
        while (!s.empty() && (s.back()=='\r' || s.back()=='\n' || s.back()==' ')) s.pop_back();
        if (!s.starts_with("FZ2-1 ") || s.size()>64) return false;
        auto split=s.find(':',6), hash=s.find('#',split);
        if (hash==s.npos || hash+9!=s.size()) return false;
        code=s.substr(hash+1);
        int port=0;
        auto [ptr,error]=std::from_chars(s.data()+split+1,s.data()+hash,port);
        return error==std::errc{} && ptr==s.data()+hash && port>=1024 && port<=65535
            && code.find_first_not_of("ABCDEFGHJKLMNPQRSTUVWXYZ23456789")==code.npos
            && set(s.substr(6,split-6),port);
    }
    std::string text() const {
        char ip[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET,&addr.sin_addr,ip,sizeof(ip));
        return "FZ2-1 "+std::string(ip)+":"+std::to_string(ntohs(addr.sin_port))+"#"+code;
    }
};

struct Socket {
    Handle fd=invalid;
    Socket() = default;
    Socket(const Socket&)=delete;
    Socket& operator=(const Socket&)=delete;
    ~Socket() { reset(); }
    void reset() {
        if (fd!=invalid) close_socket(std::exchange(fd,invalid));
    }
    bool open(Handle accepted=invalid) {
        reset();
        fd=accepted==invalid ? socket(AF_INET,SOCK_STREAM,IPPROTO_TCP) : accepted;
        if (fd==invalid || !nonblocking(fd)) { reset(); return false; }
#if defined(SO_NOSIGPIPE)
        int on=1;
        setsockopt(fd,SOL_SOCKET,SO_NOSIGPIPE,&on,sizeof(on));
#endif
        int one=1;
        setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&one),sizeof(one));
        return true;
    }
    bool listen_at(Endpoint& endpoint) {
        auto ptr=reinterpret_cast<sockaddr*>(&endpoint.addr);
        socklen_t len=sizeof(endpoint.addr);
        return open() && !bind(fd,ptr,len) && !getsockname(fd,ptr,&len) && !listen(fd,4);
    }
};

struct Link : Socket {
    // A single compact, validated skin spec per seat before a race.
    static constexpr size_t skin_line=131072+16, max_queue=4*skin_line+65536;
    int seat=-1;
    bool connecting=false,waiting_map=false;
    std::string rx,tx;
    Time last=Clock::now();

    bool dial(const Endpoint& endpoint) {
        if (!open()) return false;
        connecting=connect(fd,reinterpret_cast<const sockaddr*>(&endpoint.addr),sizeof(endpoint.addr))!=0;
        return !connecting || pending();
    }
    bool connected() {
        if (!connecting) return true;
        fd_set write,error;
        FD_ZERO(&write);
        FD_ZERO(&error);
        FD_SET(fd,&write);
        FD_SET(fd,&error);
        timeval wait{};
        const int n=select(int(fd+1),nullptr,&write,&error,&wait);
        if (n<0 || FD_ISSET(fd,&error)) return false;
        if (n>0) {
            int status=0;
            socklen_t len=sizeof(status);
            if (getsockopt(fd,SOL_SOCKET,SO_ERROR,reinterpret_cast<char*>(&status),&len) || status) return false;
            connecting=false;
        }
        return true;
    }
    void queue(const std::string& line, bool pose=false) {
        if (pose && tx.size()>=4096) return;
        if (tx.size()<max_queue) tx+=line+'\n';
    }
    bool flush() {
        if (tx.size()>=max_queue) return false;
        if (connecting || tx.empty()) return true;
#ifdef MSG_NOSIGNAL
        constexpr int flags=MSG_NOSIGNAL;
#else
        constexpr int flags=0;
#endif
        int count=static_cast<int>(send(fd,tx.data(),int(tx.size()),flags));
        if (count<0) return pending();
        tx.erase(0,count);
        return count!=0;
    }
    // A nonblocking close with unread incoming poses can reset the connection
    // before the other end sees LEAVE/CLOSE. Deliver queued control messages,
    // then let the receiver reach EOF without blocking the render thread.
    bool draining=false;
    bool drain(Time now) {
        if(fd==invalid || ms(now,last)>1500 || !flush()) return true;
        if(!draining && tx.empty()) {
#ifdef _WIN32
            shutdown(fd,SD_SEND);
#else
            shutdown(fd,SHUT_WR);
#endif
            draining=true;
        }
        char discard[4096];
        const int n=int(recv(fd,discard,sizeof(discard),0));
        return n==0 || (n<0 && !pending());
    }
    template<class F> bool pump(Time now,F handle) {
        if (fd==invalid || ms(now,last)>(seat<0 ? 8000 : 15000) || !connected()) return false;
        if (connecting) return true;
        char buffer[16384];
        int n=static_cast<int>(recv(fd,buffer,sizeof(buffer),0));
        if (n==0 || (n<0 && !pending())) return false;
        if (n>0) rx.append(buffer,n);
        if (rx.size()>skin_line+sizeof(buffer)) return false;
        for (int count=0;count<64;++count) {
            auto end=rx.find('\n');
            if (end==rx.npos) break;
            if (end>(rx.starts_with("SKIN ")?skin_line:16384) || !handle(rx.substr(0,end))) return false;
            rx.erase(0,end+1);
            last=now;
        }
        return flush();
    }
};

} // namespace forzero::lan
