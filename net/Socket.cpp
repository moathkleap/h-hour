#include "Socket.h"
#include <algorithm>
#include <cstring>
#include <random>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace net {
namespace {
#ifdef _WIN32
using Native = SOCKET;
struct Library { Library() { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); } };
void ready() { static Library once; }
bool later() { const int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
void shut(Native s) { closesocket(s); }
bool calm(Native s) { u_long on = 1; return ioctlsocket(s, FIONBIO, &on) == 0; }
constexpr int kFlags = 0;
#else
using Native = int;
void ready() {}
bool later() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR; }
void shut(Native s) { ::close(s); }
bool calm(Native s) { return fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK) == 0; }
constexpr int kFlags = MSG_NOSIGNAL;
#endif
Native native(Handle h) { return static_cast<Native>(h); }
void set(Native s, int level, int name, int value) { setsockopt(s, level, name, reinterpret_cast<const char*>(&value), sizeof value); }
void prepare(Native s) { set(s, IPPROTO_TCP, TCP_NODELAY, 1); set(s, SOL_SOCKET, SO_KEEPALIVE, 1); calm(s); }
std::string text(const sockaddr* a, socklen_t n, bool port) {
    char host[128] = {}, service[16] = {};
    if (getnameinfo(a, n, host, sizeof host, service, sizeof service, NI_NUMERICHOST | NI_NUMERICSERV) != 0) return "";
    std::string h = host;
    if (h.rfind("::ffff:", 0) == 0) h = h.substr(7);
    return port ? h + " " + service : h;
}
}  // namespace

void Socket::close() { if (h_ != kNone) shut(native(h_)); h_ = kNone; }

Socket Socket::listen(uint16_t port, bool local, std::string& error) {
    ready();
    // One socket for both generations of addresses; where the newer one is switched off, the older one alone.
    for (const int family : {AF_INET6, AF_INET}) {
        if (local && family == AF_INET6) continue;
        const Native s = ::socket(family, SOCK_STREAM, 0);
        if (static_cast<Handle>(s) == kNone) continue;
        Socket own(static_cast<Handle>(s));
#ifdef _WIN32
        set(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1);
#else
        set(s, SOL_SOCKET, SO_REUSEADDR, 1);
#endif
        int bound = -1;
        if (family == AF_INET6) {
            set(s, IPPROTO_IPV6, IPV6_V6ONLY, 0);
            sockaddr_in6 a{};
            a.sin6_family = AF_INET6;
            a.sin6_port = htons(port);
            bound = ::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
        } else {
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_port = htons(port);
            a.sin_addr.s_addr = htonl(local ? INADDR_LOOPBACK : INADDR_ANY);
            bound = ::bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a);
        }
        if (bound == 0 && ::listen(s, 16) == 0 && calm(s)) return own;
    }
    error = "port " + std::to_string(port) + " is taken or not allowed";
    return {};
}

uint16_t Socket::port() const {
    sockaddr_storage a{};
    socklen_t n = sizeof a;
    if (getsockname(native(h_), reinterpret_cast<sockaddr*>(&a), &n) != 0) return 0;
    return ntohs(a.ss_family == AF_INET6 ? reinterpret_cast<sockaddr_in6*>(&a)->sin6_port : reinterpret_cast<sockaddr_in*>(&a)->sin_port);
}

Socket Socket::accept(std::string& from) const {
    sockaddr_storage a{};
    socklen_t n = sizeof a;
    const Native s = ::accept(native(h_), reinterpret_cast<sockaddr*>(&a), &n);
    if (static_cast<Handle>(s) == kNone) return {};
    prepare(s);
    // One household has a whole range of the newer addresses: the first half tells them apart.
    if (a.ss_family == AF_INET6) {
        in6_addr& six = reinterpret_cast<sockaddr_in6*>(&a)->sin6_addr;
        if (!IN6_IS_ADDR_V4MAPPED(&six)) std::memset(reinterpret_cast<char*>(&six) + 8, 0, 8);
    }
    from = text(reinterpret_cast<sockaddr*>(&a), n, false);
    return Socket(static_cast<Handle>(s));
}

std::string resolve(const std::string& host, uint16_t port) {
    ready();
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_UNSPEC;
    want.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &want, &found) != 0 || !found) return "";
    const addrinfo* pick = found;
    for (const addrinfo* a = found; a; a = a->ai_next) if (a->ai_family == AF_INET) { pick = a; break; }
    const std::string s = text(pick->ai_addr, static_cast<socklen_t>(pick->ai_addrlen), true);
    freeaddrinfo(found);
    return s;
}

Socket Socket::connect(const std::string& address, std::string& error) {
    ready();
    const size_t cut = address.find(' ');
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_UNSPEC;
    want.ai_socktype = SOCK_STREAM;
    want.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
    if (cut == std::string::npos || getaddrinfo(address.substr(0, cut).c_str(), address.substr(cut + 1).c_str(), &want, &found) != 0 || !found) { error = "bad address"; return {}; }
    const Native s = ::socket(found->ai_family, SOCK_STREAM, 0);
    Socket own(static_cast<Handle>(s));
    if (own.open()) {
        prepare(s);
        if (::connect(s, found->ai_addr, static_cast<socklen_t>(found->ai_addrlen)) != 0 && !later()) own.close();
    }
    freeaddrinfo(found);
    if (!own.open()) error = "no connection";
    return own;
}

Socket::State Socket::state() const {
    if (!open()) return State::Failed;
    fd_set out, bad;
    FD_ZERO(&out); FD_ZERO(&bad);
    FD_SET(native(h_), &out); FD_SET(native(h_), &bad);
    timeval none{0, 0};
    if (select(static_cast<int>(h_) + 1, nullptr, &out, &bad, &none) < 0) return State::Failed;
    int e = 0;
    socklen_t n = sizeof e;
    getsockopt(native(h_), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&e), &n);
    if (e || FD_ISSET(native(h_), &bad)) return State::Failed;
    return FD_ISSET(native(h_), &out) ? State::Ready : State::Waiting;
}

int Socket::read(char* to, int most) const {
    const auto n = ::recv(native(h_), to, static_cast<size_t>(most) & 0x7FFFFFFF, 0);
    return n > 0 ? static_cast<int>(n) : n < 0 && later() ? 0 : -1;
}
int Socket::write(const char* from, int count) const {
    const auto n = ::send(native(h_), from, static_cast<size_t>(count) & 0x7FFFFFFF, kFlags);
    return n > 0 ? static_cast<int>(n) : n < 0 && later() ? 0 : -1;
}

std::vector<std::string> ownAddresses() {
    ready();
    std::vector<std::string> v;
    const auto add = [&](const std::string& s) { if (!s.empty() && s.rfind("127.", 0) != 0 && s.rfind("169.254.", 0) != 0 && std::find(v.begin(), v.end(), s) == v.end()) v.push_back(s); };
    // The address this computer would use to go out comes first. Nothing is sent for this.
    const Native s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (static_cast<Handle>(s) != kNone) {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(9);
        a.sin_addr.s_addr = htonl(0xC0000201);  // 192.0.2.1, reserved for documentation
        socklen_t n = sizeof a;
        if (::connect(s, reinterpret_cast<sockaddr*>(&a), n) == 0 && getsockname(s, reinterpret_cast<sockaddr*>(&a), &n) == 0) add(text(reinterpret_cast<sockaddr*>(&a), n, false));
        shut(s);
    }
#ifdef _WIN32
    char name[256] = {};
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_INET;
    if (gethostname(name, sizeof name - 1) == 0 && getaddrinfo(name, nullptr, &want, &found) == 0) {
        for (const addrinfo* a = found; a; a = a->ai_next) add(text(a->ai_addr, static_cast<socklen_t>(a->ai_addrlen), false));
        freeaddrinfo(found);
    }
#else
    ifaddrs* all = nullptr;
    if (getifaddrs(&all) == 0) {
        for (const ifaddrs* i = all; i; i = i->ifa_next) if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_UP)) add(text(i->ifa_addr, sizeof(sockaddr_in), false));
        freeifaddrs(all);
    }
#endif
    return v;
}

bool wait(const std::vector<Handle>& any, int milliseconds) {
#ifdef _WIN32
    std::vector<WSAPOLLFD> p;
    for (Handle h : any) p.push_back({native(h), POLLRDNORM, 0});
    if (p.empty()) { Sleep(static_cast<DWORD>(milliseconds)); return false; }
    return WSAPoll(p.data(), static_cast<ULONG>(p.size()), milliseconds) > 0;
#else
    std::vector<pollfd> p;
    for (Handle h : any) p.push_back({native(h), POLLIN, 0});
    return poll(p.data(), p.size(), milliseconds) > 0;
#endif
}

uint64_t secret() {
    std::random_device d;  // the system's own source of randomness, not a sequence
    return static_cast<uint64_t>(d()) << 32 | d();
}

// ------------------------------------------------------------------------------------ messages

void Link::send(uint8_t kind, std::string_view content) {
    const uint32_t n = static_cast<uint32_t>(content.size() + 1);
    out_.append(reinterpret_cast<const char*>(&n), sizeof n);
    out_ += static_cast<char>(kind);
    out_ += content;
}

bool Link::pump() {
    if (broken_ || !socket.open()) return false;
    while (sent_ < out_.size()) {
        const int n = socket.write(out_.data() + sent_, static_cast<int>(std::min<size_t>(out_.size() - sent_, 1 << 16)));
        if (n < 0) { broken_ = true; break; }
        if (n == 0) break;
        sent_ += static_cast<size_t>(n);
        delivered += static_cast<uint64_t>(n);
    }
    if (sent_ == out_.size()) { out_.clear(); sent_ = 0; }
    else if (sent_ > 1 << 20) { out_.erase(0, sent_); sent_ = 0; }
    char part[1 << 14];
    // What is not read yet stays with the system, so nobody can fill this memory.
    while (!broken_ && in_.size() - read_ < largest_ + 8) {
        const int n = socket.read(part, sizeof part);
        if (n < 0) broken_ = true;
        if (n <= 0) break;
        in_.append(part, static_cast<size_t>(n));
        received += static_cast<uint64_t>(n);
    }
    return !broken_ || in_.size() > read_;  // the last messages are still to be read
}

bool Link::next(uint8_t& kind, std::string& content) {
    uint32_t n = 0;
    if (in_.size() - read_ < sizeof n + 1) { if (broken_) { in_.clear(); read_ = 0; } return false; }
    std::memcpy(&n, in_.data() + read_, sizeof n);
    if (n == 0 || n > largest_) { broken_ = true; in_.clear(); read_ = 0; return false; }
    if (in_.size() - read_ < sizeof n + n) { if (broken_) { in_.clear(); read_ = 0; } return false; }
    kind = static_cast<uint8_t>(in_[read_ + sizeof n]);
    content.assign(in_, read_ + sizeof n + 1, n - 1);
    read_ += sizeof n + n;
    if (read_ == in_.size()) { in_.clear(); read_ = 0; }
    else if (read_ > 1 << 16) { in_.erase(0, read_); read_ = 0; }
    return true;
}

}  // namespace net
