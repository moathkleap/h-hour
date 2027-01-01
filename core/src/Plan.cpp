// Plans: several stages that a group carries out one after another without being told again. The group moves on together,
// answers whoever stands in its way with as many of its units as that takes, and goes back to its task.
// It is looked after once a second; in between its units follow ordinary orders like any others.
#include <algorithm>
#include "gc/World.h"

namespace gc {
namespace {
constexpr uint32_t kSecond = kTicksPerSecond;
constexpr float kAlert = 12;        // an armed enemy this close to one of the group, or as far as its gun reaches, is a threat
constexpr float kSweep = 10;        // what is hostile this close to the place of an attack has to go
constexpr float kLeash = 16;        // defenders do not run further from their post
constexpr float kAnswer = 2.5f;     // how much stronger than the threat those are that turn against it
Vec2 rough(Vec2 p) { return {std::floor(p.x / 3) * 3 + 1.5f, std::floor(p.y / 3) * 3 + 1.5f}; }  // so that a group shares one search
}  // namespace

const Plan* World::plan(uint16_t id) const {
    for (const Plan& p : plans_) if (p.id == id && id) return &p;
    return nullptr;
}

Stage World::current(const Plan& p) const {
    if (p.now < p.stages.size()) return p.stages[p.now];
    Stage s;  // all done: back to where they gather, or guard the last place
    s.type = p.home ? StageType::Move : StageType::Defend;
    s.pos = p.home ? p.back : p.stages.back().pos;
    return s;
}

Result World::setPlan(PlayerId owner, const Command& c, std::vector<EntityId> ids) {
    std::erase_if(ids, [&](EntityId id) { return def(*unit(id)).cargo > 0; });  // oil is not a matter of war
    if (ids.empty()) return Result::NotYours;
    if (c.stages.empty() || c.stages.size() > static_cast<size_t>(kStagesMax)) return Result::Invalid;

    // Changing the plan of a whole group goes on where it is; anybody else begins a new one.
    const uint16_t had = unit(ids[0])->plan;
    bool same = had != 0 && std::all_of(ids.begin(), ids.end(), [&](EntityId id) { return unit(id)->plan == had; });
    if (same) for (const Unit& u : units_) if (u.alive && u.plan == had && std::find(ids.begin(), ids.end(), u.id) == ids.end()) same = false;
    const Plan* old = plan(had);

    std::vector<Stage> stages = c.stages;
    for (Stage& s : stages) {
        if (!std::isfinite(s.pos.x) || !std::isfinite(s.pos.y) || !map_.inside(s.pos) || s.type >= StageType::Count || s.hold > kHoldMax || s.timeout > 30 || s.support > 12) return Result::Invalid;
        if (!open(s.pos)) return Result::NotAllowed;
        if (s.target) {
            const Unit* tu = unit(s.target);
            const Building* tb = building(s.target);
            const bool known = old && std::any_of(old->stages.begin(), old->stages.end(), [&](const Stage& o) { return o.target == s.target; });
            if (s.type != StageType::Attack) s.target = 0;
            else if (!known) {
                if ((!tu && !tb) || allied(tu ? tu->owner : tb->owner, owner)) return Result::BadTarget;
                if (tu ? !sees(owner, *tu) : !sees(owner, *tb)) return Result::NotVisible;
            }
        }
        if (s.type == StageType::Attack) s.clear = true;
        const bool way = std::any_of(ids.begin(), ids.end(), [&](EntityId id) {
            const Unit& u = *unit(id);
            const MoveClass m = def(u).move;
            return u.flight != Flight::None || nav_.nearestPassable(m, s.pos, map_.region(m, map_.index(u.pos)), 40) >= 0;
        });
        if (!way) return Result::Unreachable;
    }

    if (same && old) {
        Plan& p = plans_[static_cast<size_t>(old - plans_.data())];
        bool goesOn = p.now < stages.size() && !(p.now >= p.stages.size() && p.home);
        for (size_t i = 0; goesOn && i <= p.now && i < p.stages.size(); ++i) goesOn = p.stages[i] == stages[i];
        if (p.paused && (!goesOn || p.now >= p.stages.size())) return Result::Busy;
        const bool finished = p.now >= p.stages.size();
        p.stages = std::move(stages);
        p.home = c.what & 1;
        if (goesOn && !finished) return Result::Ok;
        if (!goesOn) p.now = static_cast<uint8_t>(std::clamp(c.cx, 0, static_cast<int>(p.stages.size()) - 1));
        beginStage(p);
        return Result::Ok;
    }
    Plan p;
    do { if (++planIds_ == 0) planIds_ = 1; } while (plan(planIds_));
    p.id = planIds_;
    p.owner = owner;
    p.home = c.what & 1;
    p.now = static_cast<uint8_t>(std::clamp(c.cx, 0, static_cast<int>(stages.size()) - 1));
    p.stages = std::move(stages);
    for (EntityId id : ids) mutableUnit(id)->plan = p.id;
    plans_.push_back(std::move(p));
    beginStage(plans_.back());
    return Result::Ok;
}

void World::march(const Plan& p, Unit& u) {
    u.duty = Duty::March;
    u.order = {OrderType::Move, u.hub, u.post, 0, p.pace, {}, p.road};
    u.stall = 0;
    u.closest = 1e9f;
}

// Everybody gets a place around the goal: armour in front, then infantry, and what has to be protected behind them.
void World::beginStage(Plan& p) {
    p.since = p.quiet = tick_;
    p.there = p.met = 0;
    p.hurt = 0;
    p.pace = 0;
    p.road = MoveClass::Count;
    const bool homeward = p.now >= p.stages.size() && p.home;
    std::vector<EntityId> ids, rolling;
    Vec2 middle{};
    for (const Unit& u : units_) if (u.alive && u.plan == p.id) ids.push_back(u.id);
    for (EntityId id : ids) if (unit(id)->flight == Flight::None && !def(*unit(id)).floats()) { rolling.push_back(id); middle = middle + unit(id)->pos; }
    if (homeward) {
        const Vec2 from = rolling.empty() ? unit(ids[0])->pos : unit(rolling[0])->pos;
        const Building* best = nullptr;
        const auto rank = [&](const Building& b) { return distance(b.hasRally ? b.rally : b.pos, from) + (b.hasRally ? 0 : 5000.0f) + (b.type == BuildingType::Hq ? 0 : b.hasRally ? 0 : 5000.0f); };
        for (const Building& b : buildings_)
            if (b.alive && b.owner == p.owner && b.done() && !def(b).coast && (b.hasRally || b.type == BuildingType::Hq || b.type == BuildingType::Repair) && (!best || rank(b) < rank(*best))) best = &b;
        p.back = !best ? p.stages.back().pos : best->hasRally ? best->rally : best->pos + Vec2{0, static_cast<float>(def(*best).h) * 0.5f + 2.5f};
    }
    const Vec2 goal = current(p).pos;
    const std::vector<EntityId> all = ids;
    if (homeward)
        std::erase_if(ids, [&](EntityId id) {
            Unit& u = *mutableUnit(id);
            const bool sails = def(u).floats();
            if (!sails && u.flight == Flight::None) return false;
            if (sails) dock(u); else if (takePad(u)) u.order = {OrderType::Retreat, u.pos, u.pos, 0, 0};
            u.duty = Duty::March;
            u.hub = u.order.goal; u.post = u.order.slot;
            return true;
        });
    if (!ids.empty()) orderGroup(p.owner, ids, OrderType::AttackMove, goal, 0);
    for (EntityId id : ids) {
        const Unit& u = *unit(id);
        if (u.flight != Flight::None) continue;
        if (u.order.pace > 0) p.pace = p.pace > 0 ? std::min(p.pace, u.order.pace) : u.order.pace;
        if (u.order.road != MoveClass::Count) p.road = u.order.road;
    }
    if (rolling.size() > 1) {
        Vec2 ahead = goal - middle * (1 / static_cast<float>(rolling.size()));
        ahead = ahead * (1 / std::max(1.0f, length(ahead)));
        std::vector<Vec2> places;
        for (EntityId id : rolling) places.push_back(unit(id)->order.slot);
        std::stable_sort(places.begin(), places.end(), [&](Vec2 a, Vec2 b) { return dot(a, ahead) > dot(b, ahead); });
        const auto rank = [&](EntityId id) {
            const UnitDef& d = def(*unit(id));
            return !d.weapon.armed() ? 5 : !data_.harmsGround(d.weapon) ? 4 : d.weapon.minRange > 0 ? 3 : d.armor == Armor::Heavy ? 0 : d.armor == Armor::Light ? 1 : 2;
        };
        std::stable_sort(rolling.begin(), rolling.end(), [&](EntityId a, EntityId b) { return rank(a) < rank(b); });
        std::vector<uint8_t> taken(places.size(), 0);
        for (EntityId id : rolling) {
            Unit& u = *mutableUnit(id);
            const MoveClass m = def(u).move;
            for (size_t i = 0; i < places.size(); ++i)
                if (!taken[i] && nav_.passable(m, places[i]) && map_.region(m, map_.index(places[i])) == map_.region(m, map_.index(u.pos)) && distance(places[i], u.order.goal) < 20) { taken[i] = 1; u.order.slot = places[i]; break; }
        }
    }
    for (EntityId id : ids) {
        Unit& u = *mutableUnit(id);
        u.hub = u.order.goal;
        u.post = u.order.slot;
        if (u.flight == Flight::None) march(p, u);
        else { u.duty = u.flight == Flight::Parked ? Duty::Wait : Duty::March; if (all.size() > 1 && u.flight == Flight::Parked) u.order = {OrderType::Idle, u.pos, u.pos, 0, 0}; }
    }
}

void World::updatePlans() {
    for (size_t i = 0; i < plans_.size();) {
        Plan& p = plans_[i];
        if ((tick_ + p.id * 7u) % kSecond != 0 || review(p)) { ++i; continue; }
        for (Unit& u : units_) if (u.plan == p.id) { u.plan = 0; u.duty = Duty::None; }
        plans_.erase(plans_.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

// False once there is nothing left to do or nobody left to do it.
bool World::review(Plan& p) {
    std::vector<Unit*> troops, wing;
    for (Unit& u : units_) if (u.alive && u.plan == p.id) (u.flight == Flight::None ? troops : wing).push_back(&u);
    if ((troops.empty() && wing.empty()) || players_[p.owner].defeated) return false;
    if (p.paused) return true;
    const Stage s = current(p);
    const bool last = p.now >= p.stages.size(), homeward = last && p.home;
    const bool passes = s.type == StageType::Recon && !s.clear;  // looks around and leaves the fighting to others

    // Who is in the way, and what has to be destroyed here.
    struct Foe { EntityId id; Vec2 pos; float strength; Armor armor; bool armed; int busy; };
    std::vector<Foe> threats, prey;
    const auto harmsUs = [&](const Weapon& w) {
        const auto hit = [&](const Unit* u) { return data_.harms(w, armorOf(*u)); };
        return w.armed() && (std::any_of(troops.begin(), troops.end(), hit) || std::any_of(wing.begin(), wing.end(), hit));
    };
    const auto near = [&](Vec2 at, float reach) {
        for (const Unit* u : troops) if (distance(u->pos, at) < reach) return true;
        for (const Unit* u : wing) if (u->aloft() && distance(u->pos, at) < reach) return true;
        return false;
    };
    const auto consider = [&](EntityId id, Vec2 at, const Weapon& w, float strength, Armor armor) {
        const bool here = s.clear && distance(at, s.pos) < kSweep;
        if (s.type == StageType::Defend && distance(at, s.pos) > kLeash) return;
        if (harmsUs(w) && near(at, std::max(kAlert, w.range + 2))) threats.push_back({id, at, strength, armor, true, 0});
        else if (here && !(armor == Armor::Jet || armor == Armor::Helicopter)) prey.push_back({id, at, strength, armor, false, 0});
    };
    if (!passes && !homeward) {
        for (const Unit& e : units_) if (e.alive && !allied(e.owner, p.owner) && sees(p.owner, e)) consider(e.id, e.pos, def(e).weapon, static_cast<float>(def(e).cost) * e.hp / def(e).hp, armorOf(e));
        for (const Building& b : buildings_) if (b.alive && !allied(b.owner, p.owner) && sees(p.owner, b)) consider(b.id, b.pos, def(b).weapon, static_cast<float>(std::max<Money>(def(b).cost, 400 * kCredit)) * b.hp / def(b).hp, Armor::Building);
    }
    // The target of an attack: where it is now, as far as it can be seen.
    const Unit* tu = unit(s.target);
    const Building* tb = building(s.target);
    const bool gone = s.target && !tu && !tb;
    const bool sighted = (tu && !allied(tu->owner, p.owner) && sees(p.owner, *tu)) || (tb && !allied(tb->owner, p.owner) && sees(p.owner, *tb));
    const Vec2 mark = sighted ? (tu ? tu->pos : tb->pos) : s.pos;
    const Armor plate = tu ? armorOf(*tu) : Armor::Building;
    if (sighted) {
        const float hp = tu ? tu->hp : tb->hp;
        if (hp != p.hurt) { p.hurt = hp; p.quiet = tick_; }
    }
    if (s.type == StageType::Attack && sighted && tu && !last && distance(mark, s.pos) > 6) {  // it drives away: after it
        p.stages[p.now].pos = mark;
        for (Unit* u : troops) {
            const MoveClass m = def(*u).move;
            const int cell = nav_.nearestPassable(m, rough(mark), map_.region(m, map_.index(u->pos)), 40);
            if (cell < 0) continue;
            u->hub = u->post = map_.centre(cell);
            if (u->duty != Duty::Fight) march(p, *u);
        }
        for (Unit* u : wing) u->hub = u->post = mark;
    }

    // ---- troops and ships
    float danger = 0;
    bool airborne = false;
    for (const Foe& t : threats) if (t.armor != Armor::Jet && t.armor != Armor::Helicopter) danger += t.strength; else airborne = true;
    const auto nearest = [&](const Unit& u, const std::vector<Foe>& list, bool any) {
        const Foe* best = nullptr;
        for (const Foe& t : list) {
            if (t.armor == Armor::Jet || t.armor == Armor::Helicopter) continue;  // nobody on the ground runs after aircraft
            if (!any && (!data_.harms(def(u).weapon, t.armor) || (t.armor == Armor::Ship || t.armor == Armor::Submarine) != def(u).floats())) continue;
            if (!best || distance(t.pos, u.pos) < distance(best->pos, u.pos)) best = &t;
        }
        return best;
    };
    struct Answer { Unit* u; const Foe* foe; float key; };
    std::vector<Answer> able;
    if (danger > 0)
        for (Unit* u : troops)
            if (const Foe* t = nearest(*u, threats, false)) {
                const UnitDef& d = def(*u);
                float key = distance(u->pos, t->pos) - (u->duty == Duty::Fight ? 3.0f : 0.0f);  // whoever has begun carries on
                if (d.weapon.minRange > 0) key += 8;
                if (u->hp < d.hp * 0.35f && d.armor != Armor::Infantry) key += 20;  // the badly hit stay behind
                able.push_back({u, t, key});
            }
    std::stable_sort(able.begin(), able.end(), [](const Answer& a, const Answer& b) { return a.key < b.key; });
    float force = 0;
    std::vector<const Unit*> sent;
    const auto engage = [&](Unit& u, Vec2 at) {
        const Vec2 goal = distance(u.pos, at) > 9 ? rough(at) : at;
        if (u.duty == Duty::Fight && u.order.type == OrderType::AttackMove && distance(u.order.goal, goal) < 2) return;
        u.duty = Duty::Fight;
        u.order = {OrderType::AttackMove, goal, goal, 0, 0};
        u.stall = 0;
        u.closest = 1e9f;
    };
    const auto halt = [&](Unit& u) {
        if (u.duty == Duty::Wait && u.order.type == OrderType::Idle) return;
        u.duty = Duty::Wait;
        u.order = {OrderType::Idle, u.pos, u.pos, 0, 0};
    };
    for (const Answer& a : able) {
        if (force >= danger * kAnswer) break;
        const UnitDef& d = def(*a.u);
        force += static_cast<float>(d.cost) * a.u->hp / d.hp;
        sent.push_back(a.u);
        if (d.weapon.minRange > 0 && distance(a.u->pos, a.foe->pos) < d.weapon.range * 0.9f) halt(*a.u);  // guns stay where they are and fire over the others
        else engage(*a.u, a.foe->pos);
    }
    // How far the group has come: whoever is well ahead waits for the others, in the first minute of a stage.
    float left = 0;
    int marching = 0;
    for (const Unit* u : troops) if (u->duty == Duty::March || u->duty == Duty::Wait) { left += distance(u->pos, u->post); ++marching; }
    left /= static_cast<float>(std::max(1, marching));
    const bool gathers = tick_ - p.since < 60 * kSecond && marching > 1 && left > 14;
    for (Unit* u : troops) {
        if (std::find(sent.begin(), sent.end(), u) != sent.end()) continue;
        const UnitDef& d = def(*u);
        if (u->duty == Duty::March && u->order.type == OrderType::Idle) u->duty = Duty::There;
        const bool close = distance(u->pos, mark) < std::max(15.0f, d.weapon.range + 1);
        if (s.type == StageType::Attack && !last && close && sighted && data_.harms(d.weapon, plate)) {
            if (u->order.type != OrderType::Attack || u->order.target != s.target) {
                u->duty = Duty::Fight;
                u->order = {OrderType::Attack, mark, mark, s.target, 0};
                u->target = s.target;
                u->stall = 0;
                u->closest = 1e9f;
            }
            continue;
        }
        if (distance(u->pos, s.pos) < kLeash + 4)
            if (const Foe* t = nearest(*u, prey, false)) { engage(*u, t->pos); continue; }
        // What cannot fight this enemy keeps its distance until the others are done with him.
        const bool helpless = !d.weapon.armed() || !data_.harmsGround(d.weapon);
        if (const Foe* t = helpless && danger > 0 && !homeward ? nearest(*u, threats, true) : nullptr; t && distance(t->pos, u->pos) < 13) { halt(*u); continue; }
        if (u->duty == Duty::There) { if (distance(u->pos, u->post) > 5 && u->order.type == OrderType::Idle && u->stall < 1) march(p, *u); continue; }
        const float mine = distance(u->pos, u->post);
        if (gathers && mine < left - (u->duty == Duty::Wait ? 5 : 9)) { halt(*u); continue; }
        if (u->duty != Duty::March) march(p, *u);
    }

    // ---- aircraft: over the troops, or on their own if there are none
    Vec2 middle{};
    for (const Unit* u : troops) middle = middle + u->pos * (1 / static_cast<float>(troops.size()));
    if (!passes && !homeward)
        for (Unit* u : wing) {
            if (u->flight == Flight::Parked ? !ready(*u) : u->order.type == OrderType::Retreat || (def(*u).ammo && u->ammo < 1)) { u->duty = u->flight == Flight::Parked ? Duty::Wait : Duty::March; continue; }
            const Weapon& w = def(*u).weapon;
            if (u->order.type == OrderType::Attack && (unit(u->order.target) || building(u->order.target))) { u->duty = Duty::Fight; continue; }
            Foe* best = nullptr;
            float score = 0;
            const auto weigh = [&](std::vector<Foe>& list, float weight) {
                for (Foe& t : list) {
                    const float v = weight * data_.effect(w.warhead, t.armor) * std::sqrt(t.strength) / ((20 + distance(t.pos, u->pos)) * static_cast<float>(1 + t.busy));
                    if (v > score) { score = v; best = &t; }
                }
            };
            weigh(threats, 2);
            weigh(prey, 1);
            const bool onTarget = s.type == StageType::Attack && !last && s.target && !gone && data_.harms(w, plate) && (troops.empty() || sighted);
            if (onTarget || best) {
                const EntityId id = onTarget ? s.target : best->id;
                const Vec2 at = onTarget ? mark : best->pos;
                if (!onTarget) ++best->busy;
                u->duty = Duty::Fight;
                u->order = {OrderType::Attack, at, at, id, 0};
                u->away = false;
            } else if (troops.empty()) {
                if (last) { if (u->flight == Flight::Parked) u->duty = Duty::There; continue; }
                const bool here = u->aloft() && distance(u->pos, u->post) < 6;
                if (here) u->duty = Duty::There;
                else if (u->order.type == OrderType::Idle && distance(u->pos, u->post) > 9) { u->duty = Duty::March; u->order = {w.warhead == Warhead::Bomb ? OrderType::Move : OrderType::AttackMove, u->hub, u->post, 0, 0}; }
            } else if (last) {
                if (u->flight == Flight::Air) { if (takePad(*u)) u->order = {OrderType::Retreat, u->pos, u->pos, 0, 0}; }
                else u->duty = Duty::Wait;
            } else if (u->flight == Flight::Parked) {
                if (distance(u->pos, middle) < 45 && p.met == 0) { u->duty = Duty::March; u->order = {OrderType::Move, middle, middle, 0, 0}; }
                else u->duty = Duty::Wait;
            } else if (u->flight == Flight::Air) {  // circles over them
                u->duty = Duty::March;
                u->order = {OrderType::Idle, middle, middle, 0, 0};
            }
        }
    else if (!homeward)
        for (Unit* u : wing) {
            if (u->flight == Flight::Parked ? !ready(*u) : u->order.type == OrderType::Retreat) continue;
            if (u->aloft() && distance(u->pos, u->post) < 6) u->duty = Duty::There;
            else if (u->order.type == OrderType::Idle) { u->duty = Duty::March; u->order = {OrderType::Move, u->hub, u->post, 0, 0}; }
        }

    // ---- is this stage done?
    int count = 0, there = 0;
    if (!troops.empty()) {
        for (const Unit* u : troops) { ++count; there += u->duty == Duty::There || (s.type == StageType::Attack && distance(u->pos, mark) < 12 + def(*u).weapon.range * 0.5f); }
    } else {
        for (const Unit* u : wing)
            if (homeward) { ++count; there += u->flight == Flight::Parked || !u->base; }
            else if (u->aloft() && u->order.type != OrderType::Retreat) { ++count; there += u->duty == Duty::There || (s.type == StageType::Attack && distance(u->pos, mark) < 9); }
    }
    if (!p.there && count && there * 2 >= count) p.there = tick_;
    if (!p.met && count && (there * 5 >= count * 4 || (p.there && tick_ - p.there > 25 * kSecond))) p.met = tick_;
    if (danger > 0 || airborne || !prey.empty()) p.quiet = tick_;
    if (last && !homeward) return true;  // holds the place until told otherwise
    if (homeward) {
        if (!p.met && tick_ - p.since > 12 * 60 * kSecond) {
            emit({EventType::StageLost, s.pos, {}, p.owner, p.now, p.id});
            return false;
        }
        if (!p.met) return true;
        emit({EventType::PlanDone, s.pos, {}, p.owner, static_cast<uint8_t>(p.stages.size()), p.id});
        return false;
    }
    const uint32_t calm = p.met ? tick_ - std::max(p.quiet, p.met) : 0;
    bool done = false, lost = false;
    if (s.target) {
        done = gone || (tu && allied(tu->owner, p.owner)) || (tb && allied(tb->owner, p.owner));
        lost = !done && p.met && calm > (sighted ? 45 : 20) * kSecond;  // it got away, or nobody here can reach it
    } else if (p.met) {
        const uint32_t hold = std::max<uint32_t>(s.hold * 10u, s.type == StageType::Recon ? 5 : 0) * kSecond;
        done = tick_ - p.met >= hold && (!s.clear || calm >= 3 * kSecond);
    }
    if (done && s.support) {
        int nearby = 0;
        for (const Unit& ally : units_) {
            if (!ally.alive || ally.plan == p.id || !allied(ally.owner, p.owner) || !def(ally).weapon.armed() ||
                (def(ally).flies() && !ally.aloft()) || distance(ally.pos, s.pos) > 6) continue;
            if (++nearby == s.support) break;
        }
        done = nearby >= s.support;
    }
    // Bound even a permanently contested area or a badly split force.
    if (!done && tick_ - p.since >= (s.timeout ? s.timeout : 12u) * 60 * kSecond) lost = true;
    if (!done && !lost) return true;
    emit({lost ? EventType::StageLost : EventType::StageDone, s.pos, {}, p.owner, p.now, p.id});
    ++p.now;
    if (p.now >= p.stages.size() && !p.home) emit({EventType::PlanDone, s.pos, {}, p.owner, static_cast<uint8_t>(p.stages.size()), p.id});
    beginStage(p);
    return true;
}

}  // namespace gc
