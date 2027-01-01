// What a match server tells each player: only what their side can see, and only what changed since the last tick.
// ViewWriter runs on the server, one for each player. ViewReader fills a World that is a mirror (World::mirror) on the player's own device.
#pragma once
#include <string>
#include <string_view>
#include <vector>
#include "gc/World.h"

namespace gc {

struct UnitView {
    EntityId id = 0;  // 0: not in sight
    UnitType type{};
    PlayerId owner = 0;
    uint16_t x = 0, y = 0, heading = 0, turret = 0, hp = 0;
    uint8_t level = 1;
    uint8_t flags = 0;  // moving, supplied, surfaced, away, eastward, spotted
    OrderType order{};
    uint16_t gx = 0, gy = 0;
    EntityId target = 0, prey = 0;
    uint16_t plan = 0;
    Duty duty{};
    uint32_t cargo = 0;
    EntityId stop = 0;
    int16_t well = -1;
    Flight flight{};
    uint8_t pad = 0, leg = 0;
    EntityId base = 0;
    uint16_t alt = 0, speed = 0;
    uint8_t ammo = 0;
    uint16_t fuel = 0;
    std::vector<uint16_t> riders;  // type in the low six bits, then three for the level, health above in parts of 127
    static constexpr int kGroups = 8;
    void group(Archive& a, int g);
};

struct BuildingView {
    EntityId id = 0;
    BuildingType type{};
    PlayerId owner = 0;
    uint16_t cx = 0, cy = 0, hp = 0, progress = 0, turret = 0;
    uint8_t paidLevel = 1;
    uint8_t level = 1, upgrade = 0;  // 0: none under way, otherwise one more than its progress in parts of 250
    uint8_t flags = 0;  // repairing, has a rally point
    uint16_t rx = 0, ry = 0;
    std::vector<uint16_t> queue;  // type in the low six bits, then three for the level, progress above in parts of 100
    uint32_t oil = 0;
    static constexpr int kGroups = 5;
    void group(Archive& a, int g);
};

class ViewWriter {
public:
    explicit ViewWriter(PlayerId me) : me_(me) {}
    std::string tick(const World& w);  // to be called once after every World::tick(); the first call tells everything
    void restart() { first_ = true; units_.clear(); own_.clear(); others_.clear(); plans_.clear(); sites_.clear(); }  // the player is back with an empty mirror

private:
    void events(const World& w, Archive& a) const;
    PlayerId me_;
    bool first_ = true;
    std::vector<UnitView> units_;
    std::vector<BuildingView> buildings_;
    std::string own_, others_, plans_;
    std::vector<std::string> sites_;
};

class ViewReader {
public:
    bool apply(std::string_view bytes, World& w);  // false if the bytes make no sense; the mirror is then unusable

private:
    std::vector<UnitView> units_;
    std::vector<BuildingView> buildings_;
};

}  // namespace gc
