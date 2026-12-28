#include "Client.h"
#include <atomic>
#include <cstdlib>
#include <thread>

namespace net {
namespace {
constexpr size_t kViews = 2400, kViewBytes = 32 << 20, kReports = 256;  // what may wait to be shown: two minutes of a battle
}

void Client::connect(const std::string& address, const std::string& name, Aim aim, const std::string& code) {
    given_ = host_ = address;
    port_ = kPort;
    // "host:port", but not the colons of a new-style address.
    if (const size_t c = address.find(':'); c != std::string::npos && address.find(':', c + 1) == std::string::npos) {
        host_ = address.substr(0, c);
        const int p = std::atoi(address.c_str() + c + 1);
        if (p > 0 && p < 65536) port_ = static_cast<uint16_t>(p);
    }
    name_ = name;
    aim_ = aim;
    code_ = code;
    room_ = Room{};
    begun_.reset();  // only here, where the player asks for it: a server can bring about a reconnect()
    reconnect();
}

void Client::comeBack(const std::string& address, const std::string& name, const std::string& code, uint64_t token) {
    connect(address, name, Aim::Join, code);
    room_.code = code;
    room_.token = token;
    returning_ = true;
}

void Client::reconnect() {
    link_.reset();
    returning_ = room_.started && room_.token;
    views.clear();
    refusals.clear();
    news.clear();
    opening.reset();
    trouble.reset();
    unreachable = false;
    // Looking up a name can take a while, so another thread does it.
    search_ = std::make_shared<Search>();
    std::thread([s = search_, host = host_, port = port_] { s->found = resolve(host, port); s->done = true; }).detach();
    phase_ = Phase::Searching;
    since_ = Clock::now();
}

void Client::leave() {
    if (link_) { gc::Archive a; ask(Ask::Leave, a); link_->pump(); }
    link_.reset();
    search_.reset();
    phase_ = Phase::Idle;
    returning_ = false;
    room_ = Room{};
    opening.reset();
    views.clear();
}

void Client::lose() {
    link_.reset();
    const bool inBattle = room_.started && room_.token;
    if (phase_ == Phase::Searching || phase_ == Phase::Connecting) unreachable = true;
    phase_ = inBattle || phase_ == Phase::Room ? Phase::Lost : Phase::Idle;
}

void Client::update() {
    const auto now = Clock::now();
    if (phase_ == Phase::Searching) {
        if (!search_->done) { if (now - since_ > std::chrono::seconds(12)) lose(); return; }
        std::string error;
        Socket s = search_->found.empty() ? Socket{} : Socket::connect(search_->found, error);
        if (!s.open()) { lose(); return; }
        link_ = std::make_unique<Link>(std::move(s), kFromServer);
        phase_ = Phase::Connecting;
        since_ = now;
    }
    if (phase_ == Phase::Connecting) {
        const Socket::State s = link_->socket.state();
        if (s == Socket::State::Failed || now - since_ > std::chrono::seconds(8)) { lose(); return; }
        if (s == Socket::State::Waiting) return;
        gc::Archive a;
        uint32_t magic = kMagic;
        uint16_t version = kProtocol;
        uint64_t rules = dataHash_;
        a(magic); a(version); a(rules); a(name_);
        ask(Ask::Hello, a);
        phase_ = Phase::Greeting;
        heard_ = pinged_ = now;
    }
    if (!link_) return;
    const uint64_t before = link_->received;
    const bool alive = link_->pump();
    if (link_->received != before) heard_ = now;
    uint8_t kind = 0;
    std::string content;
    while (link_ && link_->next(kind, content)) hear(static_cast<Tell>(kind), content);
    if (!link_) return;
    if (!alive || now - heard_ > std::chrono::seconds(12)) { lose(); return; }
    if (now - pinged_ > std::chrono::seconds(2)) {
        pinged_ = now;
        gc::Archive a;
        a(++pings_);
        ask(Ask::Ping, a);
    }
    link_->pump();
}

void Client::hear(Tell kind, const std::string& content) {
    gc::Archive a(content);
    switch (kind) {
    case Tell::Welcome: {
        if (phase_ != Phase::Greeting) break;  // once, or it would open the way for a second start below
        phase_ = Phase::Lobby;
        gc::Archive w;
        if (returning_) { w(room_.code); w(room_.token); ask(Ask::Return, w); }
        else if (aim_ == Aim::Join) { w(code_); ask(Ask::Join, w); }
        else ask(Ask::Create, w);
        break;
    }
    case Tell::Error: {
        Error e{};
        a(e);
        if (!a.finished() || e >= Error::Count) break;
        trouble = e;
        // Without a room there is nothing to stay for.
        if (phase_ == Phase::Greeting || phase_ == Phase::Lobby || e == Error::Kicked) { link_.reset(); returning_ = false; room_ = Room{}; phase_ = Phase::Idle; }
        break;
    }
    case Tell::Room: {
        Room r;
        r.io(a);
        if (!a.finished()) break;
        for (Slot& s : r.slots) s.name = tidyName(s.name);  // the server does this too, but it may not be an honest one
        r.code = tidyName(r.code);
        room_ = r;
        if (!r.started && (phase_ == Phase::Lobby || phase_ == Phase::Battle)) phase_ = Phase::Room;  // on the way back into a match the Start follows
        break;
    }
    case Tell::Start: {
        Opening o;
        o.io(a);
        // Each start builds a whole world. So a match that is under way is not started again, and a server that opens the room
        // and starts anew faster than any host could press the button is left. Someone who truly returns that soon tries again.
        if (!a.finished() || (phase_ != Phase::Room && phase_ != Phase::Lobby)) break;
        if (const auto now = Clock::now(); begun_ && now - *begun_ < std::chrono::seconds(2)) { lose(); break; }
        else begun_ = now;
        for (Seat& s : o.seats) s.name = tidyName(s.name);
        views.clear();
        opening = o;
        phase_ = Phase::Battle;
        break;
    }
    case Tell::View: {
        if (phase_ != Phase::Battle) break;
        size_t held = content.size();
        for (const std::string& v : views) held += v.size();
        if (views.size() >= kViews || held > kViewBytes) { views.clear(); lose(); break; }  // shown far too slowly, or sent by someone who means harm
        views.push_back(content);
        break;
    }
    case Tell::Refused: { gc::Result r{}; a(r); if (a.finished() && r <= gc::Result::NotAllowed && refusals.size() < kReports) refusals.push_back(r); break; }
    case Tell::Pong: { uint32_t n = 0; a(n); if (n == pings_) ping_ = std::chrono::duration<float, std::milli>(Clock::now() - pinged_).count(); break; }
    case Tell::News: { Report r{}; a(r.what); a(r.player); if (a.finished() && r.what <= News::Left && r.player < kSeats && news.size() < kReports) news.push_back(r); break; }
    default: break;
    }
}

}  // namespace net
