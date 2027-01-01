#include "gc/World.h"
#include <algorithm>
#include <cstring>

namespace gc {
namespace {
constexpr float kUnitEye = 0.35f, kShipEye = 0.8f, kBuildingEye = 0.9f;
float eyeOf(const UnitDef& d) { return d.floats() && !d.dives() ? kShipEye : kUnitEye; }  // ships have masts
constexpr EntityId makeId(size_t slot, uint32_t gen, bool building) {
    return (building ? 0x80000000u : 0u) | ((gen & 0x7FFFu) << 16) | static_cast<uint32_t>(slot + 1);
}
constexpr size_t slotOf(EntityId id) { return (id & 0xFFFFu) - 1; }
constexpr uint32_t genOf(EntityId id) { return (id >> 16) & 0x7FFFu; }

template <class T>
T& allocate(std::vector<T>& pool, bool building) {
    size_t slot = 0;
    while (slot < pool.size() && pool[slot].alive) ++slot;
    if (slot == pool.size()) pool.emplace_back();
    const uint32_t gen = pool[slot].id ? genOf(pool[slot].id) + 1 : 1;
    pool[slot] = T{};
    pool[slot].id = makeId(slot, gen, building);
    pool[slot].alive = true;
    return pool[slot];
}
}  // namespace

const char* toString(Result r) {
    constexpr const char* k[] = {"ok", "game over", "not yours", "bad target", "not visible", "no funds", "needs building",
                                 "needs technology", "bad placement", "too far", "queue full", "busy", "unreachable", "invalid", "needs an oil well", "needs a unit nearby", "needs a free parking place", "wrong weapon", "needs the coast", "needs a shipyard on this sea", "no room on board", "not part of this mission",
                                 "taken by another building", "on a road", "too steep", "no way for vehicles", "inside the city", "kept free for the well", "the city is under fire", "headquarters have to reach that level first", "nothing above this level"};
    return k[static_cast<int>(r)];
}

bool Ledger::post(uint32_t tick, LedgerReason reason, Money delta) {
    if (balance_ + delta < 0) return false;
    balance_ += delta;
    totals_[static_cast<int>(reason)] += delta;
    if (recent_.size() >= 512) recent_.erase(recent_.begin(), recent_.begin() + 256);
    recent_.push_back({tick, reason, delta, balance_});
    return true;
}

Money Ledger::sumOfTotals() const {
    Money s = 0;
    for (Money t : totals_) s += t;
    return s;
}

// ------------------------------------------------------------------------------------ set-up

bool World::startAt(const GameData& data, const Map& map, const Site& site, bool roomy, int& cx, int& cy) {
    const BuildingDef& hq = data[BuildingType::Hq];
    const int sx = static_cast<int>(site.pos.x), sy = static_cast<int>(site.pos.y);
    const auto clear = [&](int i, int j) {
        const Terrain t = map.inside(i, j) ? map.terrain(map.index(i, j)) : Terrain::Sea;
        return (t == Terrain::Plain || t == Terrain::Sand) && !map.road(map.index(i, j));
    };
    // Best with clear ground all around. Where the plain is too narrow for that, as at Jizan, a road may pass right beside it.
    const auto fits = [&](int x, int y, bool narrow) {
        for (int j = y - 1; j <= y + hq.h; ++j)
            for (int i = x - 1; i <= x + hq.w; ++i) {
                const bool edge = i < x || j < y || i == x + hq.w || j == y + hq.h;
                if (!clear(i, j) && !(narrow && edge && map.inside(i, j) && map.moveCost(MoveClass::Tracked, map.index(i, j)))) return false;
            }
        for (const Well& k : map.wells) if (!(k.cx + 2 < x || k.cy + 2 < y || k.cx > x + hq.w || k.cy > y + hq.h)) return false;
        return true;
    };
    const auto space = [&](int x, int y) {  // clear cells within building range
        int n = 0;
        for (int j = y - 12; j <= y + 14; ++j) for (int i = x - 12; i <= x + 14; ++i) n += clear(i, j);
        return n;
    };
    // Closest clear ground to the city, leaving the city itself free.
    float best = 1e9f;
    cx = cy = -1;
    for (const bool narrow : {false, true}) {
        for (int y = sy - 20; y <= sy + 20 && (!narrow || roomy); ++y)
            for (int x = sx - 20; x <= sx + 20; ++x) {
                const float d = distance({static_cast<float>(x) + 2, static_cast<float>(y) + 2}, site.pos);
                if (d >= 5 && d < best && fits(x, y, narrow)) { best = d; cx = x; cy = y; }
            }
        if (cx >= 0) break;
    }
    return cx >= 0 && (!roomy || space(cx, cy) >= 170);
}

float World::oilNear(const Map& map, const Site& site) {
    float worth = 0;
    const int land = map.region(MoveClass::Tracked, map.index(site.pos));
    for (const Well& k : map.wells)
        if (map.region(MoveClass::Tracked, map.index(k.pos())) == land) worth += k.yield / (12 + distance(k.pos(), site.pos));
    return worth;
}

Money World::siteIncome(size_t site) const {
    return std::llround(static_cast<double>(map_.sites[site].income(sites_[site].seat, services(site))) * static_cast<double>(0.3f + 0.7f * sites_[site].ready));
}

float World::support(PlayerId p, Vec2 at) const {
    const int s = map_.zoneAt(at);
    if (s < 0) return 1;
    const SiteState& city = sites_[static_cast<size_t>(s)];
    if (city.owner == kNeutral) return 1;
    return 0.6f + 0.4f * (allied(p, city.owner) ? city.ready : 0.0f);
}

Money World::trade(PlayerId p) const {
    const Player& me = players_[p];
    if (!me.trade || sites_[static_cast<size_t>(me.seat)].owner != p) return 0;
    return static_cast<Money>(static_cast<float>(me.trade / kCredit) * std::min(1.0f, seconds() / kTradeSeconds)) * kCredit;
}

World::World(const GameData& data, const Map& map, const Setup& setup)
    : data_(data), map_(map), nav_(map), paths_(nav_), sites_(map.sites.size()) {
    rng_.s = setup.seed * 0x9E3779B97F4A7C15ull | 1;
    visionW_ = (map.w + 1) / 2;
    visionH_ = (map.h + 1) / 2;
    visionHeight_.resize(static_cast<size_t>(visionW_ * visionH_));
    for (int y = 0; y < visionH_; ++y)
        for (int x = 0; x < visionW_; ++x)
            visionHeight_[y * visionW_ + x] = map.surface({static_cast<float>(x * 2 + 1), static_cast<float>(y * 2 + 1)});
    bucketsW_ = map.w / kBucket + 1;
    bucketsH_ = map.h / kBucket + 1;
    bucketHead_.assign(static_cast<size_t>(bucketsW_ * bucketsH_), -1);

    def_ = setup.mission;
    level_ = setup.level;
    players_.resize(def_ ? def_->sides.size() : setup.startSites.size());
    paths_.room(std::max<size_t>(40, players_.size() * 20));
    for (size_t p = 0; p < players_.size(); ++p) {
        const PlayerId owner = static_cast<PlayerId>(p);
        players_[p].team = p < setup.teams.size() ? setup.teams[p] : static_cast<uint8_t>(p);
        players_[p].vision.assign(visionHeight_.size(), 0);
        players_[p].peril.assign(map.wells.size(), 0);
        players_[p].ledger.post(0, LedgerReason::StartingFunds, def_ ? def_->funds(static_cast<PlayerId>(p), level_) : setup.startingFunds);
        const Site* site = map.site(def_ ? def_->sides[p].city : setup.startSites[p]);
        if (!site) continue;
        SiteState& city = sites_[static_cast<size_t>(site - map.sites.data())];
        city.owner = owner;
        city.seat = true;
        players_[p].seat = static_cast<int>(site - map.sites.data());
        if (setup.fair) players_[p].trade = std::llround(std::clamp((0.46f - oilNear(map, *site)) / 0.17f, 0.0f, 1.0f) * static_cast<float>(kTrade / kCredit)) * kCredit;
        int bx = -1, by = -1;
        if (!startAt(data, map, *site, !def_, bx, by)) continue;
        spawnBuilding(owner, BuildingType::Hq, bx, by, true);
        const Vec2 gate{static_cast<float>(bx) + 2, static_cast<float>(by) + 5.5f};
        spawnUnit(owner, UnitType::Rifle, gate + Vec2{-1, 0});
        spawnUnit(owner, UnitType::Rifle, gate + Vec2{0, 0});
        spawnUnit(owner, UnitType::Recon, gate + Vec2{1.5f, 0});
    }
    if (setup.fair) shareTrade();
    if (def_) beginMission();
    updatePower();
    updateVision();
}

// Whoever has the enemies all around, like Riyadh in the middle of the country, falls first. Its city trades more.
void World::shareTrade() {
    std::vector<float> near(players_.size());
    float least = 1e9f;
    for (size_t p = 0; p < players_.size(); ++p) {
        for (size_t q = 0; q < players_.size(); ++q)
            if (players_[p].team != players_[q].team) near[p] += 1 / std::max(40.0f, distance(map_.sites[static_cast<size_t>(players_[p].seat)].pos, map_.sites[static_cast<size_t>(players_[q].seat)].pos));
        least = std::min(least, near[p]);
    }
    if (least <= 0) return;
    for (size_t p = 0; p < players_.size(); ++p)
        players_[p].trade += std::llround(std::clamp((near[p] / least - 1) / 0.6f, 0.0f, 1.0f) * static_cast<float>(kTradeAmidst / kCredit)) * kCredit;
}

EntityId World::spawnUnit(PlayerId owner, UnitType t, Vec2 pos, int level) {
    const int cell = nav_.nearestPassable(data_[t].move, pos, 0, 10);
    if (cell < 0 || units_.size() >= 0xFFF0) return 0;
    if (!nav_.passable(data_[t].move, pos)) pos = map_.centre(cell);
    Unit& u = allocate(units_, false);
    u.type = t;
    u.owner = owner;
    u.pos = pos;
    u.level = static_cast<uint8_t>(std::clamp(level, data_[t].tech, kLevels));
    u.hp = def(u).hp;
    u.heading = u.turret = kPi / 2;
    u.order.goal = u.order.slot = pos;
    if (data_[t].flies()) {
        u.flight = Flight::Air;
        u.alt = data_[t].hovers() ? kHoverHeight : kJetHeight;
        u.speed = data_[t].hovers() ? 0 : data_[t].speed;
        u.ammo = static_cast<float>(data_[t].ammo);
        u.fuel = data_[t].fuel;
    }
    return u.id;
}

EntityId World::spawnBuilding(PlayerId owner, BuildingType t, int cx, int cy, bool finished, int level) {
    if (level <= 0) level = gathers(data_[t], t) ? players_[owner].footing : 1;
    level = std::clamp(level, data_[t].level, kLevels);
    const BuildingDef& d = data_.at(t, level);
    Building& b = allocate(buildings_, true);
    b.type = t;
    b.owner = owner;
    b.level = static_cast<uint8_t>(level);
    b.paidLevel = b.level;
    b.cx = cx;
    b.cy = cy;
    b.pos = {static_cast<float>(cx) + static_cast<float>(d.w) * 0.5f, static_cast<float>(cy) + static_cast<float>(d.h) * 0.5f};
    b.hp = finished ? d.hp : d.hp * 0.2f;
    b.progress = finished ? 1.0f : 0.0f;
    b.turret = kPi / 2;
    nav_.block(cx, cy, d.w, d.h, true);
    return b.id;
}

// ------------------------------------------------------------------------------------ queries

const Unit* World::unit(EntityId id) const {
    if (!id || isBuildingId(id) || slotOf(id) >= units_.size()) return nullptr;
    const Unit& u = units_[slotOf(id)];
    return u.alive && u.id == id ? &u : nullptr;
}

const Building* World::building(EntityId id) const {
    if (!isBuildingId(id) || slotOf(id) >= buildings_.size()) return nullptr;
    const Building& b = buildings_[slotOf(id)];
    return b.alive && b.id == id ? &b : nullptr;
}

uint8_t World::vision(PlayerId p, Vec2 pos) const {
    if (p >= players_.size() || !map_.inside(pos)) return 0;
    return players_[p].vision[static_cast<size_t>(static_cast<int>(pos.y) / 2 * visionW_ + static_cast<int>(pos.x) / 2)];
}

bool World::sees(PlayerId p, const Building& b) const {
    if (allied(b.owner, p)) return true;
    const BuildingDef& d = def(b);
    for (int y = b.cy; y < b.cy + d.h; ++y)
        for (int x = b.cx; x < b.cx + d.w; ++x)
            if (vision(p, {static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f}) == 2) return true;
    return false;
}

bool World::has(PlayerId p, BuildingType t) const {
    for (const Building& b : buildings_)
        if (b.alive && b.owner == p && b.type == t && b.done()) return true;
    return false;
}

int World::count(PlayerId p, BuildingType t, bool includeUnfinished) const {
    int n = 0;
    for (const Building& b : buildings_) n += b.alive && b.owner == p && b.type == t && (includeUnfinished || b.done());
    return n;
}

float World::distanceTo(const Building& b, Vec2 p) const {
    const BuildingDef& d = def(b);
    const float dx = std::max({static_cast<float>(b.cx) - p.x, 0.0f, p.x - static_cast<float>(b.cx + d.w)});
    const float dy = std::max({static_cast<float>(b.cy) - p.y, 0.0f, p.y - static_cast<float>(b.cy + d.h)});
    return length({dx, dy});
}

Result World::canPlace(PlayerId p, BuildingType t, int cx, int cy) const {
    if (p >= players_.size() || t >= BuildingType::Count || !data_[t].buildable) return Result::Invalid;
    if (!allowed(t)) return Result::NotAllowed;
    const BuildingDef& d = data_[t];
    if (d.level > players_[p].tech) return Result::NeedsTech;
    if (d.hasRequirement && !has(p, d.requirement)) return Result::NeedsBuilding;
    if (t == BuildingType::OilPump && map_.wellAt(cx, cy) < 0) return Result::NeedsWell;
    const Money balance = players_[p].ledger.balance();
    if (balance < d.cost) return Result::NoFunds;
    if (!open({static_cast<float>(cx), static_cast<float>(cy)})) return Result::NotAllowed;
    if (const Result r = ground(t, cx, cy); r != Result::Ok) return r;
    if (balance < cost(t, cx, cy, players_[p].tech)) return Result::NoFunds;
    const Vec2 c{static_cast<float>(cx) + static_cast<float>(d.w) * 0.5f, static_cast<float>(cy) + static_cast<float>(d.h) * 0.5f};
    bool down = false;
    if (inReach(p, c, &down)) return Result::Ok;
    if (d.coast)
        for (size_t s = 0; s < sites_.size(); ++s)
            if (sites_[s].owner == p && map_.sites[s].sea && distance(map_.sites[s].pos, c) <= map_.sites[s].radius() + kHarbourRange) return Result::Ok;
    if (t != BuildingType::OilPump) return down ? Result::CityDown : Result::TooFar;
    for (const Unit& u : units_)
        if (u.alive && u.owner == p && distance(u.pos, c) <= kOutpostRange) return Result::Ok;
    return Result::NeedsUnit;
}

bool World::inReach(PlayerId p, Vec2 c, bool* down) const {
    for (const Building& b : buildings_)
        if (b.alive && b.owner == p && b.done() && distance(b.pos, c) <= buildRange(p, b.type)) return true;
    for (size_t s = 0; s < sites_.size(); ++s) {
        if (sites_[s].owner != p || map_.sites[s].isProtected || distance(map_.sites[s].pos, c) > map_.sites[s].zone() + reachOf(players_[p].tech)) continue;
        if (services(s)) return true;
        if (down) *down = true;
    }
    return false;
}

float World::earthworks(BuildingType t, int cx, int cy) const {
    const BuildingDef& d = data_[t];
    if (d.coast) return 0;
    float lo = 1e9f, hi = -1e9f;
    int rock = 0, water = 0;
    for (int y = cy; y < cy + d.h; ++y)
        for (int x = cx; x < cx + d.w; ++x) {
            if (!map_.inside(x, y)) return 0;
            const int i = map_.index(x, y);
            rock += map_.terrain(i) == Terrain::Mountain;
            water += map_.terrain(i) == Terrain::Sea;
            const float z = map_.surface(map_.centre(i));
            lo = std::min(lo, z);
            hi = std::max(hi, z);
        }
    if (hi - lo <= kLevel && !rock && !water) return 0;
    const float slope = std::clamp((hi - lo - kLevel) / (kSteepest - kLevel), 0.0f, 1.0f), share = static_cast<float>(rock + 2 * water) / static_cast<float>(d.w * d.h);
    return 0.25f + 0.5f * slope + 0.25f * share;
}

Money World::cost(BuildingType t, int cx, int cy, int level) const {  // up to three fifths more, in steps of ten
    const Money plain = data_.at(t, level).cost;
    const float work = earthworks(t, cx, cy);
    return work <= 0 ? plain : plain + std::llround(static_cast<double>(plain / kCredit) * static_cast<double>(work) * 0.06) * 10 * kCredit;
}

District World::districtFor(BuildingType t) {
    switch (t) {
    case BuildingType::Power: case BuildingType::Factory: case BuildingType::Refinery: case BuildingType::Research: return District::Industrial;
    case BuildingType::Barracks: case BuildingType::Turret: case BuildingType::Sam: case BuildingType::Radar: case BuildingType::AirBase: return District::Military;
    case BuildingType::Logistics: case BuildingType::Repair: case BuildingType::Shipyard: return District::Logistics;
    default: return District::None;
    }
}

bool World::inDistrict(BuildingType t, int cx, int cy) const {
    const BuildingDef& d = data_[t];
    const District own = districtFor(t);
    return own != District::None && map_.district({static_cast<float>(cx) + static_cast<float>(d.w) * 0.5f, static_cast<float>(cy) + static_cast<float>(d.h) * 0.5f}) == own;
}

float World::buildTime(BuildingType t, int cx, int cy) const {
    return data_[t].buildTime * (1 + 0.6f * earthworks(t, cx, cy)) / (inDistrict(t, cx, cy) ? kDistrictSpeed : 1.0f);
}

World::Land World::land(int x, int y) const {
    if (!map_.inside(x, y)) return Land::No;
    const int i = map_.index(x, y);
    if (nav_.blocked(i)) return Land::Taken;
    const bool sea = map_.terrain(i) == Terrain::Sea;
    if (sea) {  // the first two cells off the shore can be filled up
        bool shore = false;
        for (int j = -2; j <= 2; ++j) for (int k = -2; k <= 2; ++k) shore = shore || (map_.inside(x + k, y + j) && Map::firm(map_.terrain(map_.index(x + k, y + j))));
        if (!shore) return Land::No;
    } else if (!Map::firm(map_.terrain(i))) return Land::No;
    if (map_.road(i)) return Land::No;
    const Vec2 c = map_.centre(i);
    for (const Site& s : map_.sites) if (distance(s.pos, c) < s.radius()) return Land::No;
    for (const Well& k : map_.wells) if (x >= k.cx - 1 && y >= k.cy - 1 && x <= k.cx + 2 && y <= k.cy + 2) return Land::No;
    if (sea || map_.terrain(i) == Terrain::Mountain) return Land::Slope;
    float lo = 1e9f, hi = -1e9f;
    for (const Vec2 o : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}, Vec2{0, 0}})
        if (map_.inside(c + o)) { const float z = map_.surface(c + o); lo = std::min(lo, z); hi = std::max(hi, z); }
    return hi - lo > kLevel ? Land::Slope : Land::Free;
}

Result World::ground(BuildingType t, int cx, int cy) const {
    const BuildingDef& d = data_[t];
    if (t == BuildingType::OilPump && map_.wellAt(cx, cy) < 0) return Result::NeedsWell;
    // The border of one cell keeps lanes open between buildings.
    float lo = 1e9f, hi = -1e9f;
    int wet = 0, dry = 0;
    bool rock = false;
    for (int y = cy - 1; y <= cy + d.h; ++y)
        for (int x = cx - 1; x <= cx + d.w; ++x) {
            if (!map_.inside(x, y)) return Result::BadPlacement;
            const int i = map_.index(x, y);
            if (nav_.blocked(i)) return Result::Occupied;
            dry += map_.moveCost(MoveClass::Tracked, i) != 0;
            if (x < cx || y < cy || x == cx + d.w || y == cy + d.h) continue;
            const Terrain g = map_.terrain(i);
            const bool water = d.coast && g == Terrain::Sea;
            wet += g == Terrain::Sea;
            if (!water && !Map::firm(g) && (g != Terrain::Sea || t == BuildingType::OilPump)) return Result::BadPlacement;
            if (map_.road(i)) return Result::OnRoad;
            rock = rock || g == Terrain::Mountain;
            const float z = map_.surface(map_.centre(i));
            lo = std::min(lo, z);
            hi = std::max(hi, z);
        }
    // On the shore: a row of its cells in the water, and land right beside it. It may reach out to sea, so that the coast road stays open.
    if (d.coast && (wet < d.w || dry < 2 || !map_.seaAt(cx, cy, d.w, d.h))) return Result::NeedsCoast;
    if (!d.coast && wet * 2 > d.w * d.h) return Result::BadPlacement;  // no more than half of it on ground won from the sea
    const bool worked = !d.coast && (rock || wet || hi - lo > kLevel);
    if (hi - lo > kSteepest || (d.coast && (rock || hi - lo > kLevel))) return Result::TooSteep;
    // Up on a slope or out on the shore, whatever vehicles have to reach needs a side to the roads of the country.
    const bool guns = t == BuildingType::Turret || t == BuildingType::Sam || t == BuildingType::Radar || t == BuildingType::Power || t == BuildingType::Barracks;
    if (worked && !guns) {
        bool way = false;
        for (int x = cx - 1; x <= cx + d.w && !way; ++x) {  // vehicles leave towards the south
            const int region = map_.region(MoveClass::Tracked, map_.index(x, cy + d.h));
            way = region && std::any_of(map_.sites.begin(), map_.sites.end(), [&](const Site& s) { return map_.region(MoveClass::Tracked, map_.index(s.pos)) == region; });
        }
        if (!way) return Result::NoAccess;
    }
    if (t != BuildingType::OilPump)
        for (const Well& k : map_.wells)  // wells stay free for pumping stations, with a lane around them
            if (k.cx + 2 >= cx && k.cy + 2 >= cy && k.cx <= cx + d.w && k.cy <= cy + d.h) return Result::KeepWell;
    const Vec2 c{static_cast<float>(cx) + static_cast<float>(d.w) * 0.5f, static_cast<float>(cy) + static_cast<float>(d.h) * 0.5f};
    for (const Site& s : map_.sites)
        if (distance(s.pos, c) < (t == BuildingType::OilPump ? 2.0f : s.radius()) + static_cast<float>(std::max(d.w, d.h)) * 0.5f) return Result::InCity;
    return Result::Ok;
}

Result World::canUpgrade(PlayerId p, const Building& b) const {
    if (b.owner != p) return Result::NotYours;
    if (!b.done() || b.upgrading()) return Result::Busy;
    if (b.level >= kLevels) return Result::TopLevel;
    if (b.level >= players_[p].tech) return Result::NeedsTech;
    int active = 0;
    for (const Building& o : buildings_) active += o.alive && o.owner == p && o.upgrading();
    if (active >= kMaxUpgrades) return Result::Busy;
    return players_[p].ledger.balance() < data_.upgradeCost(b.type, b.level + 1) ? Result::NoFunds : Result::Ok;
}

Result World::canResearch(PlayerId p) const {
    const Player& me = players_[p];
    if (!mayResearch()) return Result::NotAllowed;
    if (me.tech >= kLevels) return Result::TopLevel;
    if (!has(p, BuildingType::Research)) return Result::NeedsBuilding;
    if (me.research >= 0) return Result::Busy;
    if (std::none_of(buildings_.begin(), buildings_.end(), [&](const Building& b) { return b.alive && b.owner == p && b.type == BuildingType::Hq && b.level >= me.tech; })) return Result::NeedsHq;
    return me.ledger.balance() < data_.levels[static_cast<size_t>(me.tech + 1)].research ? Result::NoFunds : Result::Ok;
}

Result World::canProduce(PlayerId p, const Building& b, UnitType t, int model, int quantity) const {
    if (p >= players_.size() || quantity < 1 || quantity > kQueueMax || t >= UnitType::Count) return Result::Invalid;
    if (model && (model < data_[t].tech || model > b.level || model > players_[p].tech)) return Result::NeedsTech;
    const UnitDef& d = data_.at(t, model ? model : b.level);
    if (b.owner != p) return Result::NotYours;
    if (!allowed(t)) return Result::NotAllowed;
    if (d.producer != b.type || !b.done()) return Result::NeedsBuilding;
    if (d.tech > players_[p].tech || d.tech > b.level) return Result::NeedsTech;
    if (b.upgrading()) return Result::Busy;
    if (static_cast<int>(b.queue.size()) + quantity > kQueueMax) return Result::QueueFull;
    if (d.flies() && freePads(b) < quantity) return Result::NeedsPad;
    int n = headcount(p);
    for (const Building& o : buildings_)
        if (o.alive && o.owner == p) n += static_cast<int>(o.queue.size());
    if (n + quantity > kUnitCap) return Result::QueueFull;
    return players_[p].ledger.balance() / quantity < d.cost ? Result::NoFunds : Result::Ok;
}

uint64_t World::hash() const {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&h](const auto& v) {
        unsigned char raw[sizeof v];
        std::memcpy(raw, &v, sizeof v);
        for (unsigned char c : raw) h = (h ^ c) * 1099511628211ull;
    };
    mix(tick_);
    for (const Unit& u : units_)
        if (u.alive) { mix(u.id); mix(u.owner); mix(u.pos.x); mix(u.pos.y); mix(u.hp); mix(u.level); mix(u.turret); mix(u.cargo); mix(u.well); mix(u.order.type); mix(u.flight); mix(u.alt); mix(u.ammo); mix(u.fuel); mix(u.spotted); mix(u.surfaced); mix(u.plan); mix(u.duty); for (const Rider& r : u.riders) { mix(r.type); mix(r.hp); mix(r.level); } }
    for (const Building& b : buildings_)
        if (b.alive) { mix(b.id); mix(b.owner); mix(b.hp); mix(b.level); mix(b.paidLevel); mix(b.upgrade); mix(b.progress); mix(b.oil); }
    for (const Plan& p : plans_) { mix(p.id); mix(p.now); mix(p.met); mix(p.quiet); mix(p.paused); mix(p.pausedAt); for (const Stage& s : p.stages) { mix(s.timeout); mix(s.support); } }
    for (const SiteState& s : sites_) { mix(s.owner); mix(s.progress); mix(s.ready); }
    for (const Player& p : players_) { const Money m = p.ledger.balance(); mix(m); mix(p.tech); for (uint32_t t : p.peril) mix(t); }
    for (const MissionState::GoalState& g : mission_.goals) { mix(g.status); mix(g.have); }
    for (const MissionState::CueState& c : mission_.cues) { mix(c.due); mix(c.fired); }
    for (const MissionState::Squad& s : mission_.squads) { mix(s.alert); mix(s.sent.x); mix(s.sent.y); }
    return h;
}

void World::mirror(PlayerId me, std::function<void(const Command&)> outlet) {
    mirror_ = me;
    outlet_ = std::move(outlet);
    units_.clear();
    buildings_.clear();
    projectiles_.clear();
    plans_.clear();
    events_.clear();
    nav_ = NavGrid(map_);
    for (Player& p : players_) {
        p.ledger.show(0);
        std::fill(p.vision.begin(), p.vision.end(), static_cast<uint8_t>(0));
    }
}

// ------------------------------------------------------------------------------------ commands

// A new order ends the plan of those it reaches.
Result World::execute(PlayerId p, const Command& c) {
    const Result r = carryOut(p, c);
    if (r != Result::Ok || mirror_ != kNeutral || !(c.type <= CommandType::Retreat || c.type == CommandType::Haul || c.type == CommandType::Board || c.type == CommandType::Land)) return r;
    const auto free = [&](EntityId id) { if (Unit* u = mutableUnit(id); u && u->owner == p && u->plan && (c.type != CommandType::Attack || u->order.target == c.target)) { u->plan = 0; u->duty = Duty::None; } };
    for (EntityId id : c.units) free(id);
    if (c.type == CommandType::Board) free(c.target);
    return r;
}

Result World::carryOut(PlayerId p, const Command& c) {
    if (p >= players_.size()) return Result::Invalid;
    if (over_ || players_[p].defeated) return Result::GameOver;
    if (mirror_ != kNeutral) {
        if (p != mirror_) return Result::NotYours;
        const Building* b = building(c.target);
        const Result r = c.type == CommandType::Place ? canPlace(p, static_cast<BuildingType>(c.what), c.cx, c.cy)
                       : c.type == CommandType::Produce ? (b ? canProduce(p, *b, static_cast<UnitType>(c.what), c.cx, c.cy ? c.cy : 1) : Result::BadTarget) : Result::Ok;
        if (r == Result::Ok) outlet_(c);
        return r;
    }
    Player& me = players_[p];

    const auto ownUnits = [&] {
        std::vector<EntityId> ids;
        for (EntityId id : c.units) {
            const Unit* u = unit(id);
            if (u && u->owner == p && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
            if (ids.size() >= kUnitCap) break;
        }
        return ids;
    };
    const bool goodPos = std::isfinite(c.pos.x) && std::isfinite(c.pos.y) && map_.inside(c.pos);

    switch (c.type) {
    case CommandType::Stop: {
        const auto ids = ownUnits();
        if (ids.empty()) return Result::NotYours;
        for (EntityId id : ids) { Unit& u = *mutableUnit(id); u.order = {OrderType::Idle, u.pos, u.pos, 0, 0}; u.target = 0; }
        return Result::Ok;
    }
    case CommandType::Move:
    case CommandType::AttackMove:
    case CommandType::Retreat: {
        auto ids = ownUnits();
        if (ids.empty()) return Result::NotYours;
        Vec2 goal = c.pos;
        if (c.type == CommandType::Retreat) {
            // Aircraft return to their air base; it needs a free place for them. Ships go to a yard on their own sea.
            bool landing = false;
            Result refusal = Result::NeedsPad;
            std::erase_if(ids, [&](EntityId id) {
                Unit& u = *mutableUnit(id);
                if (def(u).floats()) {
                    if (dock(u)) landing = true;
                    else refusal = Result::NeedsShipyard;
                    return true;
                }
                if (!def(u).flies()) return false;
                if (!takePad(u)) return true;
                u.order = {OrderType::Retreat, u.pos, u.pos, 0, 0};
                u.target = 0;
                landing = true;
                return true;
            });
            if (ids.empty()) return landing ? Result::Ok : refusal;
            // Nearest repair centre, or headquarters when there is none.
            const Vec2 from = unit(ids[0])->pos;
            const Building* best = nullptr;
            for (const Building& b : buildings_) {
                if (!b.alive || b.owner != p || !b.done() || (b.type != BuildingType::Repair && b.type != BuildingType::Hq)) continue;
                if (!best || (b.type == BuildingType::Repair && best->type == BuildingType::Hq) ||
                    (b.type == best->type && distance(b.pos, from) < distance(best->pos, from))) best = &b;
            }
            if (!best) return Result::BadTarget;
            goal = best->pos + Vec2{0, static_cast<float>(def(*best).h) * 0.5f + 1.5f};
        } else if (!goodPos) {
            return Result::Invalid;
        }
        const OrderType o = c.type == CommandType::Move ? OrderType::Move : c.type == CommandType::Retreat ? OrderType::Retreat : OrderType::AttackMove;
        bool any = false;
        for (EntityId id : ids) {
            const Unit& u = *unit(id);
            const MoveClass m = def(u).move;
            any = any || nav_.nearestPassable(m, goal, map_.region(m, map_.index(u.pos)), 40) >= 0;
        }
        if (!any) return Result::Unreachable;
        orderGroup(p, ids, o, goal, 0);
        return Result::Ok;
    }
    case CommandType::Attack: {
        auto ids = ownUnits();
        std::erase_if(ids, [&](EntityId id) { return !def(*unit(id)).weapon.armed(); });
        if (ids.empty()) return Result::NotYours;
        const Unit* tu = unit(c.target);
        const Building* tb = building(c.target);
        if ((!tu && !tb) || allied(tu ? tu->owner : tb->owner, p)) return Result::BadTarget;
        if (tu ? !sees(p, *tu) : !sees(p, *tb)) return Result::NotVisible;
        const Armor armor = tu ? armorOf(*tu) : Armor::Building;
        std::erase_if(ids, [&](EntityId id) { return !data_.harms(def(*unit(id)).weapon, armor); });
        if (ids.empty()) return Result::WrongWeapon;
        orderGroup(p, ids, OrderType::Attack, tu ? tu->pos : tb->pos, c.target);
        return Result::Ok;
    }
    case CommandType::Haul: {
        // Back to work: to the given pumping station, refinery or (extractors) well, or wherever is best.
        auto ids = ownUnits();
        std::erase_if(ids, [&](EntityId id) { return def(*unit(id)).cargo == 0; });
        if (ids.empty()) return Result::NotYours;
        const Building* b = building(c.target);
        if (c.target && (!b || b->owner != p || (b->type != BuildingType::OilPump && b->type != BuildingType::Refinery))) return Result::BadTarget;
        int well = -1;
        if (c.pos.x != 0 || c.pos.y != 0) {
            if (!goodPos) return Result::Invalid;
            for (size_t i = 0; i < map_.wells.size(); ++i) if (distance(map_.wells[i].pos(), c.pos) < 1.5f) well = static_cast<int>(i);
            if (well < 0) return Result::NeedsWell;
            if (nav_.blocked(map_.index(map_.wells[static_cast<size_t>(well)].pos())) || !open(map_.wells[static_cast<size_t>(well)].pos())) return Result::BadTarget;
        }
        // A pumping station fills tankers, a bare well only an extractor.
        if (well >= 0 || (b && b->type == BuildingType::OilPump)) std::erase_if(ids, [&](EntityId id) { return (def(*unit(id)).pump > 0) != (well >= 0); });
        if (ids.empty()) return Result::BadTarget;
        if (well >= 0)  // whoever worked there makes room and finds another one
            for (Unit& u : units_) if (u.alive && u.owner == p && u.well == well) u.well = -1;
        if (well >= 0) me.peril[static_cast<size_t>(well)] = 0;  // the player knows better
        for (EntityId id : ids) {
            Unit& u = *mutableUnit(id);
            u.order = {OrderType::Haul, u.pos, u.pos, 0, 0};
            u.target = 0;
            u.stop = b && b->done() && (b->type == BuildingType::OilPump || u.cargo > 0) ? b->id : 0;
            u.stall = 0;
            u.closest = 1e9f;
            if (well >= 0) { u.well = well; well = -1; }  // one machine to a well: the others look for their own
        }
        return Result::Ok;
    }
    case CommandType::Board: {
        auto ids = ownUnits();
        std::erase_if(ids, [&](EntityId id) { return def(*unit(id)).berth() == 0; });
        if (ids.empty()) return Result::NotYours;
        const Unit* ship = unit(c.target);
        if (!ship || ship->owner != p || def(*ship).hold == 0) return Result::BadTarget;
        return board(std::move(ids), c.target);
    }
    case CommandType::Land: {
        auto ids = ownUnits();
        std::erase_if(ids, [&](EntityId id) { return unit(id)->riders.empty(); });
        if (ids.empty()) return Result::NotYours;
        return goodPos ? land(ids, c.pos) : Result::Invalid;
    }
    case CommandType::PausePlan: {
        if (c.what > 1 || !c.target || c.target > 65535) return Result::Invalid;
        for (Plan& group : plans_) if (group.id == c.target && group.owner == p) {
            if (group.paused == (c.what != 0)) return Result::Ok;
            group.paused = c.what != 0;
            if (group.paused) {
                group.pausedAt = tick_;
                for (Unit& u : units_) if (u.alive && u.plan == group.id) {
                    if (u.flight != Flight::None && u.order.type == OrderType::Retreat) continue;
                    u.order = {OrderType::Idle, u.pos, u.pos};
                    u.target = 0;
                    u.duty = Duty::Wait;
                }
            } else {
                const uint32_t delay = tick_ - group.pausedAt;
                group.since += delay; group.quiet += delay;
                if (group.met) group.met += delay;
                if (group.there) group.there += delay;
                if (group.home && group.now == group.stages.size()) {
                    for (Unit& u : units_) if (u.alive && u.plan == group.id && def(u).floats()) dock(u);
                }
                group.pausedAt = 0;
            }
            return Result::Ok;
        }
        return Result::NotYours;
    }
    case CommandType::SetPlan: return setPlan(p, c, ownUnits());
    case CommandType::SetRally: {
        // One point for as many buildings as were chosen.
        if (c.what > 1 || (!c.what && (!goodPos || !open(c.pos) || map_.terrain(map_.index(c.pos)) == Terrain::Protected))) return Result::Invalid;
        std::vector<EntityId> ids = c.units;
        if (c.target) ids.push_back(c.target);
        Result why = Result::BadTarget;
        bool any = false;
        for (EntityId id : ids) {
            Building* b = mutableBuilding(id);
            if (!b) continue;
            if (b->owner != p) { why = Result::NotYours; continue; }
            if (!gathers(def(*b), b->type)) continue;
            b->hasRally = c.what != 1;
            if (b->hasRally) b->rally = c.pos;
            any = true;
        }
        return any ? Result::Ok : why;
    }
    case CommandType::Place: {
        const BuildingType t = static_cast<BuildingType>(c.what);
        const Result r = canPlace(p, t, c.cx, c.cy);
        if (r != Result::Ok) return r;
        me.ledger.post(tick_, LedgerReason::Construction, -cost(t, c.cx, c.cy, me.tech));
        const EntityId id = spawnBuilding(p, t, c.cx, c.cy, false, me.tech);
        pending_.push_back({EventType::BuildingPlaced, building(id)->pos, {}, p, c.what, id});
        return Result::Ok;
    }
    default: break;
    }

    Building* b = mutableBuilding(c.target);
    if (!b) return Result::BadTarget;
    if (b->owner != p) return Result::NotYours;
    switch (c.type) {
    case CommandType::Produce: {
        const UnitType t = static_cast<UnitType>(c.what);
        const int quantity = c.cy ? c.cy : 1;
        const Result r = canProduce(p, *b, t, c.cx, quantity);
        if (r != Result::Ok) return r;
        const auto model = c.cx ? static_cast<uint8_t>(c.cx) : b->level;
        me.ledger.post(tick_, LedgerReason::Production, -data_.at(t, model).cost * quantity);
        b->queue.insert(b->queue.end(), static_cast<size_t>(quantity), QueueItem{t, 0, model});
        return Result::Ok;
    }
    case CommandType::CancelProduction:
        for (size_t i = b->queue.size(); i-- > 0;)
            if (static_cast<uint8_t>(b->queue[i].type) == c.what && (!c.cx || b->queue[i].level == c.cx)) {
                me.ledger.post(tick_, LedgerReason::Refund, data_.at(b->queue[i].type, b->queue[i].level).cost);
                b->queue.erase(b->queue.begin() + static_cast<std::ptrdiff_t>(i));
                return Result::Ok;
            }
        return Result::BadTarget;
    case CommandType::Sell: {
        if (b->type == BuildingType::Hq) return Result::BadTarget;
        const BuildingDef& d = def(*b);
        for (const QueueItem& q : b->queue) me.ledger.post(tick_, LedgerReason::Refund, data_.at(q.type, q.level).cost);
        if (b->upgrading()) me.ledger.post(tick_, LedgerReason::Refund, data_.upgradeCost(b->type, b->level + 1));
        me.ledger.post(tick_, LedgerReason::Sale, static_cast<Money>(static_cast<double>(data_.at(b->type, b->paidLevel).cost) * 0.5 * static_cast<double>(b->hp / d.hp)));
        release(*b);
        updatePower();
        return Result::Ok;
    }
    case CommandType::Repair:
        if (!b->done()) return Result::Busy;
        b->repairing = !b->repairing;
        return Result::Ok;
    case CommandType::Research:
        if (b->type != BuildingType::Research || !b->done()) return Result::NeedsBuilding;
        if (const Result r = canResearch(p); r != Result::Ok) return r;
        me.ledger.post(tick_, LedgerReason::Research, -data_.levels[static_cast<size_t>(me.tech + 1)].research);
        me.research = 0;
        return Result::Ok;
    case CommandType::Upgrade: {
        const Money price = b->level < kLevels ? data_.upgradeCost(b->type, b->level + 1) : 0;
        if (c.what == 1) {  // called off: the money comes back
            if (!b->upgrading()) return Result::Invalid;
            b->upgrade = -1;
            me.ledger.post(tick_, LedgerReason::Refund, price);
            return Result::Ok;
        }
        if (const Result r = canUpgrade(p, *b); r != Result::Ok) return r;
        me.ledger.post(tick_, LedgerReason::Construction, -price);
        b->upgrade = 0;
        return Result::Ok;
    }
    default: return Result::Invalid;
    }
}

void World::orderGroup(PlayerId p, const std::vector<EntityId>& ids, OrderType type, Vec2 goal, EntityId target) {
    if (type == OrderType::Attack) {
        for (EntityId id : ids) {
            Unit& u = *mutableUnit(id);
            u.order = {type, goal, goal, target, 0};
            u.target = target;
            u.stall = 0;
            u.closest = 1e9f;
            u.away = false;
        }
        return;
    }
    // Aircraft and ships keep more distance from each other, and each kind forms up on its own.
    std::vector<EntityId> flying, rolling, sailing;
    for (EntityId id : ids) (def(*unit(id)).flies() ? flying : def(*unit(id)).floats() ? sailing : rolling).push_back(id);
    if (flying.size() != ids.size() && rolling.size() != ids.size() && sailing.size() != ids.size()) {
        for (const auto* part : {&flying, &rolling, &sailing}) if (!part->empty()) orderGroup(p, *part, type, goal, target);
        return;
    }
    float spacing = !flying.empty() ? 2.2f : !sailing.empty() ? 2.4f : 1.3f;
    for (EntityId id : ids) spacing = std::max(spacing, def(*unit(id)).radius * 2 + 0.08f);
    // Formation: grid points around the goal, nearest first. Units closest to it take the inner places.
    std::vector<Vec2> offsets;
    const int r = static_cast<int>(std::sqrt(static_cast<float>(ids.size()))) + 3;
    for (int y = -r; y <= r; ++y)
        for (int x = -r; x <= r; ++x) offsets.push_back(Vec2{static_cast<float>(x), static_cast<float>(y)} * spacing);
    std::stable_sort(offsets.begin(), offsets.end(), [](Vec2 a, Vec2 b) { return dot(a, a) < dot(b, b); });
    std::vector<uint8_t> taken(offsets.size(), 0);
    float pace = 0;
    // Soldiers can go where vehicles go, but left alone they take a shorter way over the mountains and arrive on their own.
    MoveClass road = MoveClass::Count;
    if (type == OrderType::AttackMove && flying.empty())
        for (EntityId id : ids) {
            const UnitDef& d = def(*unit(id));
            pace = pace > 0 ? std::min(pace, d.speed) : d.speed;
            if (d.move == MoveClass::Tracked || (d.move == MoveClass::Wheeled && road != MoveClass::Tracked)) road = d.move;
        }
    std::vector<EntityId> order = ids;
    std::stable_sort(order.begin(), order.end(), [&](EntityId a, EntityId b) { return distance(unit(a)->pos, goal) < distance(unit(b)->pos, goal); });
    for (EntityId id : order) {
        Unit& u = *mutableUnit(id);
        const MoveClass m = def(u).move;
        const int region = map_.region(m, map_.index(u.pos));
        const int base = nav_.nearestPassable(m, goal, region, 40);
        if (base < 0) continue;
        const Vec2 centre = nav_.passable(m, goal) && map_.region(m, map_.index(goal)) == region ? goal : map_.centre(base);
        Vec2 slot = centre;
        for (size_t i = 0; i < offsets.size(); ++i) {
            const Vec2 q = centre + offsets[i];
            if (taken[i] || !nav_.passable(m, q) || map_.region(m, map_.index(q)) != region) continue;
            taken[i] = 1;
            slot = q;
            break;
        }
        u.order = {type, centre, slot, 0, pace, {}, road};
        u.target = 0;
        u.away = false;
        u.stall = 0;
        u.closest = 1e9f;
    }
}

void World::release(Building& b) {
    const BuildingDef& d = def(b);
    nav_.block(b.cx, b.cy, d.w, d.h, false);
    b.alive = false;
    b.queue.clear();
}

// ------------------------------------------------------------------------------------ simulation

void World::tick() {
    events_.swap(pending_);  // commands accepted since the last tick
    pending_.clear();
    if (over_) return;
    ++tick_;
    if (tick_ % 5 == 0) { updatePower(); updateSites(); }
    if (tick_ % kTicksPerSecond == 0) updateEconomy();
    rebuildBuckets();
    updateBuildings();
    updatePlans();
    for (Unit& u : units_) {
        if (!u.alive) continue;
        if (u.flight == Flight::None) updateUnit(u);
        else updateAircraft(u);
    }
    updateTransports();
    separate();
    updateProjectiles();
    if (tick_ % 5 == 0) updateVision();
    checkVictory();
}

void World::updatePower() {
    for (Player& p : players_) p.powerMade = p.powerUsed = 0;
    for (const Building& b : buildings_) {
        if (!b.alive || !b.done()) continue;
        const int w = def(b).power;
        (w > 0 ? players_[b.owner].powerMade : players_[b.owner].powerUsed) += std::abs(w);
    }
}

void World::updateEconomy() {
    for (size_t i = 0; i < players_.size(); ++i) {
        Player& p = players_[i];
        if (p.defeated) continue;
        const PlayerId id = static_cast<PlayerId>(i);
        double base = 0, share = 1;
        for (const Building& b : buildings_) {
            if (!b.alive || b.owner != id || !b.done()) continue;
            const double income = static_cast<double>(def(b).income);
            if (b.type == BuildingType::Logistics) { base += income * share; share *= 0.75; }  // each extra centre adds less
            else base += income;
        }
        Money site = 0;
        for (size_t s = 0; s < sites_.size(); ++s)
            if (sites_[s].owner == id) site += siteIncome(s);
        Money upkeep = 0;
        for (const Unit& u : units_)
            if (u.alive && u.owner == id) {
                upkeep += def(u).upkeep;
                for (const Rider& r : u.riders) upkeep += data_.at(r.type, r.level).upkeep;
            }
        const Money baseIncome = std::llround(base) + trade(id);
        const size_t second = static_cast<size_t>(tick_ / kTicksPerSecond);
        Money oil = 0;
        for (Money m : p.oilSold) oil += m;
        p.oilPerSecond = oil / std::clamp<Money>(static_cast<Money>(second), 1, static_cast<Money>(p.oilSold.size()));
        p.oilSold[(second + 1) % p.oilSold.size()] = 0;
        for (Building& b : buildings_) {
            const int well = b.alive && b.owner == id && b.done() && b.type == BuildingType::OilPump ? map_.wellAt(b.cx, b.cy) : -1;
            if (well < 0) continue;
            const double rate = static_cast<double>(def(b).pump) * static_cast<double>(map_.wells[static_cast<size_t>(well)].yield * p.powerFactor());
            b.oil = std::min<Money>(def(b).store, b.oil + std::llround(rate));
        }
        p.incomePerSecond = baseIncome + site + p.oilPerSecond;
        p.upkeepPerSecond = upkeep;
        p.ledger.post(tick_, LedgerReason::BaseIncome, baseIncome);
        if (site) p.ledger.post(tick_, LedgerReason::SiteIncome, site);
        const Money pay = std::min(upkeep, p.ledger.balance());
        if (pay) p.ledger.post(tick_, LedgerReason::Upkeep, -pay);
        p.unpaid = pay < upkeep;
        for (Unit& u : units_)
            if (u.alive && u.owner == id) {
                u.supplied = !p.unpaid;
                if (u.level < kMendLevel || !u.supplied || tick_ < u.struck + kMendQuiet * kTicksPerSecond) continue;
                const float full = def(u).hp * kMendTo;
                if (u.hp < full) u.hp = std::min(full, u.hp + def(u).hp * kMendRate);
            }

        const auto heal = [&](float& hp, float maxHp, float perSecond, Money fullCost) {
            if (hp >= maxHp) return;
            const float gain = std::min(maxHp - hp, maxHp * perSecond);
            const Money cost = std::llround(static_cast<double>(fullCost) * static_cast<double>(gain / maxHp));
            if (p.ledger.post(tick_, LedgerReason::Repair, -cost)) hp += gain;
        };
        for (Building& b : buildings_) {
            if (!b.alive || b.owner != id || !b.done()) continue;
            const BuildingDef& d = def(b);
            if (b.repairing) {
                heal(b.hp, d.hp, 0.015f, d.cost ? d.cost * 3 / 10 : 1000 * kCredit);
                if (b.hp >= d.hp) b.repairing = false;
            }
            if (d.pads && !p.lowPower())
                for (Unit& u : units_)
                    if (u.alive && u.base == b.id && u.flight == Flight::Parked) heal(u.hp, def(u).hp, 0.025f, def(u).cost * 15 / 100);
            const bool workshop = (b.type == BuildingType::Repair || d.coast) && !p.lowPower();
            if (!workshop && b.type != BuildingType::Hq) continue;
            const float help = support(id, b.pos) * d.work;
            for (Unit& u : units_) {
                if (!u.alive || u.owner != id || u.flight != Flight::None || distanceTo(b, u.pos) > 5) continue;
                const UnitDef& ud = def(u);
                const bool here = d.coast ? ud.floats() : b.type == BuildingType::Hq ? ud.armor == Armor::Infantry : ud.walks() && ud.armor != Armor::Infantry;
                if (here) heal(u.hp, ud.hp, 0.05f * help, ud.cost * 15 / 100);
            }
        }
    }
}

void World::updateSites() {
    const float step = 5 * kDt / kCaptureSeconds;
    for (size_t i = 0; i < sites_.size(); ++i) {
        const Site& site = map_.sites[i];
        if (site.isProtected || !open(site.pos)) continue;
        SiteState& s = sites_[i];
        if (s.owner != kNeutral && std::any_of(units_.begin(), units_.end(), [&](const Unit& u) {  // armed enemies in the streets
                return u.alive && def(u).walks() && def(u).weapon.armed() && !allied(u.owner, s.owner) && (def_ || !players_[u.owner].defeated) && distance(u.pos, site.pos) < site.radius();
            })) {
            s.ready = std::max(kLeastReady, s.ready - 0.015f * 5 * kDt);
            s.harmed = tick_;
        } else if (s.ready < 1 && !harmed(i)) s.ready = std::min(1.0f, s.ready + 5 * kDt / kRecovery);
        PlayerId present = kNeutral;
        bool contested = false;
        for (const Unit& u : units_) {
            if (!u.alive || !def(u).walks() || distance(u.pos, site.pos) > kCaptureRadius || (!def_ && players_[u.owner].defeated)) continue;  // only troops on the ground hold a city
            if (present == kNeutral) present = u.owner;
            else if (!allied(present, u.owner)) contested = true;
        }
        if (contested) continue;
        // Nobody takes a city from a comrade, unless that one is out of the war.
        if (present != kNeutral && present != s.owner && (!allied(present, s.owner) || players_[s.owner].defeated)) {
            if (!allied(s.capturer, present)) { s.capturer = present; s.progress = 0; }
            present = s.capturer;
            s.progress += step;
            if (s.progress >= 1) {
                if (s.owner != kNeutral) s.ready = std::min(s.ready, kFallen);
                s.owner = present;
                s.capturer = kNeutral;
                s.progress = 0;
                s.seat = false;
                ++players_[present].stats.sitesTaken;
                emit({EventType::SiteTaken, site.pos, {}, present, static_cast<uint8_t>(i)});
            }
        } else if (s.progress > 0) {
            s.progress = std::max(0.0f, s.progress - step);
            if (s.progress == 0) s.capturer = kNeutral;
        }
    }
}

void World::updateBuildings() {
    for (size_t i = 0; i < players_.size(); ++i) {
        Player& p = players_[i];
        if (p.research < 0 || !has(static_cast<PlayerId>(i), BuildingType::Research)) continue;
        float lab = 1;
        for (const Building& b : buildings_) if (b.alive && b.owner == i && b.type == BuildingType::Research && b.done()) lab = std::max(lab, def(b).work);
        p.research += kDt / data_.levels[static_cast<size_t>(p.tech + 1)].researchTime * lab * p.powerFactor();
        if (p.research >= 1) {
            p.research = -1;
            ++p.tech;
            // Change in place so IDs, orders, rally points and paid queue entries survive.
            for (Building& b : buildings_) {
                if (!b.alive || b.owner != i || b.level >= p.tech) continue;
                const float health = b.hp / def(b).hp;
                if (b.upgrading()) {
                    p.ledger.post(tick_, LedgerReason::Refund, data_.upgradeCost(b.type, b.level + 1));
                    b.upgrade = -1;
                }
                b.level = static_cast<uint8_t>(p.tech);
                b.hp = health * def(b).hp;
            }
            emit({EventType::ResearchDone, {}, {}, static_cast<PlayerId>(i), static_cast<uint8_t>(p.tech)});
        }
    }
    for (size_t i = 0; i < buildings_.size(); ++i) {
        Building& b = buildings_[i];
        if (!b.alive || players_[b.owner].defeated) continue;
        const BuildingDef& d = def(b);
        Player& p = players_[b.owner];
        if (!b.done()) {
            const float step = kDt / buildTime(b.type, b.cx, b.cy);
            b.progress = std::min(1.0f, b.progress + step);
            b.hp = std::min(d.hp, b.hp + d.hp * 0.8f * step);
            if (b.done()) {
                if (b.hp > d.hp * 0.995f) b.hp = d.hp;  // many small float steps end just short of full
                ++p.stats.buildingsBuilt;
                emit({EventType::BuildingDone, b.pos, {}, b.owner, static_cast<uint8_t>(b.type), b.id});
                if (b.type == BuildingType::Refinery)  // comes with a machine that draws oil and a tanker for the pumping stations
                    for (const UnitType t : {UnitType::Extractor, UnitType::Tanker})
                        if (allowed(t))
                            if (Unit* u = mutableUnit(spawnUnit(b.owner, t, b.pos + Vec2{t == UnitType::Tanker ? 1.2f : -0.6f, static_cast<float>(d.h) * 0.5f + 0.8f}, b.level))) u->order.type = OrderType::Haul;
            }
            continue;
        }
        if (b.upgrading()) {
            b.upgrade += kDt / data_.upgradeTime(b.type, b.level + 1) * p.powerFactor();
            if (b.upgrade >= 1) {
                const float part = b.hp / d.hp;
                ++b.level;
                b.paidLevel = b.level;
                b.upgrade = -1;
                b.hp = def(b).hp * part;
                emit({EventType::Upgraded, b.pos, {}, b.owner, static_cast<uint8_t>(b.type), b.id, static_cast<float>(b.level)});
                continue;  // `d` is that of the old level
            }
        }
        for (size_t line = 0; !b.upgrading() && line < static_cast<size_t>(d.lines) && line < b.queue.size();) {
            QueueItem& q = b.queue[line];
            const UnitDef& ud = data_.at(q.type, q.level);
            q.progress += kDt / ud.buildTime * d.speed * p.powerFactor() * support(b.owner, b.pos);
            if (q.progress < 1) { ++line; continue; }
            {
                const UnitType t = q.type;
                const int level = q.level;
                b.queue.erase(b.queue.begin() + static_cast<std::ptrdiff_t>(line));
                const float bow = map_.seaward(b.cx, b.cy, d.w, d.h);
                const Vec2 door = d.coast ? harbour(b) : b.pos + Vec2{0, static_cast<float>(d.h) * 0.5f + 0.8f};
                const EntityId id = spawnUnit(b.owner, t, door, level);
                if (Unit* u = mutableUnit(id); u && ud.floats()) u->heading = u->turret = bow;
                if (Unit* u = mutableUnit(id); u && ud.flies()) {  // rolls out of the hangar onto its parking place
                    u->flight = Flight::Parked;
                    u->alt = u->speed = 0;
                    takePad(*u);
                    u->pos = padPos(b, u->pad);
                    u->heading = -kPi / 2;
                }
                if (id) {
                    ++p.stats.unitsBuilt;
                    emit({EventType::UnitBuilt, unit(id)->pos, {}, b.owner, static_cast<uint8_t>(t), id});
                    if (ud.cargo) mutableUnit(id)->order.type = OrderType::Haul;
                    else if (ud.flies()) { if (b.hasRally) orderGroup(b.owner, {id}, data_.harmsAir(ud.weapon) || ud.hovers() ? OrderType::AttackMove : OrderType::Move, b.rally, 0); }  // guards the place until the fuel calls it back
                    else {
                        const int region = map_.region(ud.move, map_.index(unit(id)->pos));
                        const bool reachable = b.hasRally && nav_.nearestPassable(ud.move, b.rally, region, 8) >= 0;
                        const Vec2 exit = door + (d.coast ? direction(bow) * 3.5f : Vec2{0, 2.5f});
                        orderGroup(b.owner, {id}, reachable ? OrderType::AttackMove : OrderType::Move, reachable ? b.rally : exit, 0);
                    }
                } else {
                    p.ledger.post(tick_, LedgerReason::Refund, ud.cost);
                }
            }
        }
        if (d.weapon.armed() && !p.lowPower()) {
            b.cooldown = std::max(0.0f, b.cooldown - kDt);
            Aim a{};
            if (!aimAt(b.target, b.owner, b.pos, a) || !canHit(b.pos, kBuildingEye, d.weapon, a)) {
                b.target = (tick_ + i) % 6 == 0 ? acquire(b.owner, b.pos, d.weapon, 0, kBuildingEye) : 0;
                if (!aimAt(b.target, b.owner, b.pos, a)) continue;
            }
            const float diff = wrapAngle(std::atan2(a.pos.y - b.pos.y, a.pos.x - b.pos.x) - b.turret);
            b.turret = wrapAngle(b.turret + std::clamp(diff, -d.turretRate * kDt, d.turretRate * kDt));
            if (std::abs(diff) < 0.12f && b.cooldown <= 0) {
                b.cooldown = d.weapon.reload;
                fire(b.id, b.owner, b.pos, kBuildingEye, d.weapon, b.target, a);
            }
        }
    }
}

// ------------------------------------------------------------------------------------ units

void World::rebuildBuckets() {
    std::fill(bucketHead_.begin(), bucketHead_.end(), -1);
    bucketNext_.assign(units_.size(), -1);
    for (size_t i = 0; i < units_.size(); ++i) {
        if (!units_[i].alive) continue;
        int& head = bucketHead_[static_cast<size_t>(static_cast<int>(units_[i].pos.y) / kBucket * bucketsW_ + static_cast<int>(units_[i].pos.x) / kBucket)];
        bucketNext_[i] = head;
        head = static_cast<int>(i);
    }
}

void World::updateUnit(Unit& u) {
    const UnitDef& d = def(u);
    const Weapon& w = d.weapon;
    u.moving = false;
    u.cooldown = std::max(0.0f, u.cooldown - kDt * (u.supplied ? 1.0f : 0.7f));
    u.surfaced = std::max(0.0f, u.surfaced - kDt);
    const float eye = eyeOf(d);

    Aim a{};
    bool hasTarget = aimAt(u.target, u.owner, u.pos, a);
    if (!hasTarget) u.target = 0;
    const bool chosen = u.order.type == OrderType::Attack && u.target == u.order.target && hasTarget;
    if (!chosen && u.order.type != OrderType::Retreat && (tick_ + slotOf(u.id)) % 6 == 0) {
        // On an attack-move, units also turn towards enemies slightly out of range.
        u.target = acquire(u.owner, u.pos, w, u.order.type == OrderType::AttackMove ? 3.0f : 0.0f, eye);
        hasTarget = aimAt(u.target, u.owner, u.pos, a);
    }
    const bool inRange = hasTarget && canHit(u.pos, eye, w, a);

    switch (u.order.type) {
    case OrderType::Idle: break;
    case OrderType::Haul: d.pump > 0 ? extract(u) : haul(u); break;
    case OrderType::Move:
    case OrderType::Retreat:
        if (follow(u, u.order.goal, u.order.slot)) u.order.type = OrderType::Idle;
        break;
    case OrderType::AttackMove:
        if (inRange) break;
        if (hasTarget && a.gap > w.range) follow(u, a.pos, a.pos);
        else if (follow(u, u.order.goal, u.order.slot)) u.order.type = OrderType::Idle;
        break;
    case OrderType::Attack: {
        const bool exists = isBuildingId(u.order.target) ? building(u.order.target) != nullptr : unit(u.order.target) != nullptr;
        if (!exists) { u.order = {OrderType::Idle, u.pos, u.pos, 0, 0}; break; }
        if (chosen && inRange) break;
        if (chosen) {
            u.order.goal = a.pos;
            // Far away, a slightly stale goal is good enough and lets the group share one path.
            if (a.gap > 14) u.order.goal = {std::floor(a.pos.x / 4) * 4 + 2, std::floor(a.pos.y / 4) * 4 + 2};
            if (w.minRange > 0 && a.gap < w.minRange) break;
            follow(u, u.order.goal, a.gap > 14 ? u.order.goal : a.pos);
        } else {
            Aim t{};
            if (aimAt(u.order.target, u.owner, u.pos, t)) u.target = u.order.target;            // back in sight
            else if (follow(u, u.order.goal, u.order.goal)) u.order.type = OrderType::Idle;      // lost at its last position
        }
        break;
    }
    case OrderType::Board: {
        const Unit* ship = unit(u.order.target);
        if (!ship || room(*ship) < d.berth()) { u.order = {OrderType::Idle, u.pos, u.pos, 0, 0}; break; }
        if (!follow(u, u.order.goal, u.order.slot)) break;
        u.stall = 0;        // wait for the ramp, and move up when others have boarded
        u.closest = 1e9f;
        if (ship->order.type == OrderType::Idle && distance(u.pos, ship->pos) > kBoardRange + 3) u.order.type = OrderType::Idle;  // it lies somewhere else now
        break;
    }
    case OrderType::Land: follow(u, u.order.goal, u.order.slot); break;  // updateTransports() does the rest
    }

    // Aim and fire. Without a turret the whole unit has to stop and face the target.
    const float rest = u.heading;
    float& gun = d.turret ? u.turret : u.heading;
    const float rate = (d.turret ? d.turretRate : d.turnRate) * kDt;
    if (inRange && (d.turret || !u.moving)) {
        const float diff = wrapAngle(std::atan2(a.pos.y - u.pos.y, a.pos.x - u.pos.x) - gun);
        gun = wrapAngle(gun + std::clamp(diff, -rate, rate));
        if (std::abs(diff) < 0.12f && u.cooldown <= 0) {
            u.cooldown = w.reload;
            if (d.dives()) u.surfaced = kSurfaceSeconds;
            fire(u.id, u.owner, u.pos, eye, w, u.target, a);
        }
    } else if (d.turret) {
        u.turret = wrapAngle(u.turret + std::clamp(wrapAngle(rest - u.turret), -rate, rate));
    }
    if (!d.turret) u.turret = u.heading;
    if (d.floats() && !u.moving) u.speed = std::max(0.0f, u.speed - 2 * kDt);
}

// ------------------------------------------------------------------------------------ oil

EntityId World::pickPump(const Unit& u) const {
    EntityId best = 0;
    float bestScore = -1e9f;
    for (const Building& b : buildings_) {
        if (!b.alive || b.owner != u.owner || b.type != BuildingType::OilPump || !b.done()) continue;
        // Oil that other tankers are already on their way to does not count.
        float oil = static_cast<float>(b.oil) / kCredit;
        for (const Unit& o : units_)
            if (o.alive && o.id != u.id && o.stop == b.id && o.order.type == OrderType::Haul) oil -= static_cast<float>(def(o).cargo - o.cargo) / kCredit;
        const float score = std::min(oil, 400.0f) - 6 * distance(b.pos, u.pos);
        if (score > bestScore) { bestScore = score; best = b.id; }
    }
    return best;
}

EntityId World::pickRefinery(const Unit& u) const {
    const Building* best = nullptr;
    for (const Building& b : buildings_)
        if (b.alive && b.owner == u.owner && b.type == BuildingType::Refinery && b.done() && (!best || distance(b.pos, u.pos) < distance(best->pos, u.pos))) best = &b;
    return best ? best->id : 0;
}

bool World::reach(Unit& u, const Building& b) {
    if (distanceTo(b, u.pos) <= kDockRange) return true;
    const Vec2 door = b.pos + Vec2{0, static_cast<float>(def(b).h) * 0.5f + 0.7f};
    // Blocked by others at the gate, or no way through: look again after a moment.
    if (follow(u, door, door) && distanceTo(b, u.pos) > kDockRange + 1.5f && u.stall > 3) headFor(u, 0);
    return false;
}

bool World::deliver(Unit& u, const Building& refinery) {
    if (!reach(u, refinery)) return false;
    Player& p = players_[u.owner];
    const Money sell = std::min(static_cast<Money>(static_cast<float>(kLoadRate / kTicksPerSecond) * p.powerFactor()), u.cargo);
    const Money price = static_cast<Money>(static_cast<float>(sell) * def(refinery).work);  // a better refinery gets more out of it
    if (sell > 0 && p.ledger.post(tick_, LedgerReason::Oil, price)) {
        u.cargo -= sell;
        p.stats.oilSold += price;
        p.oilSold[(tick_ / kTicksPerSecond + 1) % p.oilSold.size()] += price;
    }
    return u.cargo == 0;
}

// A tanker: from the pumping stations to the refinery and back.
void World::haul(Unit& u) {
    const Money full = def(u).cargo;
    Building* b = mutableBuilding(u.stop);
    if (!b || !b->done()) {
        headFor(u, u.cargo * 10 >= full * 6 ? pickRefinery(u) : pickPump(u));
        if (!u.stop && u.cargo > 0) headFor(u, pickRefinery(u));
        b = mutableBuilding(u.stop);
        if (!b) return;  // nothing to do yet: wait here
    }
    if (b->type == BuildingType::Refinery) {
        if (deliver(u, *b)) headFor(u, pickPump(u));
        return;
    }
    if (!reach(u, *b)) return;
    const Money take = std::min({kLoadRate / kTicksPerSecond, full - u.cargo, b->oil});
    b->oil -= take;
    u.cargo += take;
    if (u.cargo >= full || (b->oil == 0 && u.cargo * 10 >= full * 6)) {
        headFor(u, pickRefinery(u));
    } else if (b->oil == 0 && (tick_ + slotOf(u.id)) % kTicksPerSecond == 0) {
        headFor(u, pickPump(u));  // perhaps another station has more waiting
    }
}

// Whether an extractor can draw oil from this well: nothing stands on it, and no other machine has it.
bool World::workable(const Unit& u, int well) const {
    const Vec2 at = map_.wells[static_cast<size_t>(well)].pos();
    if (nav_.blocked(map_.index(at)) || !open(at)) return false;
    for (const Unit& o : units_)
        if (o.alive && o.id != u.id && o.well == well && o.order.type == OrderType::Haul && (o.owner == u.owner || pumping(o))) return false;
    return true;
}

// The well that earns the most per second, driving included. Wells where the owner sees armed enemies are left alone,
// and for some minutes those near which a machine was lost.
int World::pickWell(const Unit& u) const {
    const UnitDef& d = def(u);
    const Building* home = building(pickRefinery(u));
    const int region = map_.region(d.move, map_.index(u.pos));
    int best = -1;
    float least = 1e9f;
    for (size_t i = 0; i < map_.wells.size(); ++i) {
        if (players_[u.owner].peril[i] > tick_) continue;
        const Well& w = map_.wells[i];
        const float way = distance(u.pos, w.pos()) + distance(home ? home->pos : u.pos, w.pos());
        const float time = way / d.speed + static_cast<float>(d.cargo) / (static_cast<float>(d.pump) * w.yield);
        if (time >= least || map_.region(d.move, map_.index(w.pos())) != region || !workable(u, static_cast<int>(i))) continue;
        bool safe = true;
        for (const Unit& o : units_)
            if (o.alive && !allied(o.owner, u.owner) && data_.harms(def(o).weapon, d.armor) && distance(o.pos, w.pos()) < 10 && sees(u.owner, o)) { safe = false; break; }
        for (const Building& o : buildings_)
            if (o.alive && !allied(o.owner, u.owner) && def(o).weapon.armed() && data_.harms(def(o).weapon, d.armor) && distance(o.pos, w.pos()) < def(o).weapon.range + 2 && sees(u.owner, o)) { safe = false; break; }
        if (safe) { least = time; best = static_cast<int>(i); }
    }
    return best;
}

namespace {
// The side of a well an extractor stands on: the nearest of the four between the guard posts.
Vec2 sideOf(Vec2 off) { return std::fabs(off.x) > std::fabs(off.y) ? Vec2{off.x < 0 ? -1.0f : 1.0f, 0} : Vec2{0, off.y < 0 ? -1.0f : 1.0f}; }
}  // namespace

bool World::pumping(const Unit& u) const {
    if (!def(u).pump || u.order.type != OrderType::Haul || u.stop || u.well < 0 || u.moving) return false;
    const Vec2 off = u.pos - map_.wells[static_cast<size_t>(u.well)].pos();
    const Vec2 out = sideOf(off);
    return length(off) < kDockRange && std::fabs(wrapAngle(std::atan2(out.y, out.x) - u.heading)) < 0.05f;
}

// An extractor: drives to a free well, turns its mast to it, fills its own tank and takes the oil to the refinery.
void World::extract(Unit& u) {
    const UnitDef& d = def(u);
    const bool check = (tick_ + slotOf(u.id)) % kTicksPerSecond == 0;
    if (u.stop) {
        const Building* b = building(u.stop);
        if (!b || !b->done() || b->type != BuildingType::Refinery || deliver(u, *b)) headFor(u, 0);
        return;
    }
    if (u.cargo >= d.cargo) {
        if (check) headFor(u, pickRefinery(u));  // without one it waits with a full tank
        return;
    }
    if (u.well >= 0) {
        const auto i = static_cast<size_t>(u.well);
        const bool turnBack = players_[u.owner].peril[i] > tick_ && distance(u.pos, map_.wells[i].pos()) > 12;  // whoever is there already works on
        if (nav_.blocked(map_.index(map_.wells[i].pos())) || (check && (turnBack || !workable(u, u.well)))) u.well = -1;
    }
    if (u.well < 0) {
        if (!check) return;
        u.well = pickWell(u);
        u.stall = 0;
        u.closest = 1e9f;
        if (u.well < 0) { if (u.cargo > 0) headFor(u, pickRefinery(u)); return; }  // nowhere to go: sell what there is and look again
    }
    const Well& w = map_.wells[static_cast<size_t>(u.well)];
    const Vec2 out = sideOf(u.pos - w.pos()), stand = w.pos() + out * kWellStand;
    const float gap = distance(u.pos, w.pos());
    if (distance(u.pos, stand) > 0.12f && !(gap < kDockRange && u.stall > 1.5f)) {
        if (follow(u, w.pos(), stand) && gap > kDockRange && u.stall > 3) u.well = -1;
        if (distance(u.pos, stand) > 0.2f) return;
    }
    const float turn = wrapAngle(std::atan2(out.y, out.x) - u.heading), step = d.turnRate * kDt;  // the mast is at the rear
    u.heading = wrapAngle(u.heading + std::clamp(turn, -step, step));
    if (!pumping(u)) return;
    u.cargo = std::min(d.cargo, u.cargo + static_cast<Money>(std::llround(static_cast<double>(d.pump) * static_cast<double>(w.yield) / kTicksPerSecond)));
    if (u.cargo >= d.cargo) headFor(u, pickRefinery(u));
}

bool World::follow(Unit& u, Vec2 goal, Vec2 slot) {
    MoveClass m = def(u).move;
    const float left = distance(u.pos, slot);
    if (left < 0.2f) return true;
    if (left < u.closest - 0.05f) { u.closest = left; u.stall = 0; }
    else u.stall += kDt;
    if (left < 4 && u.stall > 1.5f) return true;  // someone else has the spot; close enough

    const int here = map_.index(u.pos);
    if (!nav_.cost(m, here)) {  // a building went up on top of us
        const int out = nav_.nearestPassable(m, u.pos, 0, 12);
        if (out >= 0) drive(u, map_.centre(out), 0);
        return out < 0;
    }
    // A convoy can hang on a diagonal corner. Fall back to the adjacent flow cell
    // until progress resumes, without allocating a second route for each straggler.
    const bool stuck = left < 18 && u.stall > 8;
    if (!stuck && left < 9 && nav_.lineClear(m, u.pos, slot, 255)) {
        drive(u, slot, left);
        return false;
    }
    int g = map_.index(goal);
    if (const MoveClass r = u.order.road; r < MoveClass::Air && nav_.cost(r, here) && nav_.cost(r, g) && map_.region(r, g) == map_.region(r, here)) m = r;
    if (!nav_.cost(m, g) || map_.region(m, g) != map_.region(m, here)) g = nav_.nearestPassable(m, goal, map_.region(m, here), 40);
    if (g < 0) return true;
    FlowField& field = paths_.get(m, g);
    if (!field.reach(here)) return true;
    int cell = field.next(here);
    if (cell == here) return true;
    // Look a few cells ahead and cut straight across when that is no slower.
    const uint8_t worst = std::max(nav_.cost(m, here), nav_.cost(m, cell));
    Vec2 waypoint = map_.centre(cell);
    for (int i = 0; !stuck && i < 5; ++i) {
        const int n = field.next(cell);
        if (n == cell || !nav_.lineClear(m, u.pos, map_.centre(n), worst)) break;
        cell = n;
        waypoint = map_.centre(n);
    }
    drive(u, waypoint, 1e9f);
    return false;
}

void World::drive(Unit& u, Vec2 waypoint, float stopWithin) {
    const UnitDef& d = def(u);
    const Vec2 to = waypoint - u.pos;
    const float left = length(to);
    if (left < 1e-3f) return;
    const float want = std::atan2(to.y, to.x);
    const float turn = d.turnRate * kDt;
    u.heading = wrapAngle(u.heading + std::clamp(wrapAngle(want - u.heading), -turn, turn));
    const float face = std::max(0.0f, std::cos(wrapAngle(want - u.heading)));

    const uint8_t cost = nav_.cost(d.move, map_.index(u.pos));
    const float top = u.order.pace > 0 ? std::min(d.speed, u.order.pace) : d.speed;
    float speed = top * 10.0f / static_cast<float>(cost ? cost : 10) * face * face;
    if (d.armor != Armor::Infantry && u.hp < d.hp * 0.35f) speed *= 0.7f;
    if (!u.supplied) speed *= 0.75f;
    if (d.floats()) speed = u.speed = std::min(speed, u.speed + 1.4f * kDt);  // a hull takes time to gather way
    const float step = std::min(speed * kDt, stopWithin);
    // Up close head straight for the point, otherwise a turning vehicle would circle it.
    const Vec2 dir = left < 0.7f ? to * (1 / left) : direction(u.heading);
    const Vec2 p = u.pos + dir * step;
    const auto ok = [&](Vec2 q) { return map_.inside(q) && (!cost || nav_.passable(d.move, q)); };
    const Vec2 was = u.pos;
    if (ok(p)) u.pos = p;
    else if (ok({p.x, u.pos.y})) u.pos.x = p.x;
    else if (ok({u.pos.x, p.y})) u.pos.y = p.y;
    u.moving = was.x != u.pos.x || was.y != u.pos.y;
}

void World::separate() {
    rebuildBuckets();
    for (size_t i = 0; i < units_.size(); ++i) {
        Unit& a = units_[i];
        if (!a.alive || (a.flight != Flight::None && a.flight != Flight::Air)) continue;
        if (a.flight == Flight::None && nav_.blocked(map_.index(a.pos))) {  // something was built where it stood: it rolls out
            const MoveClass move = def(a).move;
            if (const int out = nav_.nearestPassable(move, a.pos, map_.region(move, map_.index(a.pos)), 8); out >= 0) {
                const Vec2 to = map_.centre(out) - a.pos;
                a.pos = a.pos + to * std::min(1.0f, 3 * kDt / std::max(1e-3f, length(to)));
                if (a.order.type == OrderType::Idle) a.order.goal = a.order.slot = map_.centre(out);
                continue;
            }
        }
        const float ra = def(a).radius;
        const int bx = static_cast<int>(a.pos.x) / kBucket, by = static_cast<int>(a.pos.y) / kBucket;
        for (int y = std::max(0, by - 1); y <= std::min(bucketsH_ - 1, by + 1); ++y)
            for (int x = std::max(0, bx - 1); x <= std::min(bucketsW_ - 1, bx + 1); ++x)
                for (int j = bucketHead_[static_cast<size_t>(y * bucketsW_ + x)]; j >= 0; j = bucketNext_[static_cast<size_t>(j)]) {
                    if (j <= static_cast<int>(i)) continue;
                    Unit& b = units_[static_cast<size_t>(j)];
                    if (a.flight != b.flight || def(a).dives() != def(b).dives()) continue;  // aircraft pass over what is on the ground, submarines under it
                    const float gap = ra + def(b).radius;
                    Vec2 d = b.pos - a.pos;
                    float len = length(d);
                    if (len >= gap) continue;
                    if (len < 1e-3f) { d = direction(static_cast<float>(i) * 2.4f); len = 1; }
                    const Vec2 push = d * ((gap - std::min(len, gap)) * 0.3f / len);
                    if (nav_.passable(def(a).move, a.pos - push)) a.pos = a.pos - push;
                    if (nav_.passable(def(b).move, b.pos + push)) b.pos = b.pos + push;
                }
    }
}

// ------------------------------------------------------------------------------------ combat

bool World::aimAt(EntityId target, PlayerId by, Vec2 from, Aim& out) const {
    if (const Unit* u = unit(target)) {
        if (allied(u->owner, by) || !sees(by, *u)) return false;
        out = {u->pos, armorOf(*u), distance(from, u->pos), u->aloft() ? u->alt : 0.5f};
        return true;
    }
    if (const Building* b = building(target)) {
        if (allied(b->owner, by) || !sees(by, *b)) return false;
        out = {b->pos, Armor::Building, distanceTo(*b, from), 0.5f};
        return true;
    }
    return false;
}

bool World::canHit(Vec2 from, float eye, const Weapon& w, const Aim& a) const {
    const bool air = eye > 1 || a.high > 1;
    const float above = air ? 0 : map_.surface(from) - map_.surface(a.pos);
    const float range = w.range * (1 + std::clamp(above * 0.1f, 0.0f, 0.15f));  // high ground reaches further
    if (a.gap > range || a.gap < w.minRange || !data_.harms(w, a.armor)) return false;
    return w.warhead == Warhead::Shell || map_.lineOfSight(from, eye, a.pos, a.high);
}

EntityId World::acquire(PlayerId owner, Vec2 pos, const Weapon& w, float extra, float eye) const {
    if (!w.armed()) return 0;
    const float reach = w.range * 1.15f + extra;
    const bool afloat = map_.terrain(map_.index(pos)) == Terrain::Sea;
    EntityId best = 0;
    float bestScore = 0;
    const auto consider = [&](EntityId id, float weight) {
        Aim a{};
        if (!aimAt(id, owner, pos, a) || a.gap > reach || a.gap < w.minRange) return;
        const float effect = data_.effect(w.warhead, a.armor);
        if (effect <= 0 || (a.high > 1 && eye <= 1 && a.gap > w.range)) return;  // troops do not run after aircraft
        if (eye <= 1 && a.gap > w.range && afloat != (a.armor == Armor::Ship || a.armor == Armor::Submarine)) return;  // nor after ships, and ships not after what is on land
        if (w.warhead == Warhead::Bomb) weight = isBuildingId(id) ? 1.6f : a.armor == Armor::Infantry ? 0.2f : 1.0f;  // too dear for infantry
        const float score = weight * effect / (3 + a.gap);
        if (score <= bestScore) return;
        if (extra <= 0 && !canHit(pos, eye, w, a)) return;
        best = id;
        bestScore = score;
    };
    const int r = static_cast<int>(reach) / kBucket + 1;
    const int bx = static_cast<int>(pos.x) / kBucket, by = static_cast<int>(pos.y) / kBucket;
    for (int y = std::max(0, by - r); y <= std::min(bucketsH_ - 1, by + r); ++y)
        for (int x = std::max(0, bx - r); x <= std::min(bucketsW_ - 1, bx + r); ++x)
            for (int j = bucketHead_[static_cast<size_t>(y * bucketsW_ + x)]; j >= 0; j = bucketNext_[static_cast<size_t>(j)]) {
                const Unit& u = units_[static_cast<size_t>(j)];
                if (u.alive && !allied(u.owner, owner)) consider(u.id, 1.6f - 0.6f * u.hp / def(u).hp);
            }
    for (const Building& b : buildings_)
        if (b.alive && !allied(b.owner, owner)) consider(b.id, def(b).weapon.armed() ? 1.0f : 0.25f);
    return best;
}

void World::fire(EntityId source, PlayerId owner, Vec2 from, float high, const Weapon& w, EntityId target, const Aim& a) {
    emit({EventType::Shot, from, a.pos, owner, 0, source, w.damage, w.warhead, high, a.high});
    Projectile p;
    p.from = from;
    p.to = a.pos;
    p.target = target;
    p.source = source;
    p.owner = owner;
    p.weapon = w;
    p.high = high;
    p.low = a.high;
    p.arc = w.warhead == Warhead::Shell || w.warhead == Warhead::Bomb;
    if (p.arc) {  // shells and bombs land near the point they were aimed at
        const float spread = w.warhead == Warhead::Bomb ? 0.3f : 0.25f + 0.05f * a.gap;
        // Keep the draw order identical across compilers.
        const Vec2 heading = direction(rng_.unit() * 2 * kPi);
        p.to = p.to + heading * (rng_.unit() * spread);
    }
    p.duration = w.projectileSpeed > 0 ? a.gap / w.projectileSpeed : 0;
    if (const Unit* launcher = unit(source); launcher && launcher->type == UnitType::Rockets) {
        // Independent impact points, with ordinary projectile persistence and fog rules.
        for (float side : {-1.f, 1.f}) {
            Projectile rocket = p;
            rocket.to = rocket.to + Vec2{side * 1.2f, -side * 0.55f};
            rocket.duration += side < 0 ? 0.15f : 0.3f;
            projectiles_.push_back(rocket);
        }
    }
    projectiles_.push_back(p);
}

void World::updateProjectiles() {
    size_t keep = 0;
    for (size_t i = 0; i < projectiles_.size(); ++i) {
        Projectile p = projectiles_[i];
        p.t += kDt;
        const Unit* tu = unit(p.target);
        if (!p.arc && tu) { p.to = tu->pos; p.low = tu->aloft() ? tu->alt : 0.5f; }
        if (p.t < p.duration) { projectiles_[keep++] = p; continue; }

        if (p.weapon.warhead == Warhead::Missile || p.weapon.warhead == Warhead::SeaMissile) {
            // Share the SAM firing cycle with air defence. Radar jamming never stacks.
            const Building* target = building(p.target);
            const PlayerId side = tu ? tu->owner : target ? target->owner : kNeutral;
            bool jam = false, intercepted = false;
            if (side != kNeutral) for (Building& b : buildings_) {
                if (!b.alive || b.level < 5 || !b.done() || !allied(side, b.owner) || players_[b.owner].lowPower()) continue;
                if (b.type == BuildingType::Radar && distance(b.pos, p.to) <= 12) jam = true;
                if (b.type == BuildingType::Sam && b.level >= 6 && b.cooldown <= 0 && distance(b.pos, p.to) <= 8) {
                    b.cooldown = 4;
                    intercepted = true;
                    break;
                }
            }
            if (intercepted) {
                emit({EventType::Impact, p.to, p.from, p.owner, 0, p.target, 0, Warhead::AntiAir, 2.5f});
                continue;
            }
            if (jam) p.weapon.damage *= 0.75f;
        }
        emit({EventType::Impact, p.to, p.from, p.owner, 0, p.target, p.weapon.damage, p.weapon.warhead, p.arc ? 0 : p.low});
        const auto effect = [&](Armor ar) { return p.weapon.damage * data_.effect(p.weapon.warhead, ar); };
        if (p.arc || !tu || !tu->aloft())  // what goes off among the houses stops some of the city's work, whoever was meant
            for (size_t s = 0; s < sites_.size(); ++s) {
                const Site& site = map_.sites[s];
                if (site.isProtected || allied(p.owner, sites_[s].owner) || distance(site.pos, p.to) > site.radius() + 1.5f) continue;
                sites_[s].ready = std::max(kLeastReady, sites_[s].ready - effect(Armor::Building) / (kCityHp * (site.tier == 1 ? 1.5f : site.tier == 2 ? 1.0f : 0.7f)));
                sites_[s].harmed = std::max(1u, tick_);
            }
        // Direct hit first, then splash on everything hostile around it.
        if (!p.arc && tu) damageUnit(*mutableUnit(p.target), effect(armorOf(*tu)), p.owner, p.from, p.weapon.warhead);
        if (!p.arc && building(p.target)) damageBuilding(*mutableBuilding(p.target), effect(Armor::Building), p.owner);
        if (p.weapon.splash > 0) {
            for (Unit& u : units_) {
                if (!u.alive || allied(u.owner, p.owner) || (!p.arc && u.id == p.target)) continue;
                const float d = distance(u.pos, p.to) / p.weapon.splash;
                if (d < 1) damageUnit(u, effect(armorOf(u)) * (1 - 0.6f * d) * (p.arc ? 1.0f : 0.5f), p.owner, p.from, p.weapon.warhead);
            }
            if (p.arc)
                for (Building& b : buildings_)
                    if (b.alive && !allied(b.owner, p.owner) && distanceTo(b, p.to) < p.weapon.splash * 0.5f) damageBuilding(b, effect(Armor::Building), p.owner);
        }
    }
    projectiles_.resize(keep);
}

bool World::guarded(const Unit& u, Warhead w) const {
    if (u.level < kGuardLevel) return false;
    if (data_[u.type].armor == Armor::Infantry) return w == Warhead::Bullet || w == Warhead::Autocannon;
    return w == Warhead::Missile || w == Warhead::AntiAir || w == Warhead::SeaMissile || w == Warhead::Torpedo;
}

void World::damageUnit(Unit& u, float amount, PlayerId by, Vec2 from, Warhead w) {
    if (amount <= 0) return;
    if (guarded(u, w)) amount *= kGuard;
    u.struck = tick_;
    const UnitDef& d = def(u);
    const float above = map_.surface(from) - map_.surface(u.pos);
    if (!d.flies()) amount *= 1 + std::clamp(above * 0.15f, -0.1f, 0.2f);
    if (!d.walks()) {
        // No thick front and no cover in the air, on a parking place or at sea.
    } else if (d.armor == Armor::Infantry) {
        const Terrain t = map_.terrain(map_.index(u.pos));
        if (t == Terrain::Rough || t == Terrain::Mountain) amount *= 0.65f;  // cover
    } else {
        // Armour is thickest at the front.
        const float facing = std::cos(wrapAngle(std::atan2(from.y - u.pos.y, from.x - u.pos.x) - u.heading));
        amount *= facing < -0.5f ? 1.5f : facing < 0.35f ? 1.2f : 1.0f;
    }
    u.hp -= amount;
    emit({EventType::UnderAttack, u.pos, {}, u.owner, 0, u.id});
    if (u.hp > 0) return;
    u.alive = false;
    const int lost = 1 + static_cast<int>(u.riders.size());  // a ship takes the troops on board down with it
    u.riders.clear();
    if (d.pump)  // the next machine does not drive into the same guns
        for (size_t i = 0; i < map_.wells.size(); ++i)
            if (static_cast<int>(i) == u.well || distance(map_.wells[i].pos(), u.pos) < 14) players_[u.owner].peril[i] = tick_ + kPerilSeconds * kTicksPerSecond;
    players_[u.owner].stats.unitsLost += lost;
    players_[by].stats.unitsKilled += lost;
    if (def_ && u.owner == 1) mission_.kills[d.flies() ? 1 : d.floats() ? 2 : 0] += lost;
    emit({EventType::UnitDied, u.pos, {}, u.owner, static_cast<uint8_t>(u.type), u.id, d.radius, Warhead::Bullet, u.alt});
}

void World::damageBuilding(Building& b, float amount, PlayerId by) {
    b.hp -= amount;
    emit({EventType::UnderAttack, b.pos, {}, b.owner, 0, b.id});
    if (b.hp > 0) return;
    ++players_[b.owner].stats.buildingsLost;
    ++players_[by].stats.buildingsRazed;
    emit({EventType::BuildingDestroyed, b.pos, {}, b.owner, static_cast<uint8_t>(b.type), b.id, static_cast<float>(def(b).w)});
    release(b);
}

// ------------------------------------------------------------------------------------ vision

void World::updateVision() {
    for (Player& p : players_)
        for (uint8_t& v : p.vision)
            if (v == 2) v = 1;
    const auto ours = [&](PlayerId p) { return mirror_ == kNeutral || allied(p, mirror_); };
    for (const Unit& u : units_)
        if (u.alive && ours(u.owner)) look(u.owner, u.pos, u.flight == Flight::None || u.aloft() ? def(u).sight : 4, std::max(eyeOf(def(u)), u.alt));
    for (const Building& b : buildings_) {
        if (!b.alive || !ours(b.owner)) continue;
        const bool blind = b.type == BuildingType::Radar && players_[b.owner].lowPower();
        look(b.owner, b.pos, b.done() && !blind ? def(b).sight : 5, kBuildingEye);
    }
    for (const Building& b : buildings_)  // from space
        if (b.alive && b.type == BuildingType::Hq && b.level >= kWatchLevel && ours(b.owner))
            for (const Site& s : map_.sites) look(b.owner, s.pos, kWatch, 60);
    // What one sees, the whole team sees.
    for (size_t p = 0; p < players_.size(); ++p) {
        size_t first = 0;
        while (players_[first].team != players_[p].team) ++first;
        if (first == p) continue;
        auto &all = players_[first].vision, &own = players_[p].vision;
        for (size_t i = 0; i < all.size(); ++i) all[i] = std::max(all[i], own[i]);
    }
    for (size_t p = 0; p < players_.size(); ++p) {
        size_t first = 0;
        while (players_[first].team != players_[p].team) ++first;
        if (first != p) players_[p].vision = players_[first].vision;
    }
    if (mirror_ == kNeutral) updateSonar();
}

void World::look(PlayerId owner, Vec2 pos, float sight, float eye) {
    auto& vision = players_[owner].vision;
    const float ground = map_.surface(pos);
    const float eyeHeight = ground + eye;
    // Works on the half-resolution vision grid. High ground sees further.
    const float r = sight * 0.5f * (1 + std::clamp(ground * 0.04f, 0.0f, 0.25f));
    const float px = pos.x * 0.5f, py = pos.y * 0.5f;
    vision[static_cast<size_t>(static_cast<int>(py) * visionW_ + static_cast<int>(px))] = 2;
    const int rays = static_cast<int>(2 * kPi * r * 1.5f) + 8;
    for (int k = 0; k < rays; ++k) {
        const Vec2 dir = direction(2 * kPi * static_cast<float>(k) / static_cast<float>(rays));
        float horizon = -1e9f;
        for (float s = 0.8f; s <= r; s += 0.8f) {
            const float fx = px + dir.x * s, fy = py + dir.y * s;
            if (fx < 0 || fy < 0) break;
            const int x = static_cast<int>(fx), y = static_cast<int>(fy);
            if (x >= visionW_ || y >= visionH_) break;
            const size_t i = static_cast<size_t>(y * visionW_ + x);
            const float slope = (visionHeight_[i] - eyeHeight) / s;
            if (slope + 0.3f / s >= horizon) vision[i] = 2;  // the top of a unit standing there shows
            horizon = std::max(horizon, slope);
        }
    }
}

void World::defeat(PlayerId id) {
    players_[id].defeated = true;
    for (Unit& u : units_)
        if (u.alive && u.owner == id) { u.plan = 0; u.duty = Duty::None; u.order = {OrderType::Idle, u.pos, u.pos, 0, 0}; u.target = 0; }
    std::erase_if(plans_, [&](const Plan& p) { return p.owner == id; });
    emit({EventType::PlayerDefeated, {}, {}, id});
}

void World::concede(PlayerId p) {
    if (p < players_.size() && !players_[p].defeated && !over_ && !def_) defeat(p);
}

// The last team with a headquarters wins.
void World::checkVictory() {
    bool more = false;
    PlayerId last = kNeutral;
    for (size_t i = 0; i < players_.size(); ++i) {
        Player& p = players_[i];
        const PlayerId id = static_cast<PlayerId>(i);
        if (!p.defeated && (!def_ || def_->sides[i].base()) && count(id, BuildingType::Hq, true) == 0) defeat(id);
        if (p.defeated) continue;
        more = more || (last != kNeutral && !allied(last, id));
        last = id;
    }
    if (def_) { if (tick_ % 5 == 0) updateMission(); return; }
    if (!more && players_.size() > 1) {
        over_ = true;
        winner_ = last;
        emit({EventType::GameOver, {}, {}, last});
    }
}

}  // namespace gc
