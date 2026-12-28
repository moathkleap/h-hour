// The player's end of the connection: the room before the match, and the stream of views during it.
#pragma once
#include <atomic>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include "Protocol.h"
#include "Socket.h"
#include "gc/View.h"

namespace net {

class Client {
public:
    enum class Phase { Idle, Searching, Connecting, Greeting, Lobby, Room, Battle, Lost };
    explicit Client(uint64_t dataHash) : dataHash_(dataHash) {}

    // Then<...>: what to do once the server has said welcome.
    enum class Aim { Create, Join };
    void connect(const std::string& address, const std::string& name, Aim aim, const std::string& code);  // "host" or "host:port"
    void comeBack(const std::string& address, const std::string& name, const std::string& code, uint64_t token);  // into a match left without saying so
    void reconnect();
    const std::string& address() const { return given_; }
    void leave();                       // for good
    void update();                      // to be called often

    Phase phase() const { return phase_; }
    const Room& room() const { return room_; }
    std::optional<Error> trouble;       // the last refusal, for the player to read; the reader clears it
    bool unreachable = false;           // nobody answered at that address
    float ping() const { return ping_; }  // milliseconds

    void place(uint8_t city, uint8_t team) { gc::Archive a; a(city); a(team); ask(Ask::Place, a); }
    void ready(bool on) { gc::Archive a; a(on); ask(Ask::Ready, a); }
    void slot(uint8_t slot, Who who, uint8_t city, uint8_t team) { gc::Archive a; a(slot); a(who); a(city); a(team); ask(Ask::Slot, a); }
    void start() { gc::Archive a; ask(Ask::Start, a); }
    void concede() { gc::Archive a; ask(Ask::Concede, a); }
    void command(gc::Command c) { gc::Archive a; io(a, c); ask(Ask::Command, a); }

    // The battle
    std::optional<Opening> opening;     // set when a match starts or is entered again; whoever builds the mirror clears it
    std::deque<std::string> views;      // ticks not shown yet
    std::vector<gc::Result> refusals;
    struct Report { News what; uint8_t player; };
    std::vector<Report> news;
    uint64_t received() const { return link_ ? link_->received : 0; }

private:
    using Clock = std::chrono::steady_clock;
    void ask(Ask kind, gc::Archive& a) { if (link_) link_->send(static_cast<uint8_t>(kind), a.bytes()); }
    void hear(Tell kind, const std::string& content);
    void lose();

    const uint64_t dataHash_;
    Phase phase_ = Phase::Idle;
    std::unique_ptr<Link> link_;
    struct Search { std::atomic<bool> done{false}; std::string found; };
    std::shared_ptr<Search> search_;
    std::string host_, name_, code_, given_;
    uint16_t port_ = kPort;
    Aim aim_ = Aim::Create;
    bool returning_ = false;
    Room room_;
    float ping_ = 0;
    uint32_t pings_ = 0;
    Clock::time_point since_, pinged_, heard_;
    std::optional<Clock::time_point> begun_;  // when a match was last begun; kept when the connection is made anew
};

}  // namespace net
