// The language of the match server and the players' devices.
#pragma once
#include <array>
#include <iterator>
#include <string>
#include <vector>
#include "gc/World.h"

namespace net {

constexpr uint32_t kMagic = 0x52484848;  // "HHHR"
constexpr uint16_t kProtocol = 10, kPort = 7420;
// A match has up to five players, each in one of these cities. All other cities are there to be taken.
constexpr const char* kStartCities[] = {"riyadh", "jeddah", "dammam", "tabuk", "jizan"};
constexpr size_t kSeats = std::size(kStartCities);
static_assert(kSeats <= gc::World::kMaxPlayers);
// The files both sides must have alike, in the order in which they are loaded.
constexpr const char* kDataFiles[] = {"rules/units.csv", "rules/buildings.csv", "rules/damage.csv", "rules/levels.csv", "map/saudi.gcmap", "map/sites.csv", "map/oil.csv"};
constexpr size_t kFromPlayer = 4096, kFromServer = 1 << 20;  // the largest message each way

enum class Ask : uint8_t { Hello = 1, Create, Join, Return, Place, Ready, Slot, Start, Command, Leave, Ping, Concede };
enum class Tell : uint8_t { Welcome = 1, Error, Room, Start, View, Refused, Pong, News };
enum class Error : uint8_t { OldVersion, OtherData, Full, NoRoom, RoomFull, Started, NotAllowed, BadCity, OneTeam, NotReady, Kicked, TooFast, Closed, Count };
enum class News : uint8_t { Lost, Back, Stand, Left };  // a player's connection is gone, is back, a computer commands instead, has left for good

enum class Who : uint8_t { Open, Closed, Person, Easy, Normal, Hard, Expert, Count };  // the last four: a computer
struct Slot {
    Who who = Who::Open;
    std::string name;
    uint8_t city = 0xFF, team = 0;  // the city by its number on the map
    bool ready = false, away = false;
    bool taken() const { return who >= Who::Person; }
    bool computer() const { return who >= Who::Easy; }
    void io(gc::Archive& a) {
        a(who); a(name); a(city); a(team); a(ready); a(away);
        a.require(who < Who::Count && name.size() <= 64 && team < kSeats);
    }
};
struct Room {
    std::string code;
    uint8_t host = 0, me = 0;
    bool started = false;
    uint64_t token = 0;  // opens the way back to this seat after a lost connection
    std::array<Slot, kSeats> slots;
    void io(gc::Archive& a) {
        a(code); a(host); a(me); a(started); a(token);
        for (Slot& s : slots) s.io(a);
        a.require(code.size() <= 8 && host < slots.size() && me < slots.size());
    }
};
struct Seat { uint8_t slot = 0, city = 0, team = 0; std::string name; void io(gc::Archive& a) { a(slot); a(city); a(team); a(name); a.require(slot < kSeats && team < kSeats && name.size() <= 64); } };
// The players of a match in the order of their numbers. The seed of the match stays with the server.
struct Opening {
    uint8_t me = 0;
    std::vector<Seat> seats;
    void io(gc::Archive& a) { a(me); a.list(seats, [&](Seat& s) { s.io(a); }); a.require(seats.size() >= 2 && seats.size() <= kSeats && me < seats.size()); }
};

inline void io(gc::Archive& a, gc::Command& c) {
    a(c.type); a(c.units); a(c.pos); a(c.target); a(c.what); a(c.cx); a(c.cy);
    a.list(c.stages, [&](gc::Stage& s) { gc::stage(a, s); });
    a.require(c.type <= gc::CommandType::PausePlan && c.stages.size() <= static_cast<size_t>(gc::World::kStagesMax) && c.units.size() <= static_cast<size_t>(gc::World::kUnitCap));
}

// A name as it may appear on other people's screens: up to 16 letters, no control characters, no direction marks.
std::string tidyName(const std::string& s);
uint64_t dataHash(const std::vector<std::string>& files);  // both sides must play by the same rules on the same map
// Everything needed to begin: the same on the server and on the players' devices.
gc::Setup setupOf(const gc::Map& map, const std::vector<Seat>& seats);
// Those of kStartCities with room for a base, by number.
std::vector<uint8_t> startCities(const gc::GameData& data, const gc::Map& map);
// Whether a match can really begin like this. A player asks it before believing a server: anyone can run one.
bool sound(const Opening& o, const std::vector<uint8_t>& cities);

}  // namespace net
