// Aircraft: parking, taxiing, take-off, missions, landing, refuelling. They fly straight over terrain,
// roads and buildings, but never over protected cities or beyond the borders of the map.
#include <algorithm>
#include "gc/World.h"

namespace gc {
namespace {
constexpr float kTaxiSpeed = 1.5f, kTouchdownSpeed = 4.2f, kGlide = 9;  // glide: length of the final approach
constexpr float kDefaultHigh = 0.35f;
float approach(float v, float goal, float step) { return v + std::clamp(goal - v, -step, step); }
}  // namespace

int World::freePads(const Building& b) const {
    int n = def(b).pads;
    for (const Unit& u : units_) n -= u.alive && u.base == b.id;
    return n - static_cast<int>(b.queue.size());
}

// A row below the taxiway, west to east.
Vec2 World::padPos(const Building& b, int pad) const {
    const int n = std::max(1, def(b).pads);
    return b.pos + Vec2{(static_cast<float>(pad) - static_cast<float>(n - 1) * 0.5f) * 4.8f / static_cast<float>(n), kPadRow};
}

bool World::ready(const Unit& u) const {
    const UnitDef& d = def(u);
    return u.fuel >= d.fuel * 0.6f && u.ammo >= std::ceil(static_cast<float>(d.ammo) * 0.5f);
}

// Keeps the place the aircraft has, or finds the nearest base with a free one.
bool World::takePad(Unit& u) {
    if (const Building* b = building(u.base); b && b->owner == u.owner && b->done()) return true;
    u.base = 0;
    const Building* best = nullptr;
    for (const Building& b : buildings_)
        if (b.alive && b.owner == u.owner && b.done() && def(b).pads && freePads(b) > 0 && (!best || distance(b.pos, u.pos) < distance(best->pos, u.pos))) best = &b;
    if (!best) return false;
    for (int i = 0; i < def(*best).pads; ++i) {
        const bool taken = std::any_of(units_.begin(), units_.end(), [&](const Unit& o) { return o.alive && o.base == best->id && o.pad == i; });
        if (taken) continue;
        u.base = best->id;
        u.pad = static_cast<uint8_t>(i);
        return true;
    }
    return false;
}

void World::crash(Unit& u) {
    u.alive = false;
    ++players_[u.owner].stats.unitsLost;
    emit({EventType::UnitDied, u.pos, {}, u.owner, static_cast<uint8_t>(u.type), u.id, def(u).radius, Warhead::Bullet, u.alt});
}

// Turns towards the point and moves on. Close to the edge of what may be flown over it slides along it.
void World::steer(Unit& u, Vec2 at, float topSpeed, float turnRate) {
    u.speed = approach(u.speed, topSpeed, 5 * kDt);
    const float want = std::atan2(at.y - u.pos.y, at.x - u.pos.x);
    const auto open = [&](Vec2 q) { return nav_.passable(MoveClass::Air, q); };
    const bool inside = open(u.pos);
    const float turn = (inside && !open(u.pos + direction(u.heading) * (u.speed * 0.35f)) ? 3 : 1) * turnRate * kDt;
    u.heading = wrapAngle(u.heading + std::clamp(wrapAngle(want - u.heading), -turn, turn));
    const Vec2 p = u.pos + direction(u.heading) * (u.speed * kDt);
    const auto ok = [&](Vec2 q) { return map_.inside(q) && (!inside || open(q)); };
    if (ok(p)) u.pos = p;
    else if (ok({p.x, u.pos.y})) u.pos.x = p.x;
    else if (ok({u.pos.x, p.y})) u.pos.y = p.y;
    u.moving = u.speed > 0.05f;
}

// Straight to the goal, or around protected cities when one lies in the way. Helicopters stop `hold` cells short.
void World::flyTo(Unit& u, Vec2 goal, float hold) {
    const UnitDef& d = def(u);
    Vec2 at = goal;
    if (!nav_.lineClear(MoveClass::Air, u.pos, goal, 255)) {
        const int here = map_.index(u.pos);
        // From afar a rough goal is good enough, so that a whole group shares one search.
        const Vec2 rough = distance(u.pos, goal) > 24 ? Vec2{std::floor(goal.x / 12) * 12 + 6, std::floor(goal.y / 12) * 12 + 6} : goal;
        const int g = nav_.nearestPassable(MoveClass::Air, rough, map_.region(MoveClass::Air, here), 40);
        if (g >= 0 && nav_.cost(MoveClass::Air, here)) {
            FlowField& field = paths_.get(MoveClass::Air, g);
            if (field.reach(here)) {
                int cell = here;
                for (int i = 0; i < 30; ++i) {
                    const int n = field.next(cell);
                    if (n == cell || (i > 0 && !nav_.lineClear(MoveClass::Air, u.pos, map_.centre(n), 255))) break;
                    cell = n;
                }
                at = map_.centre(cell);
            }
        }
    }
    if (!d.hovers()) { steer(u, at, d.speed, d.turnRate); return; }
    const float left = distance(u.pos, at) - (at.x == goal.x && at.y == goal.y ? hold : 0);
    const float off = std::fabs(wrapAngle(std::atan2(at.y - u.pos.y, at.x - u.pos.x) - u.heading));
    if (left <= 0.05f) { u.speed = approach(u.speed, 0, 6 * kDt); return; }
    steer(u, at, d.speed * std::clamp(left / 2.2f, 0.12f, 1.0f) * std::clamp(1.4f - off, 0.1f, 1.0f), d.turnRate);
}

// Jets circle, helicopters hover.
void World::loiter(Unit& u, Vec2 centre) {
    const UnitDef& d = def(u);
    if (d.hovers()) { flyTo(u, centre, 0); return; }
    const float ring = std::max(2.4f, d.speed / d.turnRate * 1.35f), away = distance(u.pos, centre);
    if (away > ring * 1.6f) { flyTo(u, centre, 0); return; }
    const float a = std::atan2(u.pos.y - centre.y, u.pos.x - centre.x) + 0.75f;
    steer(u, centre + direction(a) * ring, d.speed * 0.8f, d.turnRate);
}

void World::attackRun(Unit& u, const Aim& a) {
    const UnitDef& d = def(u);
    const Weapon& w = d.weapon;
    const Vec2 to = a.pos - u.pos;
    const float left = length(to), off = std::fabs(wrapAngle(std::atan2(to.y, to.x) - u.heading));
    const bool inRange = canHit(u.pos, std::max(kDefaultHigh, u.alt), w, a);
    if (d.hovers()) {
        if (inRange && a.gap < w.range * 0.85f) {
            u.speed = approach(u.speed, 0, 6 * kDt);
            const float turn = d.turnRate * kDt;
            u.heading = wrapAngle(u.heading + std::clamp(wrapAngle(std::atan2(to.y, to.x) - u.heading), -turn, turn));
        } else flyTo(u, a.pos, 0.5f);
    } else {
        // A target inside the turning circle can never be reached by turning: fly on first, then come round.
        const float circle = d.speed / d.turnRate;
        if (u.away) u.away = left < 2.4f * circle + 1;
        else u.away = left < 1.9f * circle && off > 0.7f;
        if (u.away) flyTo(u, u.pos + direction(u.heading) * 5, 0);
        else flyTo(u, a.pos, 0);
    }
    const float cone = d.hovers() ? 0.15f : a.high > 1 ? 0.6f : 0.35f;  // seekers look to the side, bombs do not
    if (!inRange || off > cone || u.cooldown > 0 || u.ammo < 1) return;
    u.cooldown = w.reload;
    u.ammo -= 1;
    fire(u.id, u.owner, u.pos, u.alt, w, u.target, a);
}

void World::flyMission(Unit& u) {
    const UnitDef& d = def(u);
    const Weapon& w = d.weapon;
    const float cruise = d.hovers() ? kHoverHeight : kJetHeight;
    u.alt = approach(u.alt, cruise, 1.8f * kDt);
    if (d.hovers() && u.alt < 1.1f) { u.speed = 0; return; }  // clear of the buildings first

    const Building* base = building(u.base);
    if (u.order.type != OrderType::Retreat && (tick_ + (u.id & 0xFF)) % 5 == 0) {
        const bool based = base || takePad(u);
        base = building(u.base);
        const float home = base ? distance(u.pos, base->pos) / d.speed * 1.25f + 9 : 0;
        if (based && ((d.ammo && u.ammo < 1) || u.fuel < home)) u.order = {OrderType::Retreat, u.pos, u.pos, 0, 0};
    }

    Aim a{};
    bool hasTarget = aimAt(u.target, u.owner, u.pos, a) && data_.harms(w, a.armor);
    if (!hasTarget) u.target = 0;
    const float eye = std::max(kDefaultHigh, u.alt);
    const auto hunt = [&](float extra) {
        if (hasTarget || u.ammo < 1 || (tick_ + (u.id & 0xFF)) % 6 != 0) return;
        u.target = acquire(u.owner, u.pos, w, extra, eye);
        hasTarget = aimAt(u.target, u.owner, u.pos, a);
    };
    switch (u.order.type) {
    case OrderType::Haul:
    case OrderType::Board:
    case OrderType::Land:
        u.target = 0;
        flyTo(u, u.order.slot, 0);
        break;
    case OrderType::Idle:
        if (d.hold) { u.target = 0; loiter(u, u.order.slot); break; }
        // Fighters guard the sky around the place, helicopters what comes near. Bombs fall only on order.
        if (data_.harmsAir(w)) hunt(8);
        else if (d.hovers()) hunt(1.5f);
        if (hasTarget && distance(a.pos, u.order.goal) < 26) attackRun(u, a);
        else { u.target = 0; loiter(u, u.order.slot); }
        break;
    case OrderType::Move:
        u.target = 0;
        flyTo(u, u.order.slot, 0);
        if (distance(u.pos, u.order.slot) < (d.hovers() ? 0.4f : 2.5f)) u.order.type = OrderType::Idle;
        break;
    case OrderType::AttackMove:
        hunt(data_.harmsAir(w) ? 8.0f : 4.0f);
        if (hasTarget) { attackRun(u, a); break; }
        flyTo(u, u.order.slot, 0);
        if (distance(u.pos, u.order.slot) < (d.hovers() ? 0.4f : 2.5f)) u.order.type = OrderType::Idle;
        break;
    case OrderType::Attack: {
        const EntityId id = u.order.target;
        const bool exists = isBuildingId(id) ? building(id) != nullptr : unit(id) != nullptr;
        u.target = exists ? id : 0;
        if (aimAt(u.target, u.owner, u.pos, a) && data_.harms(w, a.armor)) {
            u.order.goal = u.order.slot = a.pos;
            if (u.ammo >= 1) { attackRun(u, a); break; }
        } else if (exists && u.ammo >= 1 && distance(u.pos, u.order.goal) > 3) {  // out of sight: look where it was last seen
            u.target = 0;
            flyTo(u, u.order.goal, 0);
            break;
        }
        u.target = 0;
        if (takePad(u)) u.order = {OrderType::Retreat, u.pos, u.pos, 0, 0};
        else u.order = {OrderType::Idle, u.pos, u.pos, 0, 0};
        break;
    }
    case OrderType::Retreat: {
        u.target = 0;
        if (!takePad(u)) {  // nowhere to land: wait over headquarters for as long as the fuel lasts
            Vec2 goal = u.pos;
            for (const Building& b : buildings_)
                if (b.alive && b.owner == u.owner && b.type == BuildingType::Hq) goal = b.pos;
            u.order = {OrderType::Move, goal, goal, 0, 0};
            break;
        }
        base = building(u.base);
        if (d.hovers()) {
            const Vec2 pad = padPos(*base, u.pad);
            flyTo(u, pad, 0);
            if (distance(u.pos, pad) < 0.12f) u.flight = Flight::Landing;
            break;
        }
        if (distance(u.pos, base->pos) > 13) u.side = u.pos.x < base->pos.x ? 1 : -1;  // lands in the direction it comes from
        Vec2 gate = base->pos + Vec2{-static_cast<float>(u.side) * (kRunway + kGlide), kRunwayRow};
        gate.x = std::clamp(gate.x, 1.0f, static_cast<float>(map_.w) - 1.5f);
        flyTo(u, gate, 0);
        if (distance(u.pos, gate) < 2.6f) u.flight = Flight::Landing;
        break;
    }
    }
}

// Rolls over the base. Buildings and other aircraft are no obstacle: the taxiways belong to the base.
bool World::taxi(Unit& u, Vec2 to) {
    const Vec2 way = to - u.pos;
    const float left = length(way);
    if (left < 0.04f) { u.pos = to; return true; }
    const float off = wrapAngle(std::atan2(way.y, way.x) - u.heading), turn = 3.4f * kDt;
    u.heading = wrapAngle(u.heading + std::clamp(off, -turn, turn));
    const float face = std::max(0.0f, std::cos(off));
    u.speed = kTaxiSpeed * face * face * face;
    u.pos = u.pos + way * (std::min(u.speed * kDt, left) / left);
    u.moving = u.speed > 0.05f;
    return false;
}

void World::updateAircraft(Unit& u) {
    const UnitDef& d = def(u);
    u.moving = false;
    u.cooldown = std::max(0.0f, u.cooldown - kDt * (u.supplied ? 1.0f : 0.7f));
    u.turret = u.heading;
    const Building* base = building(u.base);
    if (!base) {
        u.base = 0;
        // The base under it is gone: whoever survived takes off where it stands.
        if (u.flight != Flight::Air) {
            u.flight = Flight::Air;
            u.speed = std::max(u.speed, d.hovers() ? 0.0f : 3.0f);
            if (u.order.type == OrderType::Retreat) u.order = {OrderType::Idle, u.pos, u.pos, 0, 0};
        }
    }
    if (u.flight != Flight::Parked) {
        u.fuel -= kDt;
        if (u.fuel <= 0) { u.fuel = 0; if (u.aloft()) { crash(u); return; } }
    }
    const float s = static_cast<float>(u.side);
    const auto spot = [&](float x, float row) { return base->pos + Vec2{x, row}; };

    switch (u.flight) {
    case Flight::None: break;
    case Flight::Parked: {
        const Player& p = players_[u.owner];
        u.alt = u.speed = 0;
        u.target = 0;
        const Building* home = building(u.base);
        const float part = kDt / kServiceSeconds * (home ? def(*home).work : 1) * p.powerFactor() * (u.supplied ? 1.0f : 0.5f);
        u.fuel = std::min(d.fuel, u.fuel + d.fuel * part);
        u.ammo = std::min(static_cast<float>(d.ammo), u.ammo + static_cast<float>(d.ammo) * part);
        const float turn = 2 * kDt;  // nose towards the taxiway
        u.heading = wrapAngle(u.heading + std::clamp(wrapAngle(-kPi / 2 - u.heading), -turn, turn));
        if (u.order.type == OrderType::Retreat || u.order.type == OrderType::Haul) u.order = {OrderType::Idle, u.pos, u.pos, 0, 0};
        if (!ready(u) || p.defeated) break;
        if (u.order.type == OrderType::Idle) {
            if (!data_.harmsAir(d.weapon) || (tick_ + (u.id & 0xFF)) % 10 != 0) break;
            const Unit* raider = nullptr;
            for (const Unit& o : units_)
                if (o.alive && !allied(o.owner, u.owner) && o.aloft() && distance(o.pos, base->pos) < kScrambleRange && sees(u.owner, o) && (!raider || distance(o.pos, base->pos) < distance(raider->pos, base->pos))) raider = &o;
            if (!raider) break;
            u.order = {OrderType::Attack, raider->pos, raider->pos, raider->id, 0};
        }
        u.leg = 0;
        u.away = false;
        u.side = u.order.goal.x >= base->pos.x ? 1 : -1;
        u.flight = d.hovers() ? Flight::Air : Flight::TaxiOut;
        break;
    }
    case Flight::TaxiOut: {
        if (u.leg < 2 && (u.order.type == OrderType::Idle || u.order.type == OrderType::Retreat)) { u.flight = Flight::TaxiIn; u.leg = 1; break; }  // called back
        const Vec2 legs[3] = {{padPos(*base, u.pad).x, base->pos.y + kTaxiRow}, spot(-s * kRunway, kTaxiRow), spot(-s * kRunway, kRunwayRow)};
        if (!taxi(u, legs[u.leg])) break;
        if (++u.leg == 3) { u.flight = Flight::TakeOff; u.leg = 0; u.speed = 0; }
        break;
    }
    case Flight::TakeOff: {
        const float along = s > 0 ? 0 : kPi, off = wrapAngle(along - u.heading), turn = 3.4f * kDt;
        u.heading = wrapAngle(u.heading + std::clamp(off, -turn, turn));
        if (std::fabs(off) > 0.15f) break;
        u.speed += 3.2f * kDt;
        u.pos = u.pos + direction(u.heading) * (u.speed * kDt);
        u.moving = true;
        if (u.speed > 5) u.alt += u.speed * 0.3f * kDt;
        if (u.alt > 0.7f) u.flight = Flight::Air;
        break;
    }
    case Flight::Air: flyMission(u); break;
    case Flight::Landing: {
        if (u.order.type != OrderType::Retreat) { u.flight = Flight::Air; break; }  // a new order: go around
        if (d.hovers()) {
            const Vec2 way = padPos(*base, u.pad) - u.pos;
            u.pos = u.pos + way * std::min(1.0f, 4 * kDt);
            u.speed = 0;
            u.alt -= 0.9f * kDt;
            if (u.alt <= 0) { u.alt = 0; u.pos = padPos(*base, u.pad); u.flight = Flight::Parked; }
            break;
        }
        const Vec2 touch = spot(-s * kRunway * 0.9f, kRunwayRow);
        const float left = (touch.x - u.pos.x) * s;
        const Vec2 ahead{u.pos.x + s * 2.2f, touch.y};
        u.speed = std::max(kTouchdownSpeed, u.speed - 4 * kDt);
        const float turn = 3 * kDt;
        u.heading = wrapAngle(u.heading + std::clamp(wrapAngle(std::atan2(ahead.y - u.pos.y, ahead.x - u.pos.x) - u.heading), -turn, turn));
        const Vec2 next = u.pos + direction(u.heading) * (u.speed * kDt);
        if (map_.inside(next)) u.pos = next;
        u.moving = true;
        u.alt = std::min(u.alt, std::max(0.0f, approach(u.alt, kJetHeight * std::clamp(left / kGlide, 0.0f, 1.0f), 3 * kDt)));
        if (left > 0) break;
        if (u.alt > 0.8f || std::fabs(u.pos.y - touch.y) > 0.6f) { u.flight = Flight::Air; break; }  // too high or beside the runway: once more
        u.alt = 0;
        u.flight = Flight::Rollout;
        break;
    }
    case Flight::Rollout: {
        const float along = s > 0 ? 0 : kPi, turn = 2 * kDt;
        u.heading = wrapAngle(u.heading + std::clamp(wrapAngle(along - u.heading), -turn, turn));
        u.speed = std::max(1.4f, u.speed - 2.4f * kDt);
        u.pos.x += s * u.speed * kDt;
        u.pos.y += (base->pos.y + kRunwayRow - u.pos.y) * std::min(1.0f, 3 * kDt);
        u.moving = true;
        if ((base->pos.x + s * kRunway - u.pos.x) * s <= 0) { u.flight = Flight::TaxiIn; u.leg = 0; }
        break;
    }
    case Flight::TaxiIn: {
        const Vec2 pad = padPos(*base, u.pad);
        const Vec2 legs[3] = {spot(s * kRunway, kTaxiRow), {pad.x, base->pos.y + kTaxiRow}, pad};
        if (!taxi(u, legs[u.leg])) break;
        if (++u.leg == 3) { u.flight = Flight::Parked; u.leg = 0; }
        break;
    }
    }
}

}  // namespace gc
