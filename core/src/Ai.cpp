#include "gc/Ai.h"
#include <algorithm>

namespace gc {

AiPlayer::AiPlayer(PlayerId self, Difficulty difficulty, uint64_t seed) : self_(self), difficulty_(difficulty) {
    rng_.s = seed * 0xD1342543DE82EF95ull | 1;
    threshold_ = tuning().firstAttack;
}

const AiPlayer::Tuning& AiPlayer::tuning() const {
    //                              interval army peace first step  courage save  arty  turrets capturers upkeep share, pumps, extractors, air bases, aircraft, missile sites, warships, cunning: see campaign(), highest level
    static constexpr Tuning k[4] = {{80, 18, 480, 2600, 900, 1.5f, false, false, 1, 2, 1.0f, 1, 1, 0, 0, 1, 0, false, 3},
                                    {40, 36, 360, 4500, 1800, 1.1f, true, true, 2, 2, 0.6f, 3, 2, 1, 4, 2, 4, false, 6},
                                    {20, 60, 330, 6500, 3500, 0.9f, true, true, 3, 8, 0.65f, 4, 3, 2, 8, 4, 7, true, 7},
                                    {15, 68, 310, 6400, 3400, 0.95f, true, true, 4, 8, 0.62f, 5, 4, 3, 10, 5, 8, true, 7}};
    return k[static_cast<int>(difficulty_)];
}

void AiPlayer::tick(World& w) {
    if (w.mission() && !w.mission()->sides[self_].base()) return;  // no headquarters, no commander: the mission itself leads these troops
    if (w.over() || w.player(self_).defeated || (w.now() + self_ * 7u) % static_cast<uint32_t>(tuning().interval) != 0) return;
    observe(w);
    build(w);
    train(w);
    if (tuning().saveDamaged) saveDamaged(w);
    drill(w);
    capture(w);
    scout(w);
    airForce(w);
    navy(w);
    if (!defend(w)) campaign(w);
}

bool AiPlayer::send(World& w, Command c) {
    const bool ok = w.execute(self_, c) == Result::Ok;
    ++(ok ? accepted_ : rejected_);
    return ok;
}

void AiPlayer::order(World& w, const std::vector<EntityId>& ids, CommandType type, Vec2 pos) {
    if (ids.empty()) return;
    Command c;
    c.type = type;
    c.units = ids;
    c.pos = pos;
    send(w, c);
}

// ------------------------------------------------------------------------------------ knowledge

void AiPlayer::observe(const World& w) {
    for (const Building& b : w.buildings()) {
        if (!b.alive) continue;
        if (b.owner == self_) {
            if (b.type == BuildingType::Hq) home_ = b.pos;
            else if (distance(b.pos, home_) > 40) outposts_[b.id] = {b.pos, static_cast<uint8_t>(b.type), w.now()};
        }
        else if (!w.allied(self_, b.owner) && w.sees(self_, b)) enemyBuildings_[b.id] = {b.pos, static_cast<uint8_t>(b.type), w.now(), b.level};
    }
    for (const Unit& u : w.units())
        if (u.alive && !w.allied(self_, u.owner) && w.sees(self_, u)) enemyUnits_[u.id] = {u.pos, static_cast<uint8_t>(u.type), w.now(), u.level};

    // Forget what is seen to be gone, and unit sightings older than 90 seconds.
    std::erase_if(enemyBuildings_, [&](const auto& e) { return e.second.seen != w.now() && w.vision(self_, e.second.pos) == 2; });
    std::erase_if(enemyUnits_, [&](const auto& e) {
        return e.second.seen != w.now() && (w.now() - e.second.seen > 90 * kTicksPerSecond || w.vision(self_, e.second.pos) == 2);
    });

    std::erase_if(outposts_, [&](const auto& e) { return w.now() - e.second.seen > 8 * 60 * kTicksPerSecond; });

    int aircraft = 0;
    for (const auto& [id, k] : enemyUnits_) aircraft += w.data().units[k.type].flies();
    for (const auto& [id, k] : enemyBuildings_) if (static_cast<BuildingType>(k.type) == BuildingType::AirBase) aircraft = std::max(aircraft, 1);
    airThreat_ = std::max(airThreat_, aircraft);

    std::erase_if(roles_, [&](const auto& r) { return !w.unit(r.first); });
    std::erase_if(captureGoal_, [&](const auto& r) { return !w.unit(r.first); });
    std::erase_if(oilGoal_, [&](const auto& r) { return !w.unit(r.first); });
    std::erase_if(strike_, [&](EntityId id) { return !w.unit(id); });
    std::erase_if(flank_, [&](EntityId id) { return !w.unit(id); });
    std::erase_if(resting_, [&](EntityId id) { const Unit* u = w.unit(id); return !u || u->hp > w.def(*u).hp * 0.9f; });

    if (w.playerCount() > 2) {  // the nearest enemy still standing; the war goes on with the next one when it falls
        PlayerId prey = kNeutral;
        for (PlayerId p = 0; p < w.playerCount(); ++p) if (w.player(p).seat >= 0 && w.player(p).seat == enemyHome_) prey = p;
        if (prey == kNeutral || w.player(prey).defeated) {
            float nearest = 1e9f;
            for (PlayerId p = 0; p < w.playerCount(); ++p) {
                if (w.allied(self_, p) || w.player(p).defeated || w.player(p).seat < 0) continue;
                const float d = distance(w.map().sites[static_cast<size_t>(w.player(p).seat)].pos, home_);
                if (d < nearest) { nearest = d; enemyHome_ = w.player(p).seat; }
            }
        }
    } else if (enemyHome_ < 0)
        for (size_t i = 0; i < w.siteStates().size(); ++i)
            if (w.siteStates()[i].owner != kNeutral && w.siteStates()[i].owner != self_ && (enemyHome_ < 0 || (w.siteStates()[i].seat && !w.siteStates()[static_cast<size_t>(enemyHome_)].seat))) enemyHome_ = static_cast<int>(i);

    int scouts = 0, capturers = 0;
    for (const auto& [id, r] : roles_) { scouts += r == Role::Scout; capturers += r == Role::Capture; }
    const int wantCapture = tuning().capturers + (w.seconds() < 420 ? 2 : 0);
    for (const Unit& u : w.units()) {
        if (!u.alive || u.owner != self_ || u.scripted || roles_.count(u.id) || !w.def(u).weapon.armed() || !w.def(u).walks()) continue;
        Role r = Role::Army;
        // Fresh off a landing ship: this one is here for the city.
        for (size_t s = 0; s < w.map().sites.size() && r == Role::Army; ++s)
            if (const Site& site = w.map().sites[s]; site.sea && !w.allied(self_, w.siteStates()[s].owner) && distance(u.pos, site.pos) < 14 && distance(u.pos, home_) > 20) { r = Role::Capture; captureGoal_[u.id] = static_cast<int>(s); }
        if (r == Role::Capture) { roles_[u.id] = r; continue; }
        if ((u.type == UnitType::Recon || u.type == UnitType::Scout) && scouts < (difficulty_ == Difficulty::Expert ? 2 : 1)) { r = Role::Scout; ++scouts; }
        else if ((u.type == UnitType::Rifle || u.type == UnitType::Recon) && capturers < wantCapture) { r = Role::Capture; ++capturers; }
        roles_[u.id] = r;
    }
}

std::vector<EntityId> AiPlayer::reserve(const World& w) const {
    std::vector<EntityId> ids;
    for (const auto& [id, r] : roles_)
        if (r == Role::Army && w.unit(id) && w.unit(id)->order.type != OrderType::Board && !resting_.count(id) && !strike_.count(id)) ids.push_back(id);
    return ids;
}

std::vector<EntityId> AiPlayer::strike(const World& w) const {
    std::vector<EntityId> ids;
    for (EntityId id : strike_)
        if (w.unit(id) && !resting_.count(id)) ids.push_back(id);
    return ids;
}

float AiPlayer::strength(const World& w, const std::vector<EntityId>& ids) const {
    float s = 0;
    for (EntityId id : ids)
        if (const Unit* u = w.unit(id)) {
            const UnitDef& d = w.def(*u);
            s += static_cast<float>(d.cost) / kCredit * (0.4f + 0.6f * u->hp / d.hp);
        }
    return s;
}

float AiPlayer::knownEnemyStrength(const World& w, Vec2 near, float radius) const {
    float s = 0;
    for (const auto& [id, k] : enemyUnits_)
        if (distance(k.pos, near) < radius && w.data().harmsGround(w.data().units[k.type].weapon) && !w.data().units[k.type].flies()) s += static_cast<float>(w.data().at(static_cast<UnitType>(k.type), k.level).cost) / kCredit;
    for (const auto& [id, k] : enemyBuildings_)
        if (static_cast<BuildingType>(k.type) == BuildingType::Turret && distance(k.pos, near) < radius) s += 900 * w.data().at(BuildingType::Turret, k.level).work;
    return s;
}

// Building again where the last one was just bombed only feeds the enemy's score.
bool AiPlayer::shunned(const World& w, Vec2 p) const {
    return std::any_of(outposts_.begin(), outposts_.end(), [&](const auto& e) { return e.second.seen != w.now() && distance(e.second.pos, p) < 16; });
}

// The enemy's nearest troops, seen a moment ago, beside the straight way from the base to a place.
const AiPlayer::Known* AiPlayer::onTheWay(const World& w, Vec2 to) const {
    const Vec2 way = to - home_;
    const float far = length(way);
    const Known* first = nullptr;
    float nearest = 1e9f;
    for (const auto& [id, k] : enemyUnits_) {
        const UnitDef& d = w.data().at(static_cast<UnitType>(k.type), k.level);
        if (w.now() - k.seen > 45 * kTicksPerSecond || !d.weapon.armed() || !d.walks() || static_cast<UnitType>(k.type) == UnitType::Recon) continue;
        const float along = far > 0 ? dot(k.pos - home_, way) / far : 0;
        if (along < 0 || along > far + 12 || distance(k.pos, home_ + way * (along / std::max(1.0f, far))) > 22) continue;
        if (along < nearest) { nearest = along; first = &k; }
    }
    return first;
}

// ------------------------------------------------------------------------------------ base

// The side of the base that faces the enemy: turrets and waiting troops belong there.
Vec2 AiPlayer::front(const World& w) const {
    if (enemyHome_ < 0) return home_ + Vec2{0, 9};
    const Vec2 to = w.map().sites[static_cast<size_t>(enemyHome_)].pos - home_, p = home_ + to * (9.0f / std::max(1.0f, length(to)));
    const int cell = w.nav().nearestPassable(MoveClass::Wheeled, p, w.map().region(MoveClass::Wheeled, w.map().index(home_)), 12);
    return cell >= 0 ? w.map().centre(cell) : p;
}

bool AiPlayer::place(World& w, BuildingType t, Vec2 centre, int reach) {
    const BuildingDef& d = w.data()[t];
    // Search outward from the centre; turrets of the base go towards the enemy side.
    Vec2 anchor = centre;
    if (t == BuildingType::Turret) anchor = front(w);
    else if (tuning().cunning && distance(centre, home_) < 1 && enemyHome_ >= 0) {  // what the war is fed from stands behind headquarters
        const Vec2 to = w.map().sites[static_cast<size_t>(enemyHome_)].pos - home_;
        anchor = home_ - to * (6 / std::max(1.0f, length(to)));
    }
    int bx = 0, by = 0;
    float best = 1e9f;
    for (int dy = -reach; dy <= reach; ++dy)
        for (int dx = -reach; dx <= reach; ++dx) {
            const int x = static_cast<int>(centre.x) + dx, y = static_cast<int>(centre.y) + dy;
            float s = distance({static_cast<float>(x) + static_cast<float>(d.w) * 0.5f, static_cast<float>(y) + static_cast<float>(d.h) * 0.5f}, anchor) + rng_.unit() * 0.5f;
            if (s < best && w.inDistrict(t, x, y)) s -= 1.5f;  // built sooner there
            if (s < best) if (const float work = w.earthworks(t, x, y); work > 0) s += 6 + 10 * work;  // level ground first
            if (s < best && w.canPlace(self_, t, x, y) == Result::Ok) { best = s; bx = x; by = y; }
        }
    if (best > 1e8f) return false;
    Command c;
    c.type = CommandType::Place;
    c.what = static_cast<uint8_t>(t);
    c.cx = bx;
    c.cy = by;
    return send(w, c);
}

// What a building's next level is worth to this base just now: new weapons first, then headquarters for the next step of
// research, then what pays for itself soonest, then faster production, then the defences.
const Building* AiPlayer::improve(const World& w, bool& pressing) const {
    const Player& me = w.player(self_);
    const Building* best = nullptr;
    float most = 0;
    pressing = false;
    int highest[kBuildingTypes] = {};
    for (const Building& b : w.buildings())
        if (b.alive && b.owner == self_) { highest[static_cast<int>(b.type)] = std::max(highest[static_cast<int>(b.type)], b.level + b.upgrading()); if (b.upgrading()) return nullptr; }  // one after the other
    for (const Building& b : w.buildings()) {
        if (!b.alive || b.owner != self_) continue;
        if (const Result r = w.canUpgrade(self_, b); r != Result::Ok && r != Result::NoFunds) continue;
        const BuildingDef &now = w.def(b), &then = w.data().at(b.type, b.level + 1);
        const float price = static_cast<float>(w.data().upgradeCost(b.type, b.level + 1)) / kCredit;
        float value = 0;
        bool opens = false;
        for (int i = 0; i < kUnitTypes; ++i) {
            const UnitType t = static_cast<UnitType>(i);
            const UnitDef& d = w.data()[t];
            if (t > UnitType::Extractor && difficulty_ < Difficulty::Hard) continue;
            opens = opens || (d.producer == b.type && d.tech == b.level + 1 && highest[static_cast<int>(b.type)] <= b.level && w.allowed(t) && (t != UnitType::Artillery || tuning().usesArtillery) && (!d.flies() || tuning().wing > 0));
        }
        if (opens) value = b.type == BuildingType::Factory ? 5 : 2;
        else if (w.mission()) continue;
        else if (b.type == BuildingType::Hq) value = me.tech < top(w) && b.level < me.tech ? 1.5f : 0;
        else if (const float gain = static_cast<float>(then.income - now.income + then.pump - now.pump) / kCredit; gain > 0) value = 300 * gain / price;
        else if (b.type == BuildingType::Refinery) value = 300 * static_cast<float>(me.oilPerSecond) / kCredit * now.growth / price;
        else if (World::gathers(now, b.type)) value = 1.6f * (then.lines > now.lines ? 1.5f : 1.0f) / (1 + price / 2500);
        else if (now.weapon.armed()) value = 0.5f;
        if (value > most) { most = value; best = &b; pressing = opens && b.type == BuildingType::Factory; }
    }
    return best;
}

void AiPlayer::build(World& w) {
    const Player& me = w.player(self_);
    const Money cash = me.ledger.balance();
    const auto have = [&](BuildingType t) { return w.allowed(t) ? w.count(self_, t, true) : 99; };  // what the mission rules out is never the next thing to build
    const auto afford = [&](BuildingType t) { return cash >= w.data().at(t, me.tech).cost; };

    int powerSoon = me.powerMade - me.powerUsed;
    for (const Building& b : w.buildings())
        if (b.alive && b.owner == self_ && !b.done()) powerSoon += w.def(b).power;

    // The next building this base needs. Saving up for it is fine; the army only gets what is left.
    BuildingType next = BuildingType::Count;
    // The first refinery stands at home, on the side of the nearest well: its extractor starts at once. Later ones go to the
    // field, so that tankers have a short way; at home where the ground there is too rough.
    // The next one goes to the station from which it shortens the ways of all tankers and extractors the most, if there is level ground.
    std::vector<std::pair<float, Vec2>> spots;
    if (have(BuildingType::Refinery) > 0) {
        std::vector<Vec2> refineries, sources;
        for (const Building& b : w.buildings()) {
            if (!b.alive || b.owner != self_) continue;
            if (b.type == BuildingType::Refinery) refineries.push_back(b.pos);
            else if (b.type == BuildingType::OilPump && b.done()) sources.push_back(b.pos);
        }
        for (const Unit& u : w.units()) if (u.alive && u.owner == self_ && u.well >= 0) sources.push_back(w.map().wells[static_cast<size_t>(u.well)].pos());
        for (const Building& b : w.buildings()) {
            if (!b.alive || b.owner != self_ || b.type != BuildingType::OilPump || !b.done() || shunned(w, b.pos)) continue;
            float sum = 0;
            for (Vec2 p : sources) {
                float way = 1e9f;
                for (Vec2 r : refineries) way = std::min(way, distance(p, r));
                sum += std::max(0.0f, way - 5 - distance(p, b.pos));
            }
            if (sum > 20) spots.push_back({sum, b.pos});
        }
        std::stable_sort(spots.begin(), spots.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    }
    const int port = have(BuildingType::Factory) > 0 && me.tech >= 2 ? yardSite(w) : -1;
    if (powerSoon < 20 || have(BuildingType::Power) < 1) next = BuildingType::Power;
    else if (have(BuildingType::Barracks) < 1) next = BuildingType::Barracks;
    else if (have(BuildingType::Refinery) < 1) next = BuildingType::Refinery;
    else if (have(BuildingType::OilPump) < 1 && w.seconds() < 240) next = BuildingType::OilPump;  // drill() puts it on a well
    else if (have(BuildingType::Logistics) < 1) next = BuildingType::Logistics;
    else if (have(BuildingType::Factory) < 1) next = BuildingType::Factory;
    else if (have(BuildingType::Turret) < 1) next = BuildingType::Turret;
    else if (airThreat_ > 0 && have(BuildingType::Radar) < 1) next = BuildingType::Radar;  // missiles need it
    else if (me.tech >= 2 && have(BuildingType::Sam) < std::min(tuning().sams, (airThreat_ + 1) / 2)) next = BuildingType::Sam;
    else if (have(BuildingType::Logistics) < 2) next = BuildingType::Logistics;
    else if (have(BuildingType::Research) < 1 && me.tech < top(w) && w.mayResearch()) next = BuildingType::Research;
    else if (have(BuildingType::Repair) < 1 && tuning().saveDamaged && me.tech >= 2) next = BuildingType::Repair;
    else if (have(BuildingType::Radar) < 1) next = BuildingType::Radar;
    else if (me.tech >= 2 && have(BuildingType::AirBase) < std::min(1, tuning().bases)) next = BuildingType::AirBase;
    else if (have(BuildingType::Turret) < tuning().turrets) next = BuildingType::Turret;
    else if (have(BuildingType::Factory) < 2 && me.incomePerSecond > 45 * kCredit) next = BuildingType::Factory;
    else if (port >= 0) next = BuildingType::Shipyard;
    else if (have(BuildingType::Refinery) < 2 && have(BuildingType::OilPump) >= 3 && !spots.empty()) next = BuildingType::Refinery;
    else if (me.tech >= 2 && have(BuildingType::AirBase) < tuning().bases && me.incomePerSecond > 60 * kCredit) next = BuildingType::AirBase;
    else if (cash > 6000 * kCredit && have(BuildingType::Barracks) < 2) next = BuildingType::Barracks;
    else if (cash > 6000 * kCredit && have(BuildingType::Factory) < 4 && difficulty_ != Difficulty::Easy) next = BuildingType::Factory;
    else if (have(BuildingType::Logistics) < 4 && difficulty_ != Difficulty::Easy) next = BuildingType::Logistics;
    saving_ = next == BuildingType::Count ? 0 : w.data().at(next, me.tech).cost;
    // The first step of research comes before everything else. The later ones, and the levels of the buildings, when the income
    // carries them: what costs more than some minutes of it would only leave the base without an army.
    const Result study = me.tech < top(w) && w.has(self_, BuildingType::Research) ? w.canResearch(self_) : Result::Busy;
    const Money lesson = me.tech < kLevels ? w.data().levels[static_cast<size_t>(me.tech + 1)].research : 0, income = me.incomePerSecond - me.upkeepPerSecond;
    const bool learns = (study == Result::Ok || study == Result::NoFunds) && (me.tech < 2 || lesson < std::max(income * 240, cash - 1500 * kCredit));
    bool pressing = false;
    const Building* raise = me.tech > 1 ? improve(w, pressing) : nullptr;
    const Money price = raise ? w.data().upgradeCost(raise->type, raise->level + 1) : 0;
    if (raise && !pressing && (next == BuildingType::Power || price > std::max(income * 150, cash - 1500 * kCredit))) raise = nullptr;
    const bool first = learns && me.tech < 2;
    if (learns && !first && !raise && me.research < 0) saving_ = std::max(saving_, lesson);  // or many factories would spend it as it comes in
    if (first) saving_ = lesson;
    else if (raise && (pressing || next == BuildingType::Count || cash > saving_ + price)) {
        saving_ = price;
        if (cash >= price) {
            Command c;
            c.type = CommandType::Upgrade;
            c.target = raise->id;
            send(w, c);
        }
    }
    else if (next == BuildingType::Refinery && afford(next)) {
        if (have(next) < 1) {
            float near = 1e9f;
            Vec2 spot = home_;
            for (const Well& k : w.map().wells) if (const float far = distance(k.pos(), home_); far < near && w.open(k.pos())) { near = far; spot = home_ + (k.pos() - home_) * std::min(1.0f, 9 / std::max(1.0f, far)); }
            spots = {{0.0f, spot}};
        }
        if (std::none_of(spots.begin(), spots.end(), [&](const auto& s) { return place(w, next, s.second, 9); })) place(w, next, home_);
    }
    else if (next == BuildingType::Shipyard) { if (afford(next)) place(w, next, w.map().sites[static_cast<size_t>(port)].pos, 14); }
    else if (next == BuildingType::Sam && afford(next)) {
        // Missiles go where the fewest stand: to the base first, then to refineries far out in the fields.
        const auto cover = [&](Vec2 p) {
            int n = 0;
            for (const Building& b : w.buildings()) n += b.alive && b.owner == self_ && b.type == BuildingType::Sam && distance(b.pos, p) < 12;
            return n;
        };
        Vec2 spot = home_;
        bool away = false;
        int least = cover(home_);
        for (const Building& b : w.buildings())
            if (b.alive && b.owner == self_ && b.type == BuildingType::Refinery && b.done() && distance(b.pos, home_) > 15)
                if (const int n = cover(b.pos); n < least) { least = n; spot = b.pos; away = true; }
        if (!away || !place(w, next, spot, 9)) place(w, next, home_);
    }
    else if (next != BuildingType::Count && next != BuildingType::OilPump && afford(next)) place(w, next, home_);

    for (const Building& b : w.buildings()) {
        if (!b.alive || b.owner != self_ || !b.done()) continue;
        const float hp = b.hp / w.def(b).hp;
        Command c;
        c.target = b.id;
        if (!b.repairing && hp < 0.7f && cash > 500 * kCredit) { c.type = CommandType::Repair; send(w, c); }
        if (b.type == BuildingType::Research && learns && (first || (!pressing && next != BuildingType::Power)) && me.ledger.balance() >= lesson && me.research < 0) { c.type = CommandType::Research; send(w, c); }
    }
}

void AiPlayer::train(World& w) {
    const Player& me = w.player(self_);
    int have[kUnitTypes] = {}, total = 0;
    for (const Unit& u : w.units())
        if (u.alive && u.owner == self_) { ++have[static_cast<int>(u.type)]; total += w.def(u).weapon.armed() && !w.def(u).floats(); }
    for (const Building& b : w.buildings())
        if (b.alive && b.owner == self_)
            for (const QueueItem& q : b.queue) { ++have[static_cast<int>(q.type)]; total += w.data()[q.type].weapon.armed() && !w.data()[q.type].floats(); }
    // Machines that draw oil, and enough tankers for the stations, come before more troops.
    const int rigs = std::min(tuning().rigs, 1 + static_cast<int>(w.seconds() / (tuning().cunning ? 50.0f : 100.0f)));
    const bool drills = w.allowed(UnitType::Extractor) && have[static_cast<int>(UnitType::Extractor)] < rigs;
    const UnitType carrier = drills ? UnitType::Extractor : UnitType::Tanker;
    if (drills || (w.allowed(UnitType::Tanker) && have[static_cast<int>(UnitType::Tanker)] < (w.count(self_, BuildingType::OilPump, false) * 2 + 2) / 3))
        for (const Building& b : w.buildings()) {
            if (!b.alive || b.owner != self_ || b.type != BuildingType::Refinery || !b.done() || !b.queue.empty()) continue;
            Command c;
            c.type = CommandType::Produce;
            c.target = b.id;
            c.what = static_cast<uint8_t>(carrier);
            if (me.ledger.balance() >= w.data().at(carrier, b.level).cost) send(w, c);
            break;
        }
    if (total >= armyLimit(w)) return;
    trainAircraft(w);
    // A larger army than the income can feed leaves nothing to replace losses with.
    if (static_cast<float>(me.upkeepPerSecond) > static_cast<float>(me.incomePerSecond) * (tuning().upkeepShare + 0.3f * lateGame(w))) return;
    // With enough troops for this stage of the match, put money aside for the base first.
    const bool secure = static_cast<float>(total) > 9 + w.seconds() / 40;
    const Money keep = secure || w.count(self_, BuildingType::Factory, true) == 0 ? std::max(saving_, wingSaving_ + fleetSaving_) : wingSaving_ + fleetSaving_;

    // Weigh each unit by how well it answers what has been seen of the enemy.
    // The last places belong to vehicles: they are worth more each, and infantry would fill them all.
    const bool crowded = w.headcount(self_) >= World::kUnitCap * 2 / 3;
    float seen[static_cast<int>(Armor::Count)] = {1.5f, 1, 1, 1};  // the rest, aircraft, count only once they have been seen
    const int jet = static_cast<int>(Armor::Jet);
    seen[jet] = 0.7f * static_cast<float>(airThreat_);
    for (const auto& [id, k] : enemyUnits_) if (!w.data().units[k.type].floats()) seen[static_cast<int>(w.data().units[k.type].armor)] += 1;
    for (const Building& b : w.buildings()) {
        if (!b.alive || b.owner != self_ || !b.done() || b.queue.size() >= static_cast<size_t>(w.def(b).lines) + 1 || b.upgrading()) continue;
        if (b.type != BuildingType::Barracks && b.type != BuildingType::Factory) continue;
        UnitType pick = UnitType::Count;
        float best = 0;
        for (int i = 0; i < kUnitTypes; ++i) {
            const UnitType t = static_cast<UnitType>(i);
            const UnitDef& d = w.data().at(t, b.level);
            if (d.producer != b.type || d.tech > std::min<int>(me.tech, b.level) || !w.allowed(t) || (t == UnitType::Artillery && !tuning().usesArtillery)) continue;
            if (t > UnitType::Extractor && difficulty_ != Difficulty::Expert && difficulty_ != Difficulty::Hard) continue;
            float value = 0;
            for (int a = 0; a < static_cast<int>(Armor::Count); ++a) value += seen[a] * w.data().damage[static_cast<int>(d.weapon.warhead)][a];
            value *= d.weapon.damage / d.weapon.reload;                                    // useful damage per second
            value = value * std::sqrt(d.hp) / std::pow(static_cast<float>(d.cost) / kCredit, 0.75f);
            value /= 1 + 0.35f * static_cast<float>(have[i]);                              // keep the army mixed
            if (t == UnitType::Recon) value = have[i] < 2 ? 1e6f : 0;
            if (t == UnitType::Rifle && have[i] < 2 + tuning().capturers) value = 1e6f;                         // needed to take cities
            else if (crowded && d.armor == Armor::Infantry) continue;
            if (difficulty_ == Difficulty::Expert) {
                // Weight dedicated counters by the recent contact mix, including queued replacements.
                const float armour = seen[static_cast<int>(Armor::Heavy)];
                const float air = seen[jet] + seen[static_cast<int>(Armor::Helicopter)];
                if (t == UnitType::AntiTank && armour > 2 + have[i]) value *= 3;
                if (t == UnitType::AntiAir && air > 1 + have[i]) value *= 4;
                value /= 1 + static_cast<float>(d.upkeep * 90) / static_cast<float>(d.cost);
            } else value *= 0.85f + 0.3f * rng_.unit();
            if (value > best) { best = value; pick = t; }
        }
        if (pick == UnitType::Count || me.ledger.balance() - w.data().at(pick, b.level).cost < (pick == UnitType::Rifle ? 0 : keep)) continue;
        Command c;
        c.type = CommandType::Produce;
        c.target = b.id;
        c.what = static_cast<uint8_t>(pick);
        send(w, c);
    }
}

// ------------------------------------------------------------------------------------ field

void AiPlayer::capture(World& w) {
    const auto& sites = w.map().sites;
    std::vector<int> assigned(sites.size(), 0);
    for (auto it = captureGoal_.begin(); it != captureGoal_.end();) {
        const size_t s = static_cast<size_t>(it->second);
        if (w.allied(self_, w.siteStates()[s].owner)) { it = captureGoal_.erase(it); continue; }
        ++assigned[s];
        ++it;
    }
    for (const auto& [id, r] : roles_) {
        if (r != Role::Capture || captureGoal_.count(id)) continue;
        const Unit& u = *w.unit(id);
        int best = -1;
        float bestScore = 0;
        for (size_t s = 0; s < sites.size(); ++s) {
            if (sites[s].isProtected || !w.open(sites[s].pos) || w.allied(self_, w.siteStates()[s].owner) || assigned[s]) continue;
            if (knownEnemyStrength(w, sites[s].pos, 12) > 150) continue;
            const float score = static_cast<float>(w.siteWorth(s)) / (20 + distance(u.pos, sites[s].pos));
            if (score > bestScore) { bestScore = score; best = static_cast<int>(s); }
        }
        if (best < 0) continue;
        captureGoal_[id] = best;
        ++assigned[static_cast<size_t>(best)];
        order(w, {id}, CommandType::Move, sites[static_cast<size_t>(best)].pos);
    }
}

// Opens oil fields: sends a unit to the best free well, builds there, and leaves the unit on guard.
void AiPlayer::drill(World& w) {
    const auto& wells = w.map().wells;
    constexpr float kFieldReach = 80;  // further out no troops could come in time to save a station
    const auto taken = [&](size_t i) {
        return w.nav().blocked(w.map().index(wells[i].cx, wells[i].cy)) || !w.open(wells[i].pos()) || std::any_of(w.units().begin(), w.units().end(), [&](const Unit& u) { return u.alive && u.owner == self_ && u.well == static_cast<int>(i); });
    };
    if (!w.has(self_, BuildingType::Power) || w.count(self_, BuildingType::Barracks, true) == 0) return;
    const int pumps = w.count(self_, BuildingType::OilPump, true);
    int most = tuning().pumps;
    if (w.mission() && self_ == 0)  // a stand-in for the player also builds what the mission asks for
        for (const Goal& g : w.mission()->goals) if (g.kind == Goal::Kind::Build && g.type == static_cast<int>(BuildingType::OilPump)) most = std::max(most, g.count);
    const int want = std::min(most, 1 + static_cast<int>(w.seconds() / (tuning().cunning ? 45.0f : 80.0f)));

    // Build wherever a well is within reach. A later station waits until there is a refinery to serve it.
    const Money keep = pumps == 0 ? 0 : saving_ / 2;
    if (pumps < want && (pumps < 2 || w.count(self_, BuildingType::Refinery, true) > 0) && w.player(self_).ledger.balance() >= w.data().at(BuildingType::OilPump, w.player(self_).tech).cost + keep)
        for (size_t i = 0; i < wells.size(); ++i) {
            if (taken(i) || distance(wells[i].pos(), home_) > kFieldReach || shunned(w, wells[i].pos()) || w.canPlace(self_, BuildingType::OilPump, wells[i].cx, wells[i].cy) != Result::Ok) continue;
            Command c;
            c.type = CommandType::Place;
            c.what = static_cast<uint8_t>(BuildingType::OilPump);
            c.cx = wells[i].cx;
            c.cy = wells[i].cy;
            send(w, c);
            break;
        }

    // One unit at a time goes ahead to the next field; those that arrived guard theirs.
    int guards = 0;
    for (auto it = oilGoal_.begin(); it != oilGoal_.end();) {
        const Unit& u = *w.unit(it->first);
        const size_t i = static_cast<size_t>(it->second);
        const bool arrived = distance(u.pos, wells[i].pos()) < World::kOutpostRange;
        if (!arrived && u.order.type == OrderType::Idle) order(w, {u.id}, CommandType::Move, wells[i].pos());
        if (!arrived && taken(i)) { roles_.erase(it->first); it = oilGoal_.erase(it); continue; }  // someone was faster
        guards += arrived;
        ++it;
    }
    if (pumps >= want || static_cast<int>(oilGoal_.size()) > guards) return;
    int best = -1;
    float bestScore = 0;
    for (size_t i = 0; i < wells.size(); ++i) {
        if (taken(i) || shunned(w, wells[i].pos()) || knownEnemyStrength(w, wells[i].pos(), 12) > 150) continue;
        float d = distance(wells[i].pos(), home_);
        if (d > kFieldReach) continue;
        bool covered = false;
        for (const auto& [id, g] : oilGoal_) covered = covered || distance(wells[static_cast<size_t>(g)].pos(), wells[i].pos()) < 4;
        for (const Building& b : w.buildings())
            if (b.alive && b.owner == self_ && b.type == BuildingType::Refinery) d = std::min(d, distance(wells[i].pos(), b.pos) * 1.5f);
        const float score = wells[i].yield / (12 + d);
        if (!covered && score > bestScore) { bestScore = score; best = static_cast<int>(i); }
    }
    if (best < 0) return;
    const Vec2 goal = wells[static_cast<size_t>(best)].pos();
    EntityId pick = 0;
    float nearest = 1e9f;
    for (const auto& [id, r] : roles_) {
        const Unit& u = *w.unit(id);
        const bool free = (r == Role::Army && !strike_.count(id)) || (r == Role::Capture && !captureGoal_.count(id)) || (r == Role::Oil && !oilGoal_.count(id));
        const float d = distance(u.pos, goal) + (u.type == UnitType::Rifle || u.type == UnitType::Recon ? 0.0f : 60.0f);
        if (free && d < nearest) { nearest = d; pick = id; }
    }
    if (!pick && pumps == 0 && w.seconds() < 60)  // the very first field is worth the scout
        for (const auto& [id, r] : roles_)
            if (r == Role::Scout || r == Role::Capture) pick = id;
    if (!pick) return;
    roles_[pick] = Role::Oil;
    captureGoal_.erase(pick);
    oilGoal_[pick] = best;
    order(w, {pick}, CommandType::Move, goal);
}

void AiPlayer::scout(World& w) {
    for (const auto& [id, r] : roles_) {
        const Unit* u = w.unit(id);
        if (r != Role::Scout || u->order.type != OrderType::Idle) continue;
        // Look at cities that are out of sight, preferring ones never seen and ones the enemy holds.
        const Site* best = nullptr;
        float bestScore = -1e9f;
        for (size_t s = 0; s < w.map().sites.size(); ++s) {
            const Site& site = w.map().sites[s];
            const uint8_t v = w.vision(self_, site.pos);
            if (site.isProtected || v == 2 || !w.open(site.pos)) continue;
            const PlayerId o = w.siteStates()[s].owner;
            const float score = (v == 0 ? 60.0f : 0.0f) + (w.foe(self_, o) ? 80.0f : 0.0f) - distance(u->pos, site.pos) * 0.5f + rng_.unit() * 40;
            if (score > bestScore) { bestScore = score; best = &site; }
        }
        if (best && difficulty_ == Difficulty::Expert) {
            if (u->plan) continue;
            Command c;
            c.type = CommandType::SetPlan;
            c.units = {id};
            c.what = 1;
            c.stages = {{StageType::Recon, false, 0, (u->pos + best->pos) * 0.5f},
                        {StageType::Recon, false, 0, best->pos}};
            if (!send(w, c)) order(w, {id}, CommandType::Move, best->pos);
        } else if (best) order(w, {id}, CommandType::Move, best->pos);
    }
}

void AiPlayer::saveDamaged(World& w) {
    std::vector<EntityId> hurt;
    for (const auto& [id, r] : roles_) {
        const Unit& u = *w.unit(id);
        const UnitDef& d = w.def(u);
        if (d.armor == Armor::Infantry || u.hp > d.hp * 0.3f || resting_.count(id)) continue;
        hurt.push_back(id);
        resting_.insert(id);
    }
    if (hurt.empty()) return;
    Command c;
    c.type = CommandType::Retreat;
    c.units = hurt;
    send(w, c);
}

// From minute 18 to minute 32 a long war turns into total war: savings go into ever larger armies,
// so that two equal sides do not hold each other in check for ever.
// How far it raises its technology. In a mission the enemy stays what the mission made it, or takes the first step.
int AiPlayer::top(const World& w) const { return w.mission() ? 2 : tuning().top; }

float AiPlayer::lateGame(const World& w) const { return std::clamp((w.seconds() - 18 * 60) / (14 * 60), 0.0f, 1.0f); }
// Money that piles up buys a larger army. The easy opponent begins with that only after its first attack: from minute 11 to minute 15.
int AiPlayer::armyLimit(const World& w) const {
    const float eager = difficulty_ == Difficulty::Easy ? std::clamp((w.seconds() - 11 * 60) / (4 * 60), 0.0f, 1.0f) : 1;
    const float spare = eager * static_cast<float>(w.player(self_).ledger.balance() / kCredit) / 8000;
    return static_cast<int>(static_cast<float>(tuning().armyMax) * (1 + 0.9f * std::max(lateGame(w), std::min(spare, 1.0f))));
}

bool AiPlayer::defend(World& w) {
    const Known* threat = nullptr;
    float nearest = difficulty_ == Difficulty::Expert ? 29 : 20;
    for (const auto& [id, k] : enemyUnits_) {
        if (w.now() - k.seen > 5 * kTicksPerSecond || !w.data().units[k.type].weapon.armed() || !w.data().units[k.type].walks()) continue;
        if (static_cast<UnitType>(k.type) == UnitType::Recon) {  // a passing scout is no attack, one that takes a city is
            bool taking = false;
            for (size_t s = 0; s < w.map().sites.size(); ++s)
                taking = taking || (!w.map().sites[s].isProtected && distance(w.map().sites[s].pos, k.pos) <= World::kCaptureRadius);
            if (!taking) continue;
        }
        const float d = distance(k.pos, home_);
        if (d < nearest) { nearest = d; threat = &k; }
    }
    // A city beside the base that has fallen is taken back even when its captor is out of sight.
    Known lost{};
    for (size_t s = 0; !threat && s < w.map().sites.size(); ++s) {
        const PlayerId o = w.siteStates()[s].owner;
        if (!w.foe(self_, o) || distance(w.map().sites[s].pos, home_) > 14) continue;
        lost.pos = w.map().sites[s].pos;
        threat = &lost;  // a job for the reserve; the campaign goes on
    }
    if (!threat) return false;
    // Units at home meet the attack. A strike force only turns back if it is still close.
    // Raiders and lost cities get a handful of the nearest units, and the campaign goes on.
    const bool raid = threat == &lost || static_cast<UnitType>(threat->type) == UnitType::Recon;
    std::vector<EntityId> ids = reserve(w);
    if (raid) {
        std::sort(ids.begin(), ids.end(), [&](EntityId a, EntityId b) {
            const float da = distance(w.unit(a)->pos, threat->pos), db = distance(w.unit(b)->pos, threat->pos);
            return da != db ? da < db : a < b;
        });
        if (ids.size() > 6) ids.resize(6);
    } else
        for (EntityId id : strike(w))
            if (plan_ == Plan::Stage && distance(w.unit(id)->pos, home_) < 25) ids.push_back(id);
    std::erase_if(ids, [&](EntityId id) { const Unit* u = w.unit(id); return u->order.type == OrderType::AttackMove && distance(u->order.goal, threat->pos) < 6; });
    order(w, ids, CommandType::AttackMove, threat->pos);
    return !raid && (plan_ == Plan::Gather || plan_ == Plan::Fallback);
}

// ------------------------------------------------------------------------------------ air force

void AiPlayer::trainAircraft(World& w) {
    const Player& me = w.player(self_);
    int have[kUnitTypes] = {}, wing = 0, troops = 0;
    wingSaving_ = 0;
    for (const Unit& u : w.units()) troops += u.alive && u.owner == self_ && w.def(u).walks() && w.def(u).weapon.armed();
    for (const Unit& u : w.units())
        if (u.alive && u.owner == self_ && w.def(u).flies()) { ++have[static_cast<int>(u.type)]; ++wing; }
    for (const Building& b : w.buildings())
        if (b.alive && b.owner == self_)
            for (const QueueItem& q : b.queue) if (w.data()[q.type].flies()) { ++have[static_cast<int>(q.type)]; ++wing; }
    if (wing >= tuning().wing) return;
    for (const Building& b : w.buildings()) {
        if (!b.alive || b.owner != self_ || b.type != BuildingType::AirBase || !b.done() || !b.queue.empty()) continue;
        // Fighters answer aircraft that were seen; the rest of the places go to those that strike.
        const int fighters = have[static_cast<int>(UnitType::Fighter)], helis = have[static_cast<int>(UnitType::Helicopter)], bombers = have[static_cast<int>(UnitType::Bomber)];
        UnitType pick = fighters < std::min(airThreat_, tuning().wing / 2) ? UnitType::Fighter : std::min<int>(me.tech, b.level) >= w.data()[UnitType::Bomber].tech && bombers <= helis + 1 ? UnitType::Bomber : UnitType::Helicopter;
        if (difficulty_ == Difficulty::Expert && pick != UnitType::Fighter) {
            const int level = std::min<int>(me.tech, b.level);
            if (level >= 5 && !have[static_cast<int>(UnitType::Drone)]) pick = UnitType::Drone;
            else if (level >= 3 && troops >= 14 && !have[static_cast<int>(UnitType::Lift)]) pick = UnitType::Lift;
            else if (level >= 6 && have[static_cast<int>(UnitType::Ucav)] <= bombers) pick = UnitType::Ucav;
            else if (level >= 4 && !have[static_cast<int>(UnitType::Watch)]) pick = UnitType::Watch;
        }
        if (w.freePads(b) <= 0) continue;
        if (wing < 1 + troops / 8) wingSaving_ = w.data().at(pick, b.level).cost;  // the army waits until this one is paid for
        if (me.ledger.balance() - w.data().at(pick, b.level).cost < (wingSaving_ ? 0 : saving_ / 2) || w.canProduce(self_, b, pick) != Result::Ok) continue;
        wingSaving_ = 0;
        Command c;
        c.type = CommandType::Produce;
        c.target = b.id;
        c.what = static_cast<uint8_t>(pick);
        send(w, c);
        break;
    }
}

// What is worth a sortie: things the enemy lives from, and as little air defence around them as possible.
bool AiPlayer::pickAirTarget(const World& w, Vec2 from, EntityId& out) const {
    float best = -1e9f;
    // Aircraft arrive two minutes sooner than troops that leave at the same time: the base has the same peace from both.
    const bool peace = w.seconds() < tuning().peace + 120;
    for (const auto& [id, k] : enemyBuildings_) {
        if (peace && enemyHome_ >= 0 && distance(k.pos, w.map().sites[static_cast<size_t>(enemyHome_)].pos) < kBaseArea) continue;
        float s = 0;
        switch (static_cast<BuildingType>(k.type)) {
        case BuildingType::Refinery: s = 90; break;
        case BuildingType::AirBase: s = 85; break;
        case BuildingType::Power: s = 80; break;
        case BuildingType::Factory: s = 70; break;
        case BuildingType::OilPump: s = 65; break;
        case BuildingType::Shipyard: s = 75; break;
        case BuildingType::Sam: s = 62; break;
        case BuildingType::Hq: s = 35; break;
        default: s = 45; break;
        }
        // Missile sites count along the whole way there, not only at the end of it.
        const Vec2 way = k.pos - from;
        for (const auto& [other, d] : enemyBuildings_) {
            if (other == id || static_cast<BuildingType>(d.type) != BuildingType::Sam) continue;
            const Vec2 rel = d.pos - from;
            const float t = std::clamp(dot(rel, way) / std::max(1.0f, dot(way, way)), 0.0f, 1.0f);
            if (distance(d.pos, from + way * t) < 12) s -= 24;
        }
        for (const auto& [other, d] : enemyUnits_)
            if (w.data().harmsAir(w.data().units[d.type].weapon) && distance(d.pos, k.pos) < 10) s -= 10;
        s -= distance(k.pos, from) * 0.12f;
        if (s > best) { best = s; out = id; }
    }
    return best > -1e8f;
}

void AiPlayer::airForce(World& w) {
    if (!tuning().wing) return;
    std::vector<EntityId> helis, all;
    int strikers = 0;
    for (const Unit& u : w.units()) {
        const UnitDef& d = w.def(u);
        if (!u.alive || u.owner != self_ || !d.flies() || !w.data().harmsGround(d.weapon)) continue;
        if (difficulty_ == Difficulty::Expert && (u.type == UnitType::Drone || u.type == UnitType::Watch || u.type == UnitType::Lift)) continue;
        ++strikers;
        // Over the place it was sent to: attack what now comes into sight there.
        if (u.flight == Flight::Air && u.ammo >= 1 && (u.order.type == OrderType::Idle || u.order.type == OrderType::Move)) {
            Command c;
            c.type = CommandType::Attack;
            c.units = {u.id};
            float near = 12;
            for (const auto& [id, k] : enemyBuildings_)
                if (const Building* b = w.building(id); b && w.sees(self_, *b) && distance(b->pos, u.order.goal) < near) { near = distance(b->pos, u.order.goal); c.target = id; }
            if (c.target) send(w, c);
            continue;
        }
        if (u.flight != Flight::Parked || u.order.type != OrderType::Idle || u.hp < d.hp * 0.7f || u.ammo < static_cast<float>(d.ammo) * 0.95f || !w.ready(u)) continue;
        all.push_back(u.id);
        if (d.hovers()) helis.push_back(u.id);
    }
    if (difficulty_ == Difficulty::Expert) for (const Unit& u : w.units()) {
        if (!u.alive || u.owner != self_ || u.plan || u.scripted || u.order.type != OrderType::Idle ||
            (u.type != UnitType::Drone && u.type != UnitType::Watch && u.type != UnitType::Lift)) continue;
        const UnitDef& d = w.def(u);
        if (u.flight == Flight::Parked && !w.ready(u)) continue;
        if (u.type == UnitType::Lift && u.riders.empty()) {
            bool loading = false;
            for (const Unit& r : w.units()) loading |= r.alive && r.order.type == OrderType::Board && r.order.target == u.id;
            if (loading) continue;
            Command board;
            board.type = CommandType::Board;
            board.target = u.id;
            for (const auto& [id, role] : roles_) {
                const Unit* soldier = w.unit(id);
                if (role == Role::Army && soldier && !soldier->plan && soldier->order.type == OrderType::Idle &&
                    w.def(*soldier).armor == Armor::Infantry && distance(soldier->pos, u.pos) < 24) board.units.push_back(id);
                if (board.units.size() == 3) break;
            }
            if (!board.units.empty()) send(w, board);
            else if (u.aloft()) order(w, {u.id}, CommandType::Retreat, {});
            continue;
        }
        const Site* best = nullptr;
        float limit = u.fuel * d.speed * 0.32f;
        for (size_t i = 0; i < w.map().sites.size(); ++i) {
            const Site& city = w.map().sites[i];
            if (city.isProtected || !w.open(city.pos) || w.allied(self_, w.siteStates()[i].owner)) continue;
            if (u.type == UnitType::Lift ? knownEnemyStrength(w, city.pos, 14) > 100 : w.vision(self_, city.pos) == 2) continue;
            const float dist = distance(city.pos, u.pos);
            if (dist < limit) { best = &city; limit = dist; }
        }
        if (!best) { if (u.aloft()) order(w, {u.id}, CommandType::Retreat, {}); continue; }
        if (u.type == UnitType::Lift) {
            const bool waiting = std::any_of(w.units().begin(), w.units().end(), [&](const Unit& r) {
                return r.alive && r.order.type == OrderType::Board && r.order.target == u.id;
            });
            if (!waiting) order(w, {u.id}, CommandType::Land, best->pos);
        } else {
            Command recon;
            recon.type = CommandType::SetPlan;
            recon.what = 1;
            recon.units = {u.id};
            recon.stages = {{StageType::Recon, false, 1, best->pos}};
            send(w, recon);
        }
    }
    if (all.empty()) return;
    // Troops at the gates come first: helicopters meet them at once.
    const Known* threat = nullptr;
    float nearest = 24;
    for (const auto& [id, k] : enemyUnits_) {
        const UnitDef& d = w.data().at(static_cast<UnitType>(k.type), k.level);
        if (w.now() - k.seen > 3 * kTicksPerSecond || d.flies() || !d.weapon.armed() || static_cast<UnitType>(k.type) == UnitType::Recon) continue;
        if (const float gap = distance(k.pos, home_); gap < nearest) { nearest = gap; threat = &k; }
    }
    // So do ships that shell the coast.
    for (const auto& [id, k] : enemyUnits_) {
        const UnitDef& d = w.data().at(static_cast<UnitType>(k.type), k.level);
        if (threat || !d.floats() || w.now() - k.seen > 3 * kTicksPerSecond) continue;
        for (const Building& b : w.buildings())
            if (b.alive && b.owner == self_ && w.distanceTo(b, k.pos) < 15) threat = &k;
    }
    if (threat && !helis.empty()) { order(w, helis, CommandType::AttackMove, threat->pos); return; }
    // Otherwise a strike once enough aircraft stand ready together. An attack on a place seen before starts with a flight there.
    if (static_cast<int>(all.size()) < std::min(3, std::max(2, strikers))) return;
    EntityId target = 0;
    if (!pickAirTarget(w, home_, target)) return;
    const Building* b = w.building(target);
    if (b && w.sees(self_, *b)) {
        Command c;
        c.type = CommandType::Attack;
        c.units = all;
        c.target = target;
        send(w, c);
    } else order(w, all, CommandType::Move, enemyBuildings_.at(target).pos);
}

bool AiPlayer::pickTarget(const World& w, Vec2 from, Vec2& out) const {
    // The first wave is too small to storm a base. It takes a city or an outpost, whatever it has seen of the rest,
    // and goes for the base only when the enemy holds nothing else.
    return (raiding() && pickTarget(w, from, out, true)) || pickTarget(w, from, out, false);
}

bool AiPlayer::pickTarget(const World& w, Vec2 from, Vec2& out, bool raid) const {
    float best = -1e9f;
    const auto spared = [&](Vec2 p) { return raid && enemyHome_ >= 0 && distance(p, w.map().sites[static_cast<size_t>(enemyHome_)].pos) < kBaseArea; };
    for (const auto& [id, k] : enemyBuildings_) {
        if (spared(k.pos)) continue;
        const bool hq = static_cast<BuildingType>(k.type) == BuildingType::Hq;
        const bool oil = static_cast<BuildingType>(k.type) == BuildingType::OilPump || static_cast<BuildingType>(k.type) == BuildingType::Refinery;
        const float s = (hq ? 140.0f : oil ? 65.0f : 50.0f) - distance(k.pos, from) * 0.3f;
        if (s > best) { best = s; out = k.pos; }
    }
    // Base not found yet: march on the enemy's home city.
    if (enemyBuildings_.empty() && enemyHome_ >= 0 && !raid) {
        out = w.map().sites[static_cast<size_t>(enemyHome_)].pos;
        best = 60 - distance(out, from) * 0.3f;
    }
    for (size_t i = 0; i < w.siteStates().size(); ++i) {
        const PlayerId o = w.siteStates()[i].owner;
        const Site& site = w.map().sites[i];
        if (!w.foe(self_, o) || spared(site.pos) || !w.open(site.pos)) continue;
        const float s = static_cast<float>(w.siteWorth(i)) / kCredit * 4 - distance(site.pos, from) * 0.3f - knownEnemyStrength(w, site.pos, 14) * 0.01f;
        if (s > best) { best = s; out = site.pos; }
    }
    return best > -1e8f;
}

Vec2 AiPlayer::centreOf(const World& w, const std::vector<EntityId>& ids) const {
    Vec2 c;
    for (EntityId id : ids) c = c + w.unit(id)->pos * (1.0f / static_cast<float>(ids.size()));
    return c;
}

// A counterattack must not find an empty base. Foot soldiers are the best at holding it and the slowest on the road.
// Late in a long war fewer stay, so that it comes to an end.
std::vector<EntityId> AiPlayer::guards(const World& w, std::vector<EntityId> home) const {
    const auto rank = [&](EntityId id) { const UnitType t = w.unit(id)->type; return t == UnitType::AntiTank ? 0 : t == UnitType::Rifle ? 1 : 2; };
    float want = strength(w, home) * 0.22f * (1 - lateGame(w));
    std::stable_sort(home.begin(), home.end(), [&](EntityId a, EntityId b) { return rank(a) < rank(b); });
    size_t n = 0;
    for (; n < home.size() && n < 12 && want > 0; ++n) want -= strength(w, {home[n]});
    home.resize(n);
    return home;
}

bool AiPlayer::overrun(const World& w, const std::vector<EntityId>& force, std::vector<EntityId> here) const {
    if (force.empty()) return false;
    float inside = 0;
    for (const auto& [id, k] : enemyUnits_) {
        const UnitDef& d = w.data().at(static_cast<UnitType>(k.type), k.level);
        if (w.now() - k.seen < 6 * kTicksPerSecond && distance(k.pos, home_) < 25 && d.walks() && w.data().harmsGround(d.weapon)) inside += static_cast<float>(d.cost) / kCredit;
    }
    for (EntityId id : force) if (distance(w.unit(id)->pos, home_) < 25) here.push_back(id);
    const Vec2 c = centreOf(w, force);
    return inside > 1500 && inside > strength(w, here) * 0.8f && distance(c, home_) < distance(c, target_);
}

// The fast third of a wave goes round and comes from another side, where the enemy is known to be weaker.
void AiPlayer::splitOff(const World& w, const std::vector<EntityId>& wave) {
    const Vec2 back = staging_ - target_;
    const int region = w.map().region(MoveClass::Wheeled, w.map().index(home_));
    float best = 1e9f;
    for (const float turn : {-1.0f, 1.0f, -1.4f, 1.4f}) {
        const float c = std::cos(turn), s = std::sin(turn);
        const Vec2 want = target_ + Vec2{back.x * c - back.y * s, back.x * s + back.y * c} * 0.8f;
        const int cell = w.map().inside(want) ? w.nav().nearestPassable(MoveClass::Wheeled, want, region, 12) : -1;
        if (cell < 0) continue;
        const Vec2 p = w.map().centre(cell);
        const float danger = knownEnemyStrength(w, p, 25) + distance(p, home_) * 5;
        if (danger < best) { best = danger; flankStaging_ = p; }
    }
    if (best > 1e8f) return;
    std::vector<EntityId> quick;
    for (EntityId id : wave) {
        const UnitType t = w.unit(id)->type;
        const UnitDef& d = w.data()[t];
        if (d.speed >= w.data()[UnitType::Mbt].speed && t != UnitType::Artillery && d.armor != Armor::Infantry) quick.push_back(id);
    }
    if (quick.size() > wave.size() / 3) quick.resize(wave.size() / 3);
    if (quick.size() >= 5) flank_ = std::set<EntityId>(quick.begin(), quick.end());
}

// The side attack goes for what feeds the enemy, the main body for what is worth most.
Vec2 AiPlayer::sideTarget() const {
    Vec2 best = target_;
    float least = 1e9f;
    for (const auto& [id, k] : enemyBuildings_) {
        const auto t = static_cast<BuildingType>(k.type);
        if ((t != BuildingType::Refinery && t != BuildingType::Power && t != BuildingType::OilPump) || distance(k.pos, target_) >= 45) continue;
        const float d = distance(k.pos, flankStaging_) - (t == BuildingType::Refinery ? 15.0f : 0.0f);
        if (d < least) { least = d; best = k.pos; }
    }
    return best;
}

// Gather, assemble on the way, attack, fall back. The hard opponent is also cunning: guards stay at home, a wave leaves
// in one body and comes from two sides at once, one that was shot up on the way does not storm the base, and after a
// failure the next one is stronger.
void AiPlayer::campaign(World& w) {
    const auto enter = [&](Plan p) { plan_ = p; planSince_ = w.now(); };
    const float inPlan = static_cast<float>(w.now() - planSince_) * kDt;
    const std::vector<EntityId> force = strike(w);
    const auto withdraw = [&](CommandType how) {
        order(w, force, how, home_);
        strike_.clear();
        flank_.clear();
        enter(Plan::Fallback);
    };
    const auto parts = [&](const std::vector<EntityId>& ids) {
        std::pair<std::vector<EntityId>, std::vector<EntityId>> p;  // main body, side attack
        for (EntityId id : ids) (flank_.count(id) ? p.second : p.first).push_back(id);
        return p;
    };
    const auto atBase = [&] { return enemyHome_ >= 0 && distance(target_, w.map().sites[static_cast<size_t>(enemyHome_)].pos) < kBaseArea; };
    const bool cunning = tuning().cunning;

    // New units wait at the rally point for the next wave.
    const Vec2 rally = front(w);
    if (difficulty_ == Difficulty::Expert && w.open(rally) && w.map().inside(rally)) {
        Command c;
        c.type = CommandType::SetRally;
        c.pos = rally;
        for (const Building& b : w.buildings())
            if (b.alive && b.owner == self_ && b.done() && (b.type == BuildingType::Factory || b.type == BuildingType::Barracks)
                && (!b.hasRally || distance(b.rally, rally) > 5)) c.units.push_back(b.id);
        if (!c.units.empty()) send(w, c);
    }
    std::vector<EntityId> home = reserve(w);
    std::vector<EntityId> stray;
    for (EntityId id : home)
        if (w.unit(id)->order.type == OrderType::Idle && distance(w.unit(id)->pos, rally) > 9) stray.push_back(id);
    order(w, stray, CommandType::AttackMove, rally);
    if (cunning) {
        std::erase_if(home, [&](EntityId id) { return distance(w.unit(id)->pos, rally) > 30; });
        if ((plan_ == Plan::Stage || plan_ == Plan::Assault) && overrun(w, force, home)) { withdraw(CommandType::AttackMove); return; }
    }

    switch (plan_) {
    case Plan::Gather: {
        // Attack once strong enough, or anyway when the army is as big as it will get.
        float power = strength(w, home);
        // Ships, aircraft and garrisons take places too: with none left, waiting makes the army no stronger.
        const bool full = (static_cast<float>(home.size()) >= static_cast<float>(armyLimit(w)) * 0.65f || w.headcount(self_) >= World::kUnitCap * 9 / 10) && inPlan > 45;
        if ((power < threshold_ && !full) || home.empty() || !pickTarget(w, home_, target_)) return;
        if (cunning && atBase()) {
            for (EntityId id : guards(w, home)) std::erase(home, id);
            power = strength(w, home);
            if ((power < std::max(threshold_, lesson_ * 1.25f) && !full) || home.empty()) return;
        }
        // Everyone gets some time to build. Cities and oil fields may be fought over from the start.
        if (w.seconds() < tuning().peace && atBase()) return;
        if (power < knownEnemyStrength(w, target_, 25) * tuning().courage && !full) return;
        // Assemble on the way, far enough out that the enemy's own troops do not pick off those who arrive first.
        constexpr float kAssembly = 75;
        const Vec2 back = home_ - target_;
        const float d = length(back);
        staging_ = d > kAssembly + 16 ? target_ + back * (kAssembly / d) : rally;
        const int cell = w.nav().nearestPassable(MoveClass::Wheeled, staging_, w.map().region(MoveClass::Wheeled, w.map().index(w.unit(home[0])->pos)), 30);
        if (cell >= 0) staging_ = w.map().centre(cell);
        // Whoever already waits on that road would pick the column apart as it passes. Meet them in one body first.
        if (const Known* ambush = onTheWay(w, staging_)) {
            const float force = knownEnemyStrength(w, ambush->pos, 20);
            if (force > power * 0.2f) {
                if (power < force * tuning().courage && !full) return;
                target_ = ambush->pos;
                staging_ = rally;
            }
        }
        strike_ = std::set<EntityId>(home.begin(), home.end());
        planned_ = power;
        flank_.clear();
        if (cunning && atBase() && home.size() >= 24) splitOff(w, home);
        const auto [body, side] = parts(home);
        order(w, body, CommandType::AttackMove, staging_);
        order(w, side, CommandType::AttackMove, flankStaging_);
        enter(Plan::Stage);
        break;
    }
    case Plan::Stage: {
        size_t here = 0;
        for (EntityId id : force) here += distance(w.unit(id)->pos, staging_) < 10 || (flank_.count(id) && distance(w.unit(id)->pos, flankStaging_) < 10);
        if (force.empty() || (inPlan > 260 && !here)) { strike_.clear(); enter(Plan::Gather); return; }
        if (here * 10 < force.size() * 7 && inPlan < 260) return;
        committed_ = strength(w, force);
        if (cunning && atBase() && committed_ < planned_ * 0.6f) { withdraw(CommandType::Retreat); return; }
        ++waves_;
        const auto [body, side] = parts(force);
        order(w, body, CommandType::AttackMove, target_);
        sideWaits_ = !side.empty();
        enter(Plan::Assault);
        break;
    }
    case Plan::Assault: {
        if (sideWaits_) {
            const auto [body, side] = parts(force);
            const auto seconds = [&](const std::vector<EntityId>& ids, Vec2 goal) {
                float slowest = 1e9f;
                for (EntityId id : ids) slowest = std::min(slowest, w.data()[w.unit(id)->type].speed);
                return distance(centreOf(w, ids), goal) / slowest;
            };
            if (body.empty() || side.empty() || seconds(body, target_) <= seconds(side, sideTarget()) + 3) {
                order(w, side, CommandType::AttackMove, sideTarget());
                sideWaits_ = false;
            }
        }
        const float left = strength(w, force), against = knownEnemyStrength(w, target_, 25);
        const bool losing = left < committed_ * 0.35f && left * tuning().courage < against + 1;
        const bool ahead = left > committed_ * 0.5f && left > against;  // an attack that gains ground goes on
        if (force.empty() || losing || (inPlan > (raiding() ? 200 : 400) && (raiding() || !ahead))) {
            if (atBase()) lesson_ = committed_;
            threshold_ = std::min(threshold_ + tuning().attackStep, 26000.0f);
            withdraw(CommandType::Retreat);
            return;
        }
        std::vector<EntityId> idle;
        for (EntityId id : force)
            if (w.unit(id)->order.type == OrderType::Idle && !w.unit(id)->target) idle.push_back(id);
        if (idle.size() * 2 < force.size()) return;
        // The objective is taken: carry on to the next one, or go home when nothing is known.
        flank_.clear();
        sideWaits_ = false;
        if (pickTarget(w, centreOf(w, force), target_)) order(w, force, CommandType::AttackMove, target_);
        else { strike_.clear(); enter(Plan::Fallback); }
        break;
    }
    case Plan::Fallback:
        if (inPlan > 25) enter(Plan::Gather);
        break;
    }
}

}  // namespace gc
