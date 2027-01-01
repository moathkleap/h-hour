#include "gc/View.h"
#include <algorithm>
#include <cmath>

namespace gc {
namespace {

constexpr float kCells = 128;  // steps per cell in a position
uint16_t whole(float v, float scale) { return static_cast<uint16_t>(std::clamp(v * scale + 0.5f, 0.0f, 65535.0f)); }
uint16_t turn(float angle) { return static_cast<uint16_t>(static_cast<int>(std::lround(wrapAngle(angle) / (2 * kPi) * 65536)) & 0xFFFF); }
float angle(uint16_t v) { return wrapAngle(static_cast<float>(v) / 65536 * 2 * kPi); }
void spot(Archive& a, Vec2 p) { uint16_t x = whole(p.x, kCells), y = whole(p.y, kCells); a(x); a(y); }
Vec2 spot(Archive& a, const Map& m) {
    uint16_t x = 0, y = 0;
    a(x); a(y);
    const Vec2 p{static_cast<float>(x) / kCells, static_cast<float>(y) / kCells};
    a.require(m.inside(p));
    return a.ok() ? p : Vec2{1, 1};
}
template <class V> std::string packed(V& v, int g) { Archive a; v.group(a, g); return a.bytes(); }

// Writes what differs from what the player already knows.
template <class V> void difference(Archive& a, V& known, V& now) {
    uint8_t mask = 0;
    for (int g = 0; g < V::kGroups; ++g) if (known.id != now.id || packed(known, g) != packed(now, g)) mask |= static_cast<uint8_t>(1u << g);
    if (!mask) return;
    uint16_t slot = static_cast<uint16_t>(now.id & 0xFFFF);
    a(slot); a(mask);
    for (int g = 0; g < V::kGroups; ++g) if (mask >> g & 1) now.group(a, g);
    known = now;
}
template <class V> bool difference(Archive& a, std::vector<V>& known, size_t& slot) {
    uint16_t s = 0;
    uint8_t mask = 0;
    a(s);
    if (!a.ok() || !s) return false;  // the end of the list
    a(mask);
    slot = s - 1u;
    if (known.size() <= slot) known.resize(slot + 1);
    if (mask & 1) known[slot] = V{};
    for (int g = 0; g < V::kGroups; ++g) if (mask >> g & 1) known[slot].group(a, g);
    a.require((known[slot].id & 0xFFFF) == s);
    return a.ok();
}
void removed(Archive& a, std::vector<uint16_t>& slots) { a(slots); }

UnitView look(const World& w, const Unit& u, bool own) {
    const UnitDef& d = w.def(u);
    UnitView v;
    v.id = u.id;
    v.type = u.type;
    v.owner = u.owner;
    v.level = u.level;
    v.x = whole(u.pos.x, kCells);
    v.y = whole(u.pos.y, kCells);
    v.heading = turn(u.heading);
    v.turret = turn(u.turret);
    v.hp = std::max<uint16_t>(1, whole(u.hp / d.hp, 60000));
    v.flags = static_cast<uint8_t>(u.moving | u.supplied << 1 | (u.surfaced > 0) << 2 | u.away << 3 | (u.side > 0) << 4);
    v.flight = u.flight;
    v.pad = u.pad;
    v.leg = u.leg;
    v.alt = whole(u.alt, 1000);
    v.speed = whole(u.speed, 1000);
    v.ammo = static_cast<uint8_t>(u.ammo);
    for (const Rider& r : u.riders) v.riders.push_back(static_cast<uint16_t>(static_cast<unsigned>(r.type) | static_cast<unsigned>(r.level) << 6 | static_cast<unsigned>(own ? std::clamp(r.hp / w.data().at(r.type, r.level).hp * 127, 1.0f, 127.0f) : 127) << 9));
    if (own || (u.flight != Flight::Air && u.flight != Flight::None)) v.base = u.base;
    if (own || w.pumping(u)) { v.order = u.order.type; v.well = static_cast<int16_t>(u.well); }  // an extractor at work shows what it does
    if (!own) return v;
    v.flags |= static_cast<uint8_t>((u.spotted != 0) << 5);
    v.gx = whole(u.order.goal.x, kCells);
    v.gy = whole(u.order.goal.y, kCells);
    v.target = u.target;
    v.prey = u.order.target;
    v.plan = u.plan;
    v.duty = u.duty;
    v.cargo = static_cast<uint32_t>(u.cargo);
    v.stop = u.stop;
    v.fuel = whole(u.fuel, 100);
    return v;
}

BuildingView look(const World& w, const Building& b, bool own) {
    BuildingView v;
    v.id = b.id;
    v.type = b.type;
    v.owner = b.owner;
    v.level = b.level;
    v.paidLevel = own ? b.paidLevel : 1;
    v.cx = static_cast<uint16_t>(b.cx);
    v.cy = static_cast<uint16_t>(b.cy);
    v.hp = std::max<uint16_t>(1, whole(b.hp / w.def(b).hp, 60000));
    v.progress = b.done() ? 60000 : std::min<uint16_t>(59999, whole(b.progress, 60000));
    v.turret = turn(b.turret);
    if (!own) return v;
    v.upgrade = b.upgrading() ? static_cast<uint8_t>(1 + std::clamp(b.upgrade, 0.0f, 1.0f) * 250) : 0;
    v.flags = static_cast<uint8_t>(b.repairing | b.hasRally << 1);
    v.rx = whole(b.rally.x, kCells);
    v.ry = whole(b.rally.y, kCells);
    for (const QueueItem& q : b.queue) v.queue.push_back(static_cast<uint16_t>(static_cast<unsigned>(q.type) | static_cast<unsigned>(q.level) << 6 | static_cast<unsigned>(std::clamp(q.progress, 0.0f, 1.0f) * 100) << 9));
    v.oil = static_cast<uint32_t>(b.oil);
    return v;
}

void stats(Archive& a, PlayerStats& s) {
    for (int* v : {&s.unitsBuilt, &s.unitsLost, &s.unitsKilled, &s.buildingsBuilt, &s.buildingsLost, &s.buildingsRazed, &s.sitesTaken}) a(*v);
    a(s.oilSold);
}
void purse(Archive& a, Player& p, Money& balance) {
    a(balance); a(p.tech); a(p.research); a(p.unpaid); a(p.powerMade); a(p.powerUsed); a(p.incomePerSecond); a(p.upkeepPerSecond); a(p.oilPerSecond); a(p.trade);
    stats(a, p.stats);
    a.require(balance >= 0 && p.tech >= 1 && p.tech <= kLevels && p.research <= 1);
}
// A player's own plans, as far as they have to be shown.
void plans(Archive& a, std::vector<Plan>& list) {
    a.list(list, [&](Plan& p) { a(p.id); a(p.home); a(p.now); a(p.back); a(p.since); a(p.met); a(p.paused); a(p.pausedAt); a.list(p.stages, [&](Stage& s) { stage(a, s); }); });
    a.require(list.size() <= static_cast<size_t>(World::kUnitCap));
}
enum : uint8_t { kOwn = 1, kOthers = 2, kExplored = 4, kOver = 8, kPlans = 16 };
}  // namespace

void UnitView::group(Archive& a, int g) {
    switch (g) {
    case 0: a(id); a(type); a(owner); a(level); break;
    case 1: a(x); a(y); a(heading); break;
    case 2: a(turret); break;
    case 3: a(hp); a(flags); break;
    case 4: a(order); a(gx); a(gy); a(target); a(prey); a(plan); a(duty); break;
    case 5: a(cargo); a(stop); a(well); break;
    case 6: a(flight); a(pad); a(leg); a(base); a(alt); a(speed); break;
    case 7: a(ammo); a(fuel); a(riders); break;
    default: break;
    }
}

void BuildingView::group(Archive& a, int g) {
    switch (g) {
    case 0: a(id); a(type); a(owner); a(cx); a(cy); break;
    case 1: a(hp); a(progress); a(flags); a(level); a(upgrade); a(paidLevel); break;
    case 2: a(turret); break;
    case 3: a(rx); a(ry); a(queue); break;
    case 4: a(oil); break;
    default: break;
    }
}

// ------------------------------------------------------------------------------------ server side

std::string ViewWriter::tick(const World& w) {
    Archive a;
    uint32_t now = w.now();
    a(now);

    Player me = w.player(me_);
    me.vision.clear();
    Money balance = me.ledger.balance();
    Archive own, others;
    purse(own, me, balance);
    for (PlayerId p = 0; p < w.playerCount(); ++p) {
        bool out = w.player(p).defeated;
        others(out);
        if (!w.over()) continue;  // the books are opened when it is all over
        PlayerStats s = w.player(p).stats;
        stats(others, s);
    }
    std::vector<Plan> mine;
    for (const Plan& p : w.plans()) if (p.owner == me_) mine.push_back(p);
    Archive told;
    plans(told, mine);
    uint8_t what = static_cast<uint8_t>((told.bytes() != plans_ ? kPlans : 0) | (own.bytes() != own_ ? kOwn : 0) | (others.bytes() != others_ ? kOthers : 0) | (first_ ? kExplored : 0) | (w.over() ? kOver : 0));
    a(what);
    if (what & kOver) { PlayerId winner = w.winner(); a(winner); }
    if (what & kOwn) { own_ = own.bytes(); purse(a, me, balance); }
    if (what & kOthers) { others_ = others.bytes(); a(others_); }
    if (what & kPlans) { plans_ = told.bytes(); a(plans_); }
    if (what & kExplored) {  // the lengths of dark and known stretches in turn
        std::vector<uint32_t> runs{0};
        bool lit = false;
        for (uint8_t v : w.player(me_).vision) {
            if ((v != 0) != lit) { runs.push_back(0); lit = !lit; }
            ++runs.back();
        }
        a(runs);
    }

    // Who holds the cities is on everybody's map.
    sites_.resize(w.siteStates().size());
    for (size_t i = 0; i < sites_.size(); ++i) {
        SiteState s = w.siteStates()[i];
        Archive one;
        bool burning = w.harmed(i);
        uint8_t part = static_cast<uint8_t>(s.progress * 250), ready = static_cast<uint8_t>(std::lround(s.ready * 100)), n = static_cast<uint8_t>(i + 1);
        one(s.owner); one(s.capturer); one(part); one(s.seat); one(ready); one(burning);
        if (one.bytes() == sites_[i]) continue;
        sites_[i] = one.bytes();
        a(n); a(s.owner); a(s.capturer); a(part); a(s.seat); a(ready); a(burning);
    }
    uint8_t end = 0;
    a(end);

    std::vector<uint16_t> gone;
    uint16_t none = 0;
    units_.resize(w.units().size());
    for (size_t i = 0; i < units_.size(); ++i) {
        const Unit& u = w.units()[i];
        if (u.alive && w.sees(me_, u)) {
            UnitView v = look(w, u, u.owner == me_);
            difference(a, units_[i], v);
        } else if (units_[i].id) {
            units_[i] = {};
            gone.push_back(static_cast<uint16_t>(i));
        }
    }
    a(none);
    removed(a, gone);

    gone.clear();
    buildings_.resize(w.buildings().size());
    for (size_t i = 0; i < buildings_.size(); ++i) {
        const Building& b = w.buildings()[i];
        BuildingView& known = buildings_[i];
        // What was seen once is remembered until the place is seen again without it.
        if (known.id && (!b.alive || b.id != known.id)) {
            const BuildingDef& d = w.data()[known.type];
            bool open = known.owner == me_ || w.allied(known.owner, me_);
            for (int y = 0; y < d.h && !open; ++y)
                for (int x = 0; x < d.w && !open; ++x) open = w.vision(me_, {static_cast<float>(known.cx + x) + 0.5f, static_cast<float>(known.cy + y) + 0.5f}) == 2;
            if (!open) continue;
            known = {};
            gone.push_back(static_cast<uint16_t>(i));
        }
    }
    removed(a, gone);
    if (first_)
        for (BuildingView& known : buildings_) if (known.id) { BuildingView nothing, all = known; difference(a, nothing, all); }
    for (size_t i = 0; i < buildings_.size(); ++i) {
        const Building& b = w.buildings()[i];
        if (!b.alive || (buildings_[i].id && buildings_[i].id != b.id) || !w.sees(me_, b)) continue;
        BuildingView v = look(w, b, b.owner == me_);
        difference(a, buildings_[i], v);
    }
    a(none);
    events(w, a);
    first_ = false;
    return a.bytes();
}

// What someone hears and sees happen. A shot out of the dark shows its direction, not the gun.
void ViewWriter::events(const World& w, Archive& a) const {
    const auto lit = [&](Vec2 p) { return w.vision(me_, p) == 2; };
    const auto near = [&](Vec2 end, Vec2 start) { const Vec2 d = start - end; const float n = length(d); return lit(start) || n < 6 ? start : end + d * (6 / n); };
    uint8_t end = 0xFF;
    int alarms = 0;
    for (const Event& e : w.events()) {
        const bool mine = e.owner == me_, ours = w.allied(e.owner, me_);
        Event k = e;
        bool tell = false;
        switch (e.type) {
        case EventType::SiteTaken: case EventType::PlayerDefeated: case EventType::GameOver: tell = true; break;
        case EventType::Shot:
            tell = ours || lit(e.pos) || lit(e.to);
            if (!ours && !lit(e.pos)) { k.pos = near(e.to, e.pos); k.id = 0; }
            break;
        case EventType::Impact:
            tell = ours || lit(e.pos);
            if (!ours && !lit(e.to)) k.to = near(e.pos, e.to);
            break;
        case EventType::UnitDied: case EventType::BuildingDestroyed: case EventType::Embarked: case EventType::Landed: tell = ours || lit(e.pos); break;
        case EventType::UnderAttack: tell = mine && ++alarms <= 6; break;
        default: tell = mine; break;
        }
        if (!tell) continue;
        a(k.type); a(k.owner); a(k.what); a(k.id);
        spot(a, k.pos); spot(a, k.to);
        a(k.size); a(k.warhead); a(k.high); a(k.low);
    }
    a(end);
    for (const Projectile& p : w.projectiles()) {
        if (p.t > kDt * 1.5f || !(w.allied(p.owner, me_) || lit(p.from) || lit(p.to))) continue;  // told once, when it is fired
        uint8_t more = 1;
        Projectile k = p;
        if (!w.allied(p.owner, me_) && !lit(p.from)) {  // it comes into view on its way
            k.source = 0;
            const Vec2 from = near(p.to, p.from);
            k.duration *= distance(p.to, from) / std::max(0.1f, distance(p.to, p.from));
            k.from = from;
        }
        a(more); spot(a, k.from); spot(a, k.to);
        a(k.source); a(k.target); a(k.owner); a(k.weapon.warhead); a(k.weapon.damage); a(k.duration); a(k.arc); a(k.high); a(k.low);
    }
    uint8_t none = 0;
    a(none);
}

// ------------------------------------------------------------------------------------ player side

bool ViewReader::apply(std::string_view bytes, World& w) {
    Archive a(bytes);
    const Map& map = w.map_;
    const PlayerId me = w.mirror_;
    const auto somebody = [&](PlayerId p) { a.require(p < w.players_.size()); return a.ok(); };
    a(w.tick_);
    uint8_t what = 0;
    a(what);
    // Nothing is stored before it is checked: a refused message leaves a mirror that can still be shown.
    if (what & kOver) {
        PlayerId winner = kNeutral;
        a(winner);
        a.require(winner == kNeutral || winner < w.players_.size());
        if (!a.ok()) return false;
        w.over_ = true;
        w.winner_ = winner;
    }
    if (what & kOwn) {
        Player told;
        Money balance = 0;
        purse(a, told, balance);
        if (!a.ok()) return false;
        Player& p = w.players_[me];
        p.tech = told.tech; p.research = told.research; p.unpaid = told.unpaid; p.powerMade = told.powerMade; p.powerUsed = told.powerUsed;
        p.incomePerSecond = told.incomePerSecond; p.upkeepPerSecond = told.upkeepPerSecond; p.oilPerSecond = told.oilPerSecond; p.trade = told.trade;
        p.stats = told.stats;
        p.ledger.show(balance);
    }
    if (what & kOthers) {
        std::string s;
        a(s);
        Archive o(s);
        for (PlayerId p = 0; p < w.players_.size(); ++p) {
            o(w.players_[p].defeated);
            if (w.over_) stats(o, w.players_[p].stats);
        }
        a.require(o.finished());
    }
    if (what & kPlans) {
        std::string s;
        a(s);
        Archive o(s);
        std::vector<Plan> list;
        plans(o, list);
        for (Plan& p : list) {
            p.owner = me;
            a.require(p.id != 0 && !p.stages.empty() && p.stages.size() <= static_cast<size_t>(World::kStagesMax) && p.now <= p.stages.size() && map.inside(p.back));
            for (const Stage& g : p.stages) a.require(map.inside(g.pos));
        }
        a.require(o.finished());
        if (!a.ok()) return false;
        w.plans_ = std::move(list);
    }
    if (what & kExplored) {
        std::vector<uint32_t> runs;
        a(runs);
        auto& v = w.players_[me].vision;
        size_t at = 0;
        for (size_t i = 0; i < runs.size(); ++i) for (uint32_t n = 0; n < runs[i] && at < v.size(); ++n) v[at++] = i & 1;
    }
    for (uint8_t n = 0;;) {
        a(n);
        if (!a.ok() || !n) break;
        a.require(n <= w.sites_.size());
        if (!a.ok()) break;
        SiteState s = w.sites_[n - 1u];
        uint8_t part = 0, ready = 0;
        bool burning = false;
        a(s.owner); a(s.capturer); a(part); a(s.seat); a(ready); a(burning);
        a.require(ready <= 100);
        s.progress = static_cast<float>(part) / 250;
        s.ready = static_cast<float>(ready) / 100;
        s.harmed = burning ? std::max(1u, w.tick_) : 0;
        for (PlayerId p : {s.owner, s.capturer}) a.require(p == kNeutral || p < w.players_.size());
        if (!a.ok()) return false;
        w.sites_[n - 1u] = s;
    }
    for (SiteState& s : w.sites_) if (s.harmed) s.harmed = std::max(1u, w.tick_);  // until the server says that it is quiet again

    size_t i = 0;
    while (difference(a, units_, i)) {
        const UnitView& v = units_[i];
        a.require(v.type < UnitType::Count && v.level >= 1 && v.level <= kLevels && v.order <= OrderType::Land && v.duty < Duty::Count && v.flight <= Flight::TaxiIn && v.leg < 4 && v.well >= -1 && v.well < static_cast<int>(map.wells.size()) && !isBuildingId(v.id));
        if (!a.ok() || !somebody(v.owner)) return false;
        const UnitDef& d = w.data_.at(v.type, v.level);
        const Vec2 pos{static_cast<float>(v.x) / kCells, static_cast<float>(v.y) / kCells}, goal{static_cast<float>(v.gx) / kCells, static_cast<float>(v.gy) / kCells};
        a.require(map.inside(pos) && map.inside(goal) && (v.flight != Flight::None) == d.flies() && v.pad <= w.data_[d.producer].pads);
        if (!a.ok()) return false;
        if (w.units_.size() <= i) w.units_.resize(i + 1);
        Unit& u = w.units_[i];
        if (u.id != v.id) u = Unit{};
        u.id = v.id;
        u.type = v.type;
        u.level = v.level;
        u.owner = v.owner;
        u.alive = true;
        u.pos = pos;
        u.heading = angle(v.heading);
        u.turret = angle(v.turret);
        u.hp = v.hp >= 60000 ? d.hp : d.hp * static_cast<float>(v.hp) / 60000;
        u.moving = v.flags & 1;
        u.supplied = v.flags >> 1 & 1;
        u.surfaced = v.flags >> 2 & 1 ? 1.0f : 0.0f;
        u.away = v.flags >> 3 & 1;
        u.side = v.flags >> 4 & 1 ? 1 : -1;
        u.spotted = v.flags >> 5 & 1 ? ~(1u << me) : 0;
        u.order.type = v.order;
        u.order.goal = u.order.slot = goal;
        u.order.target = v.prey;
        u.target = v.target;
        u.plan = v.plan;
        u.duty = v.duty;
        u.cargo = v.cargo;
        u.stop = v.stop;
        u.well = v.well;
        u.flight = v.flight;
        u.pad = v.pad;
        u.leg = v.leg;
        u.base = v.base;
        u.alt = static_cast<float>(v.alt) / 1000;
        u.speed = static_cast<float>(v.speed) / 1000;
        u.ammo = v.ammo;
        u.fuel = static_cast<float>(v.fuel) / 100;
        u.riders.clear();
        for (uint16_t r : v.riders) {
            const UnitType t = static_cast<UnitType>(r & 63);
            a.require(t < UnitType::Count);
            if (!a.ok()) return false;
            const uint8_t level = r >> 6 & 7;
            a.require(level >= 1);
            u.riders.push_back({t, w.data_.at(t, level).hp * static_cast<float>(r >> 9) / 127, level});
        }
    }
    std::vector<uint16_t> gone;
    a(gone);
    for (uint16_t s : gone) if (s < w.units_.size() && s < units_.size()) { w.units_[s] = Unit{}; units_[s] = {}; }

    a(gone);
    for (uint16_t s : gone)
        if (s < w.buildings_.size() && s < buildings_.size() && w.buildings_[s].alive) {
            const Building& b = w.buildings_[s];
            w.nav_.block(b.cx, b.cy, w.data_[b.type].w, w.data_[b.type].h, false);
            w.buildings_[s] = Building{};
            buildings_[s] = {};
        }
    while (difference(a, buildings_, i)) {
        const BuildingView& v = buildings_[i];
        a.require(v.type < BuildingType::Count && v.level >= 1 && v.level <= kLevels && v.paidLevel >= 1 && v.paidLevel <= v.level && v.upgrade <= 251 && isBuildingId(v.id));
        if (!a.ok() || !somebody(v.owner)) return false;
        const BuildingDef& d = w.data_.at(v.type, v.level);
        const Vec2 rally{static_cast<float>(v.rx) / kCells, static_cast<float>(v.ry) / kCells};
        a.require(v.cx + d.w <= map.w && v.cy + d.h <= map.h && map.inside(rally) && v.queue.size() <= static_cast<size_t>(World::kQueueMax));
        if (!a.ok()) return false;
        if (w.buildings_.size() <= i) w.buildings_.resize(i + 1);
        Building& b = w.buildings_[i];
        if (b.id != v.id) {
            a.require(!b.alive);
            if (!a.ok()) return false;
            b = Building{};
            w.nav_.block(v.cx, v.cy, d.w, d.h, true);
        }
        b.id = v.id;
        b.type = v.type;
        b.level = v.level;
        b.paidLevel = v.paidLevel;
        b.upgrade = v.upgrade ? static_cast<float>(v.upgrade - 1) / 250 : -1;
        b.owner = v.owner;
        b.alive = true;
        b.cx = v.cx;
        b.cy = v.cy;
        b.pos = {static_cast<float>(v.cx) + static_cast<float>(d.w) * 0.5f, static_cast<float>(v.cy) + static_cast<float>(d.h) * 0.5f};
        b.hp = v.hp >= 60000 ? d.hp : d.hp * static_cast<float>(v.hp) / 60000;
        b.progress = static_cast<float>(v.progress) / 60000;
        b.turret = angle(v.turret);
        b.repairing = v.flags & 1;
        b.hasRally = v.flags >> 1 & 1;
        b.rally = rally;
        b.oil = v.oil;
        b.queue.clear();
        for (uint16_t q : v.queue) {
            a.require(static_cast<UnitType>(q & 63) < UnitType::Count);
            if (!a.ok()) return false;
            b.queue.push_back({static_cast<UnitType>(q & 63), static_cast<float>(q >> 9) / 100, std::max<uint8_t>(1, q >> 6 & 7)});
        }
    }

    w.events_.clear();
    for (;;) {
        Event e{};
        a(e.type);
        if (!a.ok() || static_cast<uint8_t>(e.type) == 0xFF) break;
        a(e.owner); a(e.what); a(e.id);
        e.pos = spot(a, map);
        e.to = spot(a, map);
        a(e.size); a(e.warhead); a(e.high); a(e.low);
        a.require(e.type <= EventType::Upgraded && e.warhead < Warhead::Count && (e.owner == kNeutral || e.owner < w.players_.size()));
        const size_t most = e.type == EventType::SiteTaken ? w.sites_.size() : e.type == EventType::UnitDied || e.type == EventType::UnitBuilt || e.type == EventType::Embarked || e.type == EventType::Landed ? static_cast<size_t>(kUnitTypes)
            : e.type == EventType::BuildingDestroyed || e.type == EventType::BuildingPlaced || e.type == EventType::BuildingDone || e.type == EventType::Upgraded ? static_cast<size_t>(kBuildingTypes) : 256;
        a.require(e.what < most);
        if (a.ok()) w.events_.push_back(e);
    }
    std::erase_if(w.projectiles_, [](const Projectile& p) { return p.t + kDt >= p.duration; });
    for (Projectile& p : w.projectiles_) {
        p.t += kDt;
        if (const Unit* u = w.unit(p.target); u && !p.arc) { p.to = u->pos; p.low = u->aloft() ? u->alt : 0.5f; }
    }
    for (uint8_t more = 0;;) {
        a(more);
        if (!a.ok() || !more) break;
        Projectile p;
        p.from = spot(a, map);
        p.to = spot(a, map);
        a(p.source); a(p.target); a(p.owner); a(p.weapon.warhead); a(p.weapon.damage); a(p.duration); a(p.arc); a(p.high); a(p.low);
        a.require(p.weapon.warhead < Warhead::Count && p.owner < w.players_.size() && p.duration >= 0);
        p.t = kDt;
        if (a.ok() && p.duration > kDt) w.projectiles_.push_back(p);
    }
    if (!a.finished()) return false;
    w.rebuildBuckets();
    if (w.tick_ % 5 == 0 || (what & kExplored)) w.updateVision();
    return true;
}

}  // namespace gc
