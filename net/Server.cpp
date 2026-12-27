#include "Server.h"
#include <algorithm>

namespace net {
namespace {
constexpr float kRate = 12, kBurst = 40;              // messages a second, and at once: more than any hand gives, too few to keep the server busy with finding ways
constexpr size_t kBacklog = 4 << 20;                  // unsent bytes until a connection counts as dead
constexpr std::chrono::seconds kSilence{20}, kEmptyRoom{300};
constexpr const char* kLetters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";  // none that are mistaken for another
}  // namespace

Server::Server(const gc::GameData& data, const gc::Map& map, uint64_t dataHash, Options o)
    : data_(data), map_(map), dataHash_(dataHash), options_(o), cities_(startCities(data, map)), last_(Clock::now()) {}
Server::~Server() = default;

bool Server::open(std::string& error) {
    door_ = Socket::listen(options_.port, options_.local, error);
    return door_.open();
}

int Server::battles() const { return static_cast<int>(std::count_if(halls_.begin(), halls_.end(), [](const auto& h) { return h->world && !h->world->over(); })); }
const gc::World* Server::world(const std::string& code) const {
    for (const auto& h : halls_) if (h->room.code == code) return h->world.get();
    return nullptr;
}

void Server::step(int patience) {
    // Sleep until someone speaks or the next tick of a battle is due.
    std::vector<Handle> any{door_.handle()};
    for (const auto& g : guests_) if (g->link.socket.open()) any.push_back(g->link.socket.handle());
    auto now = Clock::now();
    for (const auto& h : halls_)
        if (h->world && !h->world->over()) patience = std::clamp(static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(h->due - now).count()), 0, patience);
    wait(any, patience);
    greet();

    now = Clock::now();
    const float passed = std::chrono::duration<float>(now - last_).count();
    last_ = now;
    for (size_t i = 0; i < guests_.size(); ++i) {
        Guest& g = *guests_[i];
        g.allowance = std::min(kBurst, g.allowance + passed * kRate * options_.speed);
        if (!g.link.pump()) g.gone = true;
        uint8_t kind = 0;
        std::string content;
        for (int n = 0; n < 64 && !g.gone && g.link.next(kind, content); ++n) {
            g.heard = now;  // whole messages count, not bytes that trickle in
            if ((g.allowance -= 1) < -kBurst * 2) { refuse(g, Error::TooFast); g.gone = true; break; }
            if (g.allowance < 0) { if (kind == static_cast<uint8_t>(Ask::Command)) refuse(g, Error::TooFast); if (kind != static_cast<uint8_t>(Ask::Leave)) continue; }
            hear(g, static_cast<Ask>(kind), content);
        }
        const bool late = g.greeted ? now - g.heard > kSilence : std::chrono::duration<float>(now - g.since).count() > options_.greeting;
        if (late || g.link.waiting() > kBacklog) g.gone = true;
    }
    for (const auto& h : halls_)
        if (h->world && !h->world->over()) for (int n = 0; n < 5 && Clock::now() >= h->due && !h->world->over(); ++n) move(*h);
    for (const auto& g : guests_) g->link.pump();

    for (const auto& g : guests_) if (g->gone) leave(*g, false);
    std::erase_if(guests_, [](const auto& g) { return g->gone; });
    std::erase_if(halls_, [&](const auto& h) {
        const bool used = std::any_of(h->guests.begin(), h->guests.end(), [](const Guest* g) { return g; });
        if (used) { h->empty = now; return false; }
        const bool done = !h->world || h->world->over() || now - h->empty > kEmptyRoom;
        if (done) log("room " + h->room.code + " closed");
        return done;
    });
}

void Server::greet() {
    for (std::string from; ;) {
        Socket s = door_.accept(from);
        if (!s.open()) return;
        const auto same = std::count_if(guests_.begin(), guests_.end(), [&](const auto& g) { return g->from == from; });
        if (static_cast<int>(guests_.size()) >= options_.guests || same >= 16) continue;  // closes it again
        guests_.push_back(std::make_unique<Guest>(std::move(s)));
        guests_.back()->from = from;
        guests_.back()->since = guests_.back()->heard = Clock::now();
    }
}

void Server::refuse(Guest& g, Error e) { gc::Archive a; a(e); say(g, Tell::Error, a); }

int Server::commanderOf(const Hall& h, int slot) const {
    for (size_t i = 0; i < h.commanders.size(); ++i) if (h.commanders[i].slot == slot) return static_cast<int>(i);
    return -1;
}

uint8_t Server::freeCity(const Hall& h) const {
    // The well-known ones first, then whatever is left.
    const auto free = [&](uint8_t c) { return std::none_of(h.room.slots.begin(), h.room.slots.end(), [&](const Slot& s) { return s.taken() && s.city == c; }); };
    for (const char* id : {"riyadh", "tabuk", "jeddah", "abha", "dammam", "hail", "najran", "arar"})
        for (uint8_t c : cities_) if (map_.sites[c].id == id && free(c)) return c;
    for (uint8_t c : cities_) if (free(c)) return c;
    return 0xFF;
}

void Server::sit(Guest& g, Hall& h, int slot) {
    g.hall = &h;
    g.slot = slot;
    h.guests[static_cast<size_t>(slot)] = &g;
}

void Server::tellRoom(Hall& h) {
    for (size_t i = 0; i < h.guests.size(); ++i) {
        if (!h.guests[i]) continue;
        Room r = h.room;
        r.me = static_cast<uint8_t>(i);
        r.token = h.tokens[i];
        gc::Archive a;
        r.io(a);
        say(*h.guests[i], Tell::Room, a);
    }
}

void Server::tellNews(Hall& h, News what, int slot) {
    uint8_t s = static_cast<uint8_t>(std::max(0, commanderOf(h, slot)));
    for (Guest* g : h.guests) if (g) { gc::Archive a; a(what); a(s); say(*g, Tell::News, a); }
}

// Someone goes. In a battle the seat stays theirs unless they gave it up.
void Server::leave(Guest& g, bool forGood) {
    Hall* h = g.hall;
    if (!h) return;
    const size_t slot = static_cast<size_t>(g.slot);
    h->guests[slot] = nullptr;
    g.hall = nullptr;
    g.slot = -1;
    if (h->world) {
        const int c = commanderOf(*h, static_cast<int>(slot));
        h->room.slots[slot].away = true;
        if (c >= 0) {
            h->commanders[static_cast<size_t>(c)].quit = forGood;
            h->commanders[static_cast<size_t>(c)].awaySince = h->world->seconds();
            if (forGood) h->tokens[slot] = 0;
            tellNews(*h, forGood ? News::Left : News::Lost, static_cast<int>(slot));
        }
    } else {
        h->room.slots[slot] = Slot{};
        h->room.slots[slot].team = static_cast<uint8_t>(slot);
        h->tokens[slot] = 0;
    }
    if (h->room.host == slot)  // someone else opens the match, and plays the next one
        for (size_t i = 0; i < h->guests.size(); ++i) if (h->guests[i]) { h->room.host = static_cast<uint8_t>(i); break; }
    tellRoom(*h);
}

void Server::hear(Guest& g, Ask kind, const std::string& content) {
    gc::Archive a(content);
    if (kind == Ask::Hello) {
        uint32_t magic = 0;
        uint16_t version = 0;
        uint64_t rules = 0;
        a(magic);
        if (!a.ok() || magic != kMagic) { g.gone = true; return; }
        a(version);
        if (version != kProtocol) { refuse(g, Error::OldVersion); return; }
        a(rules); a(g.name);
        if (!a.finished()) { g.gone = true; return; }
        if (rules != dataHash_) { refuse(g, Error::OtherData); return; }
        g.name = tidyName(g.name);
        if (g.name.empty()) g.name = "?";
        g.greeted = true;
        gc::Archive w;
        uint8_t rooms = static_cast<uint8_t>(std::min<size_t>(255, halls_.size()));
        w(rooms);
        say(g, Tell::Welcome, w);
        return;
    }
    if (!g.greeted) { g.gone = true; return; }
    if (kind == Ask::Ping) { uint32_t n = 0; a(n); gc::Archive p; p(n); say(g, Tell::Pong, p); return; }

    if (kind == Ask::Create) {
        if (g.hall) return;
        if (static_cast<int>(halls_.size()) >= options_.rooms) { refuse(g, Error::Full); return; }
        auto h = std::make_unique<Hall>();
        do {
            uint64_t r = secret();
            h->room.code.clear();
            for (int i = 0; i < 5; ++i, r /= 32) h->room.code += kLetters[r % 32];
        } while (std::any_of(halls_.begin(), halls_.end(), [&](const auto& o) { return o->room.code == h->room.code; }));
        for (size_t i = 0; i < h->room.slots.size(); ++i) { h->room.slots[i].team = static_cast<uint8_t>(i); if (i >= 4) h->room.slots[i].who = Who::Closed; }
        halls_.push_back(std::move(h));
        Hall& mine = *halls_.back();
        mine.room.slots[0] = {Who::Person, g.name, freeCity(mine), 0, false, false};
        mine.tokens[0] = secret();
        sit(g, mine, 0);
        log("room " + mine.room.code + " opened");
        tellRoom(mine);
        return;
    }
    if (kind == Ask::Join || kind == Ask::Return) {
        std::string code;
        uint64_t token = 0;
        a(code);
        if (kind == Ask::Return) a(token);
        if (!a.finished() || g.hall) return;
        Hall* h = nullptr;
        for (const auto& o : halls_) if (o->room.code == code) h = o.get();
        if (!h && code.empty() && kind == Ask::Join && halls_.size() == 1 && options_.rooms == 1) h = halls_[0].get();  // a player's own computer has one room
        if (!h) { refuse(g, Error::NoRoom); if (++g.misses >= 8) g.gone = true; return; }
        if (kind == Ask::Return) {
            for (size_t i = 0; i < h->tokens.size(); ++i) {
                if (!token || h->tokens[i] != token) continue;
                if (Guest* old = h->guests[i]) { old->hall = nullptr; old->slot = -1; old->gone = true; }  // a connection that has not noticed its end yet
                sit(g, *h, static_cast<int>(i));
                h->room.slots[i].away = false;
                tellRoom(*h);
                if (h->world) welcomeBack(*h, static_cast<int>(i));
                return;
            }
            refuse(g, Error::NoRoom);
            if (++g.misses >= 8) g.gone = true;
            return;
        }
        if (h->room.started) { refuse(g, Error::Started); return; }
        for (size_t i = 0; i < h->room.slots.size(); ++i) {
            Slot& s = h->room.slots[i];
            if (s.who != Who::Open) continue;
            s = {Who::Person, g.name, freeCity(*h), s.team, false, false};
            h->tokens[i] = secret();
            sit(g, *h, static_cast<int>(i));
            tellRoom(*h);
            return;
        }
        refuse(g, Error::RoomFull);
        return;
    }

    if (!g.hall) return;
    Hall& h = *g.hall;
    Slot& me = h.room.slots[static_cast<size_t>(g.slot)];
    const bool host = h.room.host == g.slot;
    const auto cityFree = [&](uint8_t city, int slot) {
        if (std::find(cities_.begin(), cities_.end(), city) == cities_.end()) return false;
        for (size_t i = 0; i < h.room.slots.size(); ++i) if (static_cast<int>(i) != slot && h.room.slots[i].taken() && h.room.slots[i].city == city) return false;
        return true;
    };
    switch (kind) {
    case Ask::Leave: leave(g, true); return;
    case Ask::Place: {  // the own city and team
        uint8_t city = 0, team = 0;
        a(city); a(team);
        if (!a.finished() || h.world) return;
        if (team >= gc::World::kMaxPlayers || !cityFree(city, g.slot)) { refuse(g, Error::BadCity); return; }
        me.city = city;
        me.team = team;
        tellRoom(h);
        return;
    }
    case Ask::Ready: {
        bool on = false;
        a(on);
        if (!a.finished() || h.world) return;
        me.ready = on;
        tellRoom(h);
        return;
    }
    case Ask::Slot: {  // the host decides who sits where
        uint8_t slot = 0, city = 0, team = 0;
        Who who = Who::Open;
        a(slot); a(who); a(city); a(team);
        if (!a.finished() || h.world) return;
        if (!host || slot >= h.room.slots.size() || slot == g.slot || who >= Who::Count || team >= gc::World::kMaxPlayers) { refuse(g, Error::NotAllowed); return; }
        Slot& s = h.room.slots[slot];
        if (city != 0xFF && city != s.city && !cityFree(city, slot)) { refuse(g, Error::BadCity); return; }
        if (who == Who::Person) { if (s.who == Who::Person) s.team = team; tellRoom(h); return; }
        if (Guest* out = h.guests[slot]) {
            refuse(*out, Error::Kicked);
            out->hall = nullptr;
            out->slot = -1;
            h.guests[slot] = nullptr;
            h.tokens[slot] = 0;
        }
        const bool was = s.computer();
        s = {who, "", was ? s.city : static_cast<uint8_t>(0xFF), team, true, false};
        if (s.computer()) {
            if (city != 0xFF && cityFree(city, slot)) s.city = city;
            else if (s.city == 0xFF) s.city = freeCity(h);
        }
        tellRoom(h);
        return;
    }
    case Ask::Start:
        if (!host) { refuse(g, Error::NotAllowed); return; }
        if (!h.world) { begin(h, g); return; }
        if (!h.world->over()) return;
        // Back to the room for another match, with those who are still there.
        h.world.reset();
        h.commanders.clear();
        h.room.started = false;
        for (size_t i = 0; i < h.room.slots.size(); ++i) {
            Slot& s = h.room.slots[i];
            if (s.who != Who::Person) continue;
            s.ready = false;
            if (!h.guests[i]) { const uint8_t team = s.team; s = Slot{}; s.team = team; h.tokens[i] = 0; }
        }
        tellRoom(h);
        return;
    case Ask::Concede:
        if (h.world) if (const int c = commanderOf(h, g.slot); c >= 0) h.world->concede(static_cast<gc::PlayerId>(c));
        return;
    case Ask::Command: {
        gc::Command c;
        io(a, c);
        if (!a.finished()) { g.gone = true; return; }  // no real client sends such a thing
        const int p = h.world ? commanderOf(h, g.slot) : -1;
        if (p < 0) return;
        gc::Result r = h.world->execute(static_cast<gc::PlayerId>(p), c);
        if (r == gc::Result::Ok) return;
        gc::Archive no;
        no(r);
        say(g, Tell::Refused, no);
        return;
    }
    default: g.gone = true; return;
    }
}

void Server::begin(Hall& h, Guest& g) {
    Opening o;
    std::vector<uint8_t> teams;
    for (size_t i = 0; i < h.room.slots.size(); ++i) {
        const Slot& s = h.room.slots[i];
        if (!s.taken()) continue;
        if (s.who == Who::Person && !s.ready && static_cast<int>(i) != g.slot) { refuse(g, Error::NotReady); return; }
        if (s.city == 0xFF) { refuse(g, Error::BadCity); return; }
        o.seats.push_back({static_cast<uint8_t>(i), s.city, s.team, s.name});
        teams.push_back(s.team);
    }
    std::sort(teams.begin(), teams.end());
    if (std::unique(teams.begin(), teams.end()) - teams.begin() < 2) { refuse(g, Error::OneTeam); return; }

    gc::Setup setup = setupOf(map_, o.seats);
    h.seed = setup.seed = secret() >> 1 | 1;
    h.world = std::make_unique<gc::World>(data_, map_, setup);
    h.commanders.clear();
    for (size_t p = 0; p < o.seats.size(); ++p) {
        Commander c;
        c.slot = o.seats[p].slot;
        const Slot& s = h.room.slots[c.slot];
        c.person = !s.computer();
        if (c.person) c.view = std::make_unique<gc::ViewWriter>(static_cast<gc::PlayerId>(p));
        else c.ai = std::make_unique<gc::AiPlayer>(static_cast<gc::PlayerId>(p), static_cast<gc::Difficulty>(static_cast<int>(s.who) - static_cast<int>(Who::Easy)), h.seed + p * 7919);
        h.commanders.push_back(std::move(c));
    }
    h.opening = o;
    h.room.started = true;
    h.told = false;
    h.due = Clock::now();
    tellRoom(h);
    for (size_t p = 0; p < h.commanders.size(); ++p)
        if (Guest* to = h.guests[h.commanders[p].slot]) {
            gc::Archive a;
            o.me = static_cast<uint8_t>(p);
            o.io(a);
            say(*to, Tell::Start, a);
        }
    log("room " + h.room.code + ": battle with " + std::to_string(o.seats.size()) + " players");
}

void Server::welcomeBack(Hall& h, int slot) {
    const int p = commanderOf(h, slot);
    if (p < 0) return;
    Commander& c = h.commanders[static_cast<size_t>(p)];
    c.ai.reset();
    c.awaySince = -1;
    c.view->restart();
    Opening o = h.opening;
    o.me = static_cast<uint8_t>(p);
    gc::Archive a;
    o.io(a);
    Guest& g = *h.guests[static_cast<size_t>(slot)];
    say(g, Tell::Start, a);
    if (h.world->over()) g.link.send(static_cast<uint8_t>(Tell::View), c.view->tick(*h.world));
    tellNews(h, News::Back, slot);
}

// One tick of a battle.
void Server::move(Hall& h) {
    const auto start = Clock::now();
    gc::World& w = *h.world;
    for (size_t p = 0; p < h.commanders.size(); ++p) {
        Commander& c = h.commanders[p];
        const gc::PlayerId id = static_cast<gc::PlayerId>(p);
        if (c.person && !h.guests[c.slot] && !c.ai && !w.player(id).defeated && (c.quit || w.seconds() - c.awaySince > static_cast<double>(options_.standIn))) {
            c.ai = std::make_unique<gc::AiPlayer>(id, gc::Difficulty::Normal, h.seed ^ w.now());
            tellNews(h, News::Stand, c.slot);
        }
        if (c.ai) c.ai->tick(w);
    }
    w.tick();
    for (Commander& c : h.commanders)
        if (Guest* g = h.guests[c.slot]; g && c.view) g->link.send(static_cast<uint8_t>(Tell::View), c.view->tick(w));
    const auto now = Clock::now();
    slowest = std::max(slowest, std::chrono::duration<double, std::milli>(now - start).count());
    h.due += std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(static_cast<double>(gc::kDt) / static_cast<double>(options_.speed)));
    if (now - h.due > std::chrono::milliseconds(500)) h.due = now;  // too far behind to catch up
    if (w.over() && !h.told) {
        h.told = true;
        log("room " + h.room.code + ": battle over after " + std::to_string(static_cast<int>(w.seconds() / 60)) + " min");
    }
}

}  // namespace net
