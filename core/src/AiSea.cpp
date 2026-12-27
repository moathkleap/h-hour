// The computer opponent at sea: when a shipyard pays, what to build there, where the fleet goes, and landings.
// The same limits as on land: it knows what it has seen, pays for everything, and acts through World::execute().
#include <algorithm>
#include "gc/Ai.h"

namespace gc {

float AiPlayer::knownFleetStrength(const World& w, int sea, Vec2 near, float radius) const {
    float s = 0;
    for (const auto& [id, k] : enemyUnits_) {
        const UnitDef& d = w.data().units[k.type];
        if (d.floats() && d.weapon.armed() && distance(k.pos, near) < radius && w.map().region(MoveClass::Ship, w.map().index(k.pos)) == sea) s += static_cast<float>(d.cost) / kCredit;
    }
    return s;
}

float AiPlayer::seaPrize(const World& w, int sea) const {
    const auto& sites = w.map().sites;
    float prize = 0;
    for (size_t j = 0; j < sites.size(); ++j) {
        const PlayerId o = w.siteStates()[j].owner;
        if (sites[j].sea == sea && o != self_ && o != kNeutral) prize += 2 + static_cast<float>(w.siteIncome(j)) / kCredit;
    }
    for (const auto& [id, k] : enemyBuildings_) if (w.nav().nearestPassable(MoveClass::Ship, k.pos, sea, 9) >= 0) prize += 4;
    return prize + knownFleetStrength(w, sea, home_, 1e9f) / 300;
}

// Ships are bought from what the army on land can spare: a war lost at the headquarters is not won at sea.
// Enemy ships that have been seen are answered in kind.
float AiPlayer::fleetBudget(const World& w, int sea) const {
    float army = 0;
    for (const Unit& u : w.units())
        if (const UnitDef& d = w.data()[u.type]; u.alive && u.owner == self_ && d.walks() && d.weapon.armed()) army += static_cast<float>(d.cost) / kCredit;
    return army * (difficulty_ == Difficulty::Hard ? 0.4f : 0.25f) + knownFleetStrength(w, sea, home_, 1e9f) * 0.8f;
}

// A yard belongs on the sea where the enemy has most: without a city there it waits for one, rather than
// paying for a harbour on quiet water first. It goes to the own city closest to home,
// and a second one to the other sea when nothing is left to win on the first.
int AiPlayer::yardSite(const World& w) const {
    if (!tuning().fleet || !w.allowed(BuildingType::Shipyard)) return -1;
    const auto& sites = w.map().sites;
    int best = -1, yards = 0, served = 0;
    for (const Building& b : w.buildings())
        if (b.alive && b.owner == self_ && w.data()[b.type].coast) { ++yards; served = w.map().seaAt(b.cx, b.cy, w.data()[b.type].w, w.data()[b.type].h); }
    if (yards > 1 || (yards && seaPrize(w, served) >= 6)) return -1;
    int most = 0;
    float prize = 0;
    for (const Site& s : sites)
        if (s.sea && s.sea != served && s.sea != most)
            if (const float v = seaPrize(w, s.sea); v > prize) { prize = v; most = s.sea; }
    if (!most || prize < (yards ? 12 : 6) || fleetBudget(w, most) < 1500) return -1;
    float nearest = 1e9f;
    for (size_t i = 0; i < sites.size(); ++i) {
        if (sites[i].sea != most || w.siteStates()[i].owner != self_ || shunned(w, sites[i].pos) || knownEnemyStrength(w, sites[i].pos, 16) > 300) continue;
        const float d = distance(sites[i].pos, home_);
        if (d < nearest) { nearest = d; best = static_cast<int>(i); }
    }
    return best;
}

void AiPlayer::navy(World& w) {
    fleetSaving_ = 0;
    if (!tuning().fleet) return;
    const Building* yard = nullptr;  // of two, the one on the sea that matters more
    int sea = 0;
    float most = -1;
    for (const Building& b : w.buildings()) {
        if (!b.alive || b.owner != self_ || !b.done() || !w.data()[b.type].coast) continue;
        const int s = w.map().seaAt(b.cx, b.cy, w.data()[b.type].w, w.data()[b.type].h);
        if (const float prize = seaPrize(w, s); prize > most) { most = prize; yard = &b; sea = s; }
    }
    for (const Unit& u : w.units())  // ships whose yard is gone fight on
        if (!sea && u.alive && u.owner == self_ && w.data()[u.type].floats()) sea = w.map().region(MoveClass::Ship, w.map().index(u.pos));
    if (!sea) return;
    if (yard) trainFleet(w, *yard, sea);
    sail(w, sea);
    invade(w, sea);
}

void AiPlayer::trainFleet(World& w, const Building& yard, int sea) {
    const Player& me = w.player(self_);
    int have[kUnitTypes] = {}, warships = 0, troops = 0, theirs = 0, subs = 0;
    float worth = 0;
    const auto count = [&](UnitType t) {
        const UnitDef& d = w.data()[t];
        ++have[static_cast<int>(t)];
        warships += d.floats() && d.weapon.armed();
        if (d.floats()) worth += static_cast<float>(d.cost) / kCredit;
        troops += d.walks() && d.weapon.armed();
    };
    for (const Unit& u : w.units())
        if (u.alive && u.owner == self_ && (!w.data()[u.type].floats() || w.map().region(MoveClass::Ship, w.map().index(u.pos)) == sea)) count(u.type);
    for (const QueueItem& q : yard.queue) count(q.type);
    for (const auto& [id, k] : enemyUnits_) { theirs += w.data().units[k.type].floats(); subs += w.data().units[k.type].dives(); }
    if (!yard.queue.empty()) return;

    const auto of = [&](UnitType t) { return static_cast<float>(have[static_cast<int>(t)]); };
    UnitType pick = UnitType::Count;
    if (warships >= 2 && of(UnitType::LandingShip) < 1 && landingSite(w, sea, yard.pos) >= 0) pick = UnitType::LandingShip;
    else if (warships < tuning().fleet) {
        // One boat with sonar scouts; frigates are the core; guns for the coast and torpedoes for ships come with technology.
        const std::pair<UnitType, float> wish[] = {
            {UnitType::PatrolBoat, of(UnitType::PatrolBoat) < 1 ? 3.0f : 0.3f + 0.4f * static_cast<float>(subs)},
            {UnitType::Frigate, (2.0f + 0.4f * static_cast<float>(subs) + 0.2f * static_cast<float>(airThreat_)) / (1 + of(UnitType::Frigate))},
            {UnitType::Destroyer, 2.6f / (1 + of(UnitType::Destroyer))},
            {UnitType::Submarine, (theirs > 0 ? 2.4f : 0.5f) / (1 + of(UnitType::Submarine))}};
        float best = 0;
        for (const auto& [t, value] : wish) {
            const float v = value * (0.85f + 0.3f * rng_.unit());
            if (w.data()[t].tech <= me.tech && v > best) { best = v; pick = t; }
        }
    }
    if (pick == UnitType::Count || static_cast<float>(me.upkeepPerSecond) > static_cast<float>(me.incomePerSecond) * tuning().upkeepShare) return;
    const Money cost = w.data()[pick].cost;
    if (worth + static_cast<float>(cost) / kCredit > fleetBudget(w, sea)) return;
    if (warships < 1 + troops / 8) fleetSaving_ = cost;  // the army waits until this one is paid for
    if (me.ledger.balance() - cost < (fleetSaving_ ? 0 : saving_ / 2) || w.canProduce(self_, yard, pick) != Result::Ok) return;
    fleetSaving_ = 0;
    Command c;
    c.type = CommandType::Produce;
    c.target = yard.id;
    c.what = static_cast<uint8_t>(pick);
    send(w, c);
}

// Something of the enemy's that guns can reach from the water, or a coastal city of theirs. `there`: leave out what lies right at hand.
bool AiPlayer::pickSeaTarget(const World& w, int sea, Vec2 from, float reach, bool there, Vec2& out) const {
    float best = -1e9f;
    const auto consider = [&](Vec2 p, float value) {
        const int cell = w.nav().nearestPassable(MoveClass::Ship, p, sea, static_cast<int>(reach));
        if (cell < 0 || (there && distance(w.map().centre(cell), from) < 7)) return;
        const float s = value - distance(p, from) * 0.25f - knownFleetStrength(w, sea, p, 20) * 0.01f;
        if (s > best) { best = s; out = w.map().centre(cell); }
    };
    for (const auto& [id, k] : enemyBuildings_) consider(k.pos, static_cast<BuildingType>(k.type) == BuildingType::Shipyard ? 80.0f : w.data().buildings[k.type].weapon.armed() ? 40.0f : 60.0f);
    for (size_t i = 0; i < w.map().sites.size(); ++i) {
        const PlayerId o = w.siteStates()[i].owner;
        if (w.map().sites[i].sea == sea && o != self_ && o != kNeutral) consider(w.map().sites[i].pos, 45);
    }
    return best > -1e8f;
}

void AiPlayer::sail(World& w, int sea) {
    std::vector<EntityId> fit, hurt, idle;
    Vec2 harbour = home_;
    bool docks = false, guns = false;
    float nearHome = 1e9f;
    for (const Building& b : w.buildings())
        if (b.alive && b.owner == self_ && b.done() && w.data()[b.type].coast && w.map().seaAt(b.cx, b.cy, w.data()[b.type].w, w.data()[b.type].h) == sea) { harbour = w.harbour(b); docks = true; }
    Vec2 centre{};
    for (const Unit& u : w.units()) {
        const UnitDef& d = w.data()[u.type];
        if (!u.alive || u.owner != self_ || u.scripted || !d.floats() || !d.weapon.armed() || w.map().region(MoveClass::Ship, w.map().index(u.pos)) != sea) continue;
        if (docks && tuning().saveDamaged && u.hp < d.hp * 0.35f && !resting_.count(u.id)) { hurt.push_back(u.id); resting_.insert(u.id); }
        if (resting_.count(u.id)) continue;
        fit.push_back(u.id);
        guns = guns || u.type == UnitType::Destroyer;
        centre = centre + u.pos;
        if (u.order.type == OrderType::Idle && !u.target) idle.push_back(u.id);
    }
    if (!hurt.empty()) order(w, hurt, CommandType::Retreat, harbour);
    if (fit.empty()) { sailing_ = false; return; }
    centre = centre * (1 / static_cast<float>(fit.size()));

    // Enemy ships off the own coast come first.
    const Known* threat = nullptr;
    for (const auto& [id, k] : enemyUnits_) {
        if (!w.data().units[k.type].floats() || w.now() - k.seen > 10 * kTicksPerSecond || w.map().region(MoveClass::Ship, w.map().index(k.pos)) != sea) continue;
        float d = docks ? distance(k.pos, harbour) : 1e9f;
        for (size_t i = 0; i < w.map().sites.size(); ++i)
            if (w.map().sites[i].sea == sea && w.siteStates()[i].owner == self_) d = std::min(d, distance(k.pos, w.map().sites[i].pos));
        if (d < 26 && d < nearHome) { nearHome = d; threat = &k; }
    }
    const float power = strength(w, fit);
    // On a long coast ships that answer every alarm come one by one and are sunk one by one: a cunning admiral sends those who
    // are together, if they are enough. The others gather at the harbour.
    std::vector<EntityId> go = fit;
    const bool cunning = tuning().cunning;
    const Vec2 body = sailing_ || !docks ? centre : harbour;
    if (cunning) std::erase_if(go, [&](EntityId id) { const Vec2 p = w.unit(id)->pos; return distance(p, body) > 22 && !(threat && distance(p, threat->pos) < 22); });
    const bool together = !cunning || go.size() * 10 >= fit.size() * 7;
    if (threat && strength(w, go) >= knownFleetStrength(w, sea, threat->pos, 18) * (cunning ? 1.0f : 0.7f)) {
        std::erase_if(go, [&](EntityId id) { const Unit* u = w.unit(id); return u->target || (u->order.type == OrderType::AttackMove && distance(u->order.goal, threat->pos) < 6); });
        order(w, go, CommandType::AttackMove, threat->pos);
        return;
    }

    const float reach = guns ? 12.0f : 7.0f;
    if (!sailing_) {
        const size_t group = static_cast<size_t>(std::max(2, tuning().fleet / 2));
        const bool ready = fit.size() >= group && together && pickSeaTarget(w, sea, centre, reach, false, seaGoal_) && power >= knownFleetStrength(w, sea, seaGoal_, 22) * tuning().courage;
        if (!ready) {
            std::erase_if(idle, [&](EntityId id) { return distance(w.unit(id)->pos, harbour) < 11; });
            if (docks) order(w, idle, CommandType::AttackMove, harbour);
            return;
        }
        sailing_ = true;
        order(w, fit, CommandType::AttackMove, seaGoal_);
        return;
    }
    if (power < knownFleetStrength(w, sea, centre, 22) * 0.6f) {  // met more than it can handle
        sailing_ = false;
        order(w, fit, docks ? CommandType::Retreat : CommandType::Move, harbour);
        return;
    }
    if (idle.size() * 2 < fit.size()) return;
    // Nothing left to shoot at here: on to the next place. If there is none, the fleet stays and keeps the coast under its guns.
    if (pickSeaTarget(w, sea, centre, reach, true, seaGoal_)) order(w, fit, CommandType::AttackMove, seaGoal_);
}

// ------------------------------------------------------------------------------------ landings

int AiPlayer::landingSite(const World& w, int sea, Vec2 from) const {
    int best = -1;
    float bestScore = 0;
    for (size_t i = 0; i < w.map().sites.size(); ++i) {
        const Site& s = w.map().sites[i];
        const PlayerId o = w.siteStates()[i].owner;
        if (s.sea != sea || o == self_ || knownEnemyStrength(w, s.pos, 13) > 500 || shunned(w, s.pos)) continue;
        const float score = static_cast<float>(w.siteIncome(i)) * (o == kNeutral ? 1.0f : 1.8f) / (40 + distance(s.pos, from));
        if (score > bestScore) { bestScore = score; best = static_cast<int>(i); }
    }
    return best;
}

void AiPlayer::invade(World& w, int sea) {
    const auto dismiss = [&] { std::erase_if(roles_, [](const auto& r) { return r.second == Role::Marine; }); landSite_ = -1; };
    const auto usable = [&](const Unit& u) { return u.alive && u.owner == self_ && !u.scripted && w.data()[u.type].hold > 0 && w.map().region(MoveClass::Ship, w.map().index(u.pos)) == sea; };
    const Unit* ship = w.unit(lander_);
    if (ship && !usable(*ship)) ship = nullptr;
    if (!ship) {
        dismiss();
        lander_ = 0;
        for (const Unit& u : w.units()) if (usable(u)) lander_ = u.id;
        if (!(ship = w.unit(lander_))) return;
    }
    if (landSite_ < 0) {
        const int site = landingSite(w, sea, ship->pos);
        if (site < 0) return;
        Command c;
        c.type = CommandType::Board;
        c.target = lander_;
        std::vector<EntityId> men = reserve(w);  // infantry takes cities, and most of it fits on board
        std::erase_if(men, [&](EntityId id) { return w.data()[w.unit(id)->type].armor != Armor::Infantry; });
        std::sort(men.begin(), men.end(), [&](EntityId a, EntityId b) {
            const float da = distance(w.unit(a)->pos, ship->pos), db = distance(w.unit(b)->pos, ship->pos);
            return da != db ? da < db : a < b;
        });
        if (men.size() > 6) men.resize(6);
        if (ship->riders.empty() && men.size() < 3) return;
        c.units = men;
        if (!men.empty() && !send(w, c)) return;
        for (EntityId id : men) roles_[id] = Role::Marine;
        landSite_ = site;
        landSince_ = w.now();
        return;
    }
    const float age = static_cast<float>(w.now() - landSince_) * kDt;
    bool waiting = false;
    for (const auto& [id, r] : roles_) waiting = waiting || (r == Role::Marine && w.unit(id)->order.type == OrderType::Board);
    if (ship->order.type == OrderType::Land) return;
    if (ship->riders.empty()) { if (!waiting || age > 240) dismiss(); return; }
    if (waiting && age < 200) return;
    // Everyone is on board, or it has waited long enough. The city may have changed hands meanwhile.
    if (const int site = landingSite(w, sea, ship->pos); site >= 0) {
        const int goal = site;
        dismiss();
        landSite_ = goal;
        landSince_ = w.now();
        order(w, {lander_}, CommandType::Land, w.map().sites[static_cast<size_t>(goal)].pos);
    }
}

}  // namespace gc
