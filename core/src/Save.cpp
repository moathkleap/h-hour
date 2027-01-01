#include "gc/Save.h"
#include <algorithm>
#include "gc/Ai.h"
#include "gc/World.h"

namespace gc {
namespace {
constexpr char kMagic[] = {'G', 'C', 'S', 'V'};
constexpr size_t kHeader = sizeof kMagic + sizeof(uint32_t) + sizeof(uint64_t);

uint64_t checksum(std::string_view s) {
    uint64_t h = 1469598103934665603ull;
    for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}
constexpr int kBefore = 4;  // the level at which every type of the versions before is open
template <class E> void choice(Archive& a, E& e) { a(e); a.require(e < E::Count); }
void weapon(Archive& a, Weapon& w) {
    for (float* f : {&w.range, &w.minRange, &w.damage, &w.reload, &w.splash, &w.projectileSpeed}) a(*f);
    choice(a, w.warhead);
}
// Which battle this is. It stands in front of everything else, because the world has to be made for it first.
void battle(Archive& a, std::string& mission, Difficulty& level) {
    a(mission);
    a(level);
    a.require(mission.size() <= 24 && level <= Difficulty::Hard);
}
// The part behind a sound header, or nothing.
std::string_view content(std::string_view bytes, uint32_t& version) {
    if (bytes.size() < kHeader || std::memcmp(bytes.data(), kMagic, sizeof kMagic) != 0) return {};
    uint64_t sum = 0;
    std::memcpy(&version, bytes.data() + sizeof kMagic, sizeof version);
    std::memcpy(&sum, bytes.data() + sizeof kMagic + sizeof version, sizeof sum);
    bytes.remove_prefix(kHeader);
    return version >= Archive::kOldest && version <= Archive::kVersion && sum == checksum(bytes) ? bytes : std::string_view{};
}
}  // namespace

void stage(Archive& a, Stage& s) {
    a(s.type); a(s.clear); a(s.hold); a(s.pos); a(s.target);
    if (!a.legacyScouts && a.version >= 11) { a(s.timeout); a.require(s.timeout <= 30); }
    if (!a.legacyScouts && a.version >= 12) { a(s.support); a.require(s.support <= 12); }
    a.require(s.type < StageType::Count && s.hold <= World::kHoldMax);
}

void Ledger::io(Archive& a) {
    a(balance_);
    a.require(balance_ >= 0);
    for (Money& m : totals_) a(m);
    a.require(sumOfTotals() == balance_);
    a.list(recent_, [&](LedgerEntry& e) { a(e.tick); choice(a, e.reason); a(e.delta); a(e.balance); });
}

void World::io(Archive& a) {
    const auto place = [&](Vec2& p) { a(p); a.require(map_.inside(p)); };
    const auto owner = [&](PlayerId& p, bool neutral) { a(p); a.require(p < players_.size() || (neutral && p == kNeutral)); };
    const auto angle = [&](float& f) { a(f); a.require(std::fabs(f) < 100); };

    // The map and rules this battle was played on.
    for (size_t n : {static_cast<size_t>(map_.w), static_cast<size_t>(map_.h), map_.sites.size(), map_.wells.size(), players_.size()}) {
        uint32_t v = static_cast<uint32_t>(n);
        a(v);
        a.require(v == n);
    }
    uint32_t types = kUnitTypes, buildings = kBuildingTypes;
    a(types); a(buildings);
    a.legacyScouts = (a.version == 11 || a.version == 12) && types == 19;
    const unsigned expected = a.version < 6 ? 16 : a.version < 11 ? 17 : a.version < 13 ? 28 : kUnitTypes;
    a.require((types == expected || a.legacyScouts) && buildings == kBuildingTypes);
    if (!a.ok()) return;
    const auto unitType = [&](UnitType& t) {
        choice(a, t);
        a.require(static_cast<unsigned>(t) < types);
        if (a.legacyScouts && t >= UnitType::Scout)
            t = t == UnitType::Scout ? UnitType::ScoutDrone : UnitType::SeaDrone;
    };

    a(rng_);
    a(tick_);
    a.require(tick_ < 1u << 30);
    a(over_);
    owner(winner_, true);
    for (Player& p : players_) {
        p.ledger.io(a);
        a(p.tech);
        if (a.version < 10 && p.tech == 2) p.tech = kBefore;  // there were two steps then, and the second one opened everything
        a.require(p.tech >= 1 && p.tech <= kLevels);
        if (a.version >= 10) { a(p.footing); a.require(p.footing >= 1 && p.footing <= kLevels); }
        else p.footing = def_ ? p.tech : 1;
        a(p.research);
        a.require(p.research <= 1);
        a(p.defeated); a(p.unpaid); a(p.powerMade); a(p.powerUsed); a(p.incomePerSecond); a(p.upkeepPerSecond); a(p.oilPerSecond);
        for (Money& m : p.oilSold) a(m);
        PlayerStats& s = p.stats;
        for (int* v : {&s.unitsBuilt, &s.unitsLost, &s.unitsKilled, &s.buildingsBuilt, &s.buildingsLost, &s.buildingsRazed, &s.sitesTaken}) a(*v);
        a(s.oilSold);
        if (a.version >= 6) for (uint32_t& t : p.peril) { a(t); a.require(t <= tick_ + kPerilSeconds * kTicksPerSecond); }
        const size_t cells = p.vision.size();
        a(p.vision);
        a.require(p.vision.size() == cells && std::all_of(p.vision.begin(), p.vision.end(), [](uint8_t v) { return v < 3; }));
    }

    // Slots of the fallen are kept as well: their numbers decide the ids of whatever comes next.
    size_t slot = 0;
    a.list(units_, [&](Unit& u) {
        a(u.id);
        a.require(!isBuildingId(u.id) && (u.id & 0xFFFF) == ++slot);
        unitType(u.type);
        a(u.alive); a(u.scripted);
        owner(u.owner, !u.alive);
        a(u.moving); a(u.supplied);
        place(u.pos);
        angle(u.heading); angle(u.turret);
        if (a.version >= 10) { a(u.level); a(u.struck); a.require(u.level >= 1 && u.level <= kLevels && u.struck <= tick_); }
        else if (a.ok()) u.level = static_cast<uint8_t>(data_[u.type].tech);
        a(u.hp); a(u.cooldown); a(u.target);
        a(u.order.type);
        a.require(u.order.type <= OrderType::Land);
        place(u.order.goal); place(u.order.slot); place(u.order.shore);
        a(u.order.target); a(u.order.pace); if (a.version >= 7) { a(u.order.road); a.require(u.order.road <= MoveClass::Count); } a(u.stall); a(u.closest); a(u.cargo); a(u.stop);
        if (a.version >= 6) a(u.well);
        a.require(u.well >= -1 && u.well < static_cast<int>(map_.wells.size()) && (u.well < 0 || !a.ok() || data_[u.type].pump > 0));
        a(u.flight); a(u.pad); a(u.leg); a(u.side); a(u.away); a(u.base); a(u.alt); a(u.speed); a(u.ammo); a(u.fuel);
        a.require(u.flight <= Flight::TaxiIn && u.leg < 3 && (u.side == 1 || u.side == -1) && u.alt >= 0 && u.alt < 50 && u.speed >= 0 && u.speed < 50 && u.ammo >= 0 && u.ammo < 1000 && u.fuel >= 0 && u.fuel < 1e5f);
        a.require(!a.ok() || !u.alive || (data_[u.type].flies() == (u.flight != Flight::None) && u.pad <= data_[data_[u.type].producer].pads));
        a.list(u.riders, [&](Rider& r) { unitType(r.type); a(r.hp); if (a.version >= 10) { a(r.level); a.require(r.level >= 1 && r.level <= kLevels); } else if (a.ok()) r.level = static_cast<uint8_t>(data_[r.type].tech); a.require(r.hp > 0 && (!a.ok() || data_[r.type].berth() > 0)); });
        a(u.spotted); a(u.surfaced);
        if (a.version >= 8) { a(u.plan); choice(a, u.duty); place(u.hub); place(u.post); }
        a.require(!a.ok() || (room(u) >= 0 && u.surfaced >= 0 && u.surfaced <= kSurfaceSeconds && (u.order.type != OrderType::Board || data_[u.type].berth() > 0) && (u.order.type != OrderType::Land || data_[u.type].hold > 0)));
        a.require(u.cargo >= 0 && (!a.ok() || u.cargo <= def(u).cargo) && (!a.ok() || u.order.type != OrderType::Haul || data_[u.type].cargo > 0));
    });
    slot = 0;
    a.list(buildings_, [&](Building& b) {
        a(b.id);
        a.require(isBuildingId(b.id) && (b.id & 0xFFFF) == ++slot);
        choice(a, b.type);
        owner(b.owner, false);
        a(b.alive); a(b.repairing); a(b.hasRally); a(b.cx); a(b.cy);
        place(b.pos);
        if (a.version >= 10) { a(b.level); a(b.upgrade); a.require(b.level >= 1 && b.level <= kLevels && b.upgrade <= 1 && (b.level < kLevels || !b.upgrading())); }
        a(b.hp); a(b.progress); angle(b.turret); a(b.cooldown); a(b.target);
        place(b.rally);
        a.list(b.queue, [&](QueueItem& q) { unitType(q.type); a(q.progress); if (a.version >= 10) { a(q.level); a.require(q.level >= 1 && q.level <= kLevels); } else if (a.ok()) q.level = static_cast<uint8_t>(data_[q.type].tech); });
        a(b.oil);
        a.require(b.queue.size() <= static_cast<size_t>(kQueueMax) && b.oil >= 0);
        if (!a.ok()) return;
        if (a.version < 10) {  // what made tanks and destroyers then still does
            b.level = static_cast<uint8_t>(data_[b.type].level);
            if (gathers(data_[b.type], b.type) && b.alive && players_[b.owner].tech > 1) {
                b.level = static_cast<uint8_t>(players_[b.owner].tech);
                b.hp *= def(b).hp / data_[b.type].hp;
            }
        }
        if (a.version >= 13 || (a.legacyScouts && a.version == 12)) a(b.paidLevel);
        else b.paidLevel = b.level;
        a.require(b.paidLevel >= 1 && b.paidLevel <= b.level);
        const BuildingDef& d = data_[b.type];
        a.require(b.cx >= 0 && b.cy >= 0 && b.cx + d.w <= map_.w && b.cy + d.h <= map_.h);
        a.require(distance(b.pos, Vec2{static_cast<float>(b.cx) + static_cast<float>(d.w) * 0.5f, static_cast<float>(b.cy) + static_cast<float>(d.h) * 0.5f}) < 0.01f);
        a.require(!b.alive || b.type != BuildingType::OilPump || map_.wellAt(b.cx, b.cy) >= 0);
        a.require(!b.alive || !d.coast || map_.seaAt(b.cx, b.cy, d.w, d.h) > 0);
    });
    if (a.version >= 8) {
        a(planIds_);
        a.list(plans_, [&](Plan& p) {
            a(p.id); owner(p.owner, false); a(p.home); a(p.now);
            a.list(p.stages, [&](Stage& s) { stage(a, s); a.require(map_.inside(s.pos)); });
            place(p.back);
            for (uint32_t* t : {&p.since, &p.there, &p.met, &p.quiet}) { a(*t); a.require(*t <= tick_); }
            if (!a.legacyScouts && a.version >= 11) {
                a(p.paused); a(p.pausedAt);
                a.require(p.paused ? p.pausedAt <= tick_ && p.pausedAt >= std::max({p.since, p.met, p.there, p.quiet}) : !p.pausedAt);
            }
            a(p.hurt); a(p.pace); a(p.road);
            a.require(p.id != 0 && !p.stages.empty() && p.stages.size() <= static_cast<size_t>(kStagesMax) && p.now <= p.stages.size() && p.pace >= 0 && p.pace < 50 && p.road <= MoveClass::Count);
        });
        for (size_t i = 1; a.ok() && i < plans_.size(); ++i) for (size_t k = 0; k < i; ++k) a.require(plans_[i].id != plans_[k].id);
        if (a.ok()) for (const Unit& u : units_) if (u.alive && u.plan) { const Plan* p = plan(u.plan); a.require(p && p->owner == u.owner); }
    }
    for (SiteState& s : sites_) { owner(s.owner, true); owner(s.capturer, true); a(s.progress); a(s.seat); if (a.version >= 9) { a(s.ready); a(s.harmed); a.require(s.ready >= kLeastReady && s.ready <= 1); } }
    a.list(projectiles_, [&](Projectile& p) {
        place(p.from); place(p.to);
        a(p.target); a(p.source); owner(p.owner, true); weapon(a, p.weapon); a(p.t); a(p.duration); a(p.arc); a(p.high); a(p.low);
        a.require(p.duration > 0);
    });
    if (def_) {
        MissionState& m = mission_;
        const auto known = [&](size_t n, size_t want) { a.require(n == want); };
        a.list(m.goals, [&](MissionState::GoalState& g) { a(g.status); a.require(g.status <= MissionState::Status::Failed); a(g.have); a(g.need); a(g.since); a.require(g.need >= 1 && g.since <= tick_); });
        known(m.goals.size(), def_->goals.size());
        a.list(m.cues, [&](MissionState::CueState& c) { a(c.due); a(c.fired); a.require(c.fired >= 0 && c.fired < 10000); });
        known(m.cues.size(), def_->cues.size());
        a(m.tags);
        known(m.tags.size(), def_->tags.size());
        a.list(m.squads, [&](MissionState::Squad& s) { owner(s.owner, false); a(s.attack); a(s.alert); place(s.post); place(s.sent); a(s.hp); a(s.quiet); a(s.members); a.require(s.quiet <= tick_); });
        for (int& k : m.kills) a(k);
        a(m.ending); a(m.cause);
        a.require(m.ending <= MissionState::Ending::TimeUp && m.cause >= -1 && m.cause < static_cast<int>(def_->goals.size()));
    }
    if (!a.loading() || !a.ok()) return;

    // What follows from the rest is rebuilt instead of stored.
    nav_ = NavGrid(map_);
    paths_ = PathCache(nav_);
    paths_.room(std::max<size_t>(40, players_.size() * 20));
    for (const Building& b : buildings_) if (b.alive) nav_.block(b.cx, b.cy, data_[b.type].w, data_[b.type].h, true);
    events_.clear();
    pending_.clear();
}

void AiPlayer::io(Archive& a) {
    const auto known = [&](Known& k) { a(k.pos); a(k.type); a(k.seen); if (a.version >= 10) { a(k.level); a.require(k.level >= 1 && k.level <= kLevels); } a.require(k.type < std::max(kUnitTypes, kBuildingTypes)); };
    a(self_);
    a(difficulty_);
    a.require(difficulty_ <= Difficulty::Expert);
    a(rng_);
    a(home_);
    a(plan_);
    a.require(plan_ <= Plan::Fallback);
    a(target_); a(staging_); a(threshold_); a(committed_); a(saving_); a(wingSaving_); a(waves_); a(enemyHome_); a(planSince_); a(airThreat_); a(accepted_); a(rejected_);
    a.table(roles_, [&](Role& r) { a(r); a.require(r <= Role::Marine); });
    a(captureGoal_);
    a.table(enemyBuildings_, known);
    a.table(enemyUnits_, [&](Known& k) {
        known(k);
        if (a.legacyScouts) {
            a.require(k.type < 19);
            if (k.type >= 17) k.type = static_cast<uint8_t>(k.type == 17 ? UnitType::ScoutDrone : UnitType::SeaDrone);
        }
    });
    a(oilGoal_);
    a.table(outposts_, known);
    a(resting_);
    a(strike_);
    a(fleetSaving_); a(seaGoal_); a(sailing_); a(lander_); a(landSite_); a(landSince_);
    if (a.version >= 7) { a(planned_); a(lesson_); a(flank_); a(flankStaging_); a(sideWaits_); }
}

bool AiPlayer::fits(const World& w) const {
    const auto inside = [&](Vec2 p) { return w.map().inside(p); };
    const auto index = [](const std::map<EntityId, int>& m, size_t n) { return std::all_of(m.begin(), m.end(), [&](const auto& e) { return e.second >= 0 && static_cast<size_t>(e.second) < n; }); };
    const auto seen = [&](const std::map<EntityId, Known>& m, int types) { return std::all_of(m.begin(), m.end(), [&](const auto& e) { return e.second.type < types && inside(e.second.pos); }); };
    return self_ < w.playerCount() && inside(home_) && inside(target_) && inside(staging_) && inside(flankStaging_) && inside(seaGoal_) && landSite_ >= -1 && landSite_ < static_cast<int>(w.map().sites.size()) && enemyHome_ >= -1 && enemyHome_ < static_cast<int>(w.map().sites.size())
        && index(captureGoal_, w.map().sites.size()) && index(oilGoal_, w.map().wells.size()) && seen(enemyBuildings_, kBuildingTypes) && seen(enemyUnits_, kUnitTypes) && seen(outposts_, kBuildingTypes);
}

std::string saveBattle(const World& world, const AiPlayer& ai, std::string client) {
    Archive a;
    std::string mission = world.mission() ? world.mission()->id : "";
    Difficulty level = world.level();
    battle(a, mission, level);
    const_cast<World&>(world).io(a);   // writing changes neither of them
    const_cast<AiPlayer&>(ai).io(a);
    a(client);
    std::string out(kMagic, sizeof kMagic);
    const uint64_t sum = checksum(a.bytes());
    out.append(reinterpret_cast<const char*>(&a.version), sizeof a.version);
    out.append(reinterpret_cast<const char*>(&sum), sizeof sum);
    return out + a.bytes();
}

bool loadBattle(std::string_view bytes, World& world, AiPlayer& ai, std::string& client) {
    uint32_t version = 0;
    bytes = content(bytes, version);
    if (bytes.empty()) return false;
    Archive a(bytes, version);
    std::string mission;
    Difficulty level{};
    battle(a, mission, level);
    if (!a.ok() || mission != (world.mission() ? world.mission()->id : "") || level != world.level()) return false;
    world.io(a);
    if (!a.ok()) return false;
    ai.io(a);
    a(client);
    return a.finished() && ai.fits(world);
}

bool savedBattle(std::string_view bytes, std::string& mission, Difficulty& level) {
    uint32_t version = 0;
    const std::string_view inside = content(bytes, version);
    Archive a(inside, version);
    battle(a, mission, level);
    return a.ok();
}

}  // namespace gc
