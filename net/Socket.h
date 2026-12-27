// TCP without blocking, on Windows and on Linux. The system's own headers stay in Socket.cpp.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace net {

using Handle = intptr_t;
constexpr Handle kNone = -1;

class Socket {
public:
    Socket() = default;
    explicit Socket(Handle h) : h_(h) {}
    Socket(Socket&& o) noexcept : h_(o.h_) { o.h_ = kNone; }
    Socket& operator=(Socket&& o) noexcept { if (this != &o) { close(); h_ = o.h_; o.h_ = kNone; } return *this; }
    ~Socket() { close(); }
    bool open() const { return h_ != kNone; }
    void close();
    Handle handle() const { return h_; }

    static Socket listen(uint16_t port, bool local, std::string& error);  // local: only for this computer
    uint16_t port() const;                                                // the one it listens on
    Socket accept(std::string& from) const;                               // not open if nobody is waiting
    static Socket connect(const std::string& address, std::string& error);  // an address from resolve(); the connection may still be under way
    enum class State { Waiting, Ready, Failed };
    State state() const;                                                  // of a connection under way
    // Bytes moved, 0 if there is nothing to do now, -1 if the connection is over.
    int read(char* to, int most) const;
    int write(const char* from, int n) const;

private:
    Handle h_ = kNone;
};

// Asks the network for the address behind a name, which can take seconds. Empty if there is none.
std::string resolve(const std::string& host, uint16_t port);
std::vector<std::string> ownAddresses();  // of this computer, for friends on the same network
bool wait(const std::vector<Handle>& any, int milliseconds);  // until one of them has something to read
uint64_t secret();                        // a random number nobody can guess

// One message after another over a connection: length, kind, content.
class Link {
public:
    explicit Link(Socket s, size_t largest) : socket(std::move(s)), largest_(largest) {}
    void send(uint8_t kind, std::string_view content);
    bool pump();                              // moves bytes both ways; false when the connection is over
    bool next(uint8_t& kind, std::string& content);
    size_t waiting() const { return out_.size() - sent_; }
    uint64_t received = 0, delivered = 0;     // bytes so far
    Socket socket;

private:
    std::string in_, out_;
    size_t read_ = 0, sent_ = 0, largest_;
    bool broken_ = false;
};

}  // namespace net
