// Ships: harbours, landing troops, and finding submarines.
#include <algorithm>
#include "gc/World.h"

namespace gc {

int World::headcount(PlayerId p) const {
    int n = 0;
    for (const Unit& u : units_) if (u.alive && u.owner == p) n += 1 + static_cast<int>(u.riders.size());
    return n;
}

int World::room(const Unit& ship) const {
    int left = def(ship).hold;
    for (const Rider& r : ship.riders) left -= data_[r.type].berth();
    return left;
}

Vec2 World::harbour(const Building& yard) const {
    const BuildingDef& d = def(yard);
    const Vec2 out = yard.pos + direction(map_.seaward(yard.cx, yard.cy, d.w, d.h)) * (static_cast<float>(d.w) * 0.5f + 1.2f);
    const int cell = nav_.nearestPassable(MoveClass::Ship, out, map_.seaAt(yard.cx, yard.cy, d.w, d.h), 8);
    return cell < 0 ? yard.pos : map_.centre(cell);
}

// Sends a ship to the nearest yard on its own sea.
bool World::dock(Unit& u) {
    const int sea = map_.region(MoveClass::Ship, map_.index(u.pos));
    const Building* best = nullptr;
    for (const Building& b : buildings_)
        if (b.alive && b.owner == u.owner && b.done() && def(b).coast && map_.seaAt(b.cx, b.cy, def(b).w, def(b).h) == sea &&
            (!best || distance(b.pos, u.pos) < distance(best->pos, u.pos))) best = &b;
    if (best) orderGroup(u.owner, {u.id}, OrderType::Retreat, harbour(*best), 0);
    return best != nullptr;
}

// The water cell nearest to a point from which a ramp reaches that stretch of land, or -1.
int World::beach(Vec2 near, int sea, MoveClass m, int land, int radius, const std::vector<Vec2>& taken) const {
    int best = -1;
    float bestD = 1e9f;
    const int px = static_cast<int>(near.x), py = static_cast<int>(near.y);
    for (int y = std::max(1, py - radius); y <= std::min(map_.h - 2, py + radius); ++y)
        for (int x = std::max(1, px - radius); x <= std::min(map_.w - 2, px + radius); ++x) {
            const int cell = map_.index(x, y);
            if (!nav_.cost(MoveClass::Ship, cell) || map_.region(MoveClass::Ship, cell) != sea) continue;
            const float d = distance(map_.centre(cell), near);
            if (d >= bestD || d > static_cast<float>(radius)) continue;
            bool dry = false;
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i) {
                    const int k = map_.index(x + i, y + j);
                    dry = dry || (nav_.cost(m, k) && map_.region(m, k) == land);
                }
            if (!dry || std::any_of(taken.begin(), taken.end(), [&](Vec2 t) { return distance(t, map_.centre(cell)) < 2.2f; })) continue;
            best = cell;
            bestD = d;
        }
    return best;
}

// The ship sails to the shore nearest to the troops, unless it already lies at one they can reach.
Result World::board(std::vector<EntityId> ids, EntityId shipId) {
    Unit& ship = *mutableUnit(shipId);
    const int sea = map_.region(MoveClass::Ship, map_.index(ship.pos));
    int left = room(ship);
    bool awaited = false;
    for (const Unit& u : units_)
        if (u.alive && u.order.type == OrderType::Board && u.order.target == shipId && std::find(ids.begin(), ids.end(), u.id) == ids.end()) { left -= def(u).berth(); awaited = true; }
    std::stable_sort(ids.begin(), ids.end(), [&](EntityId a, EntityId b) { return distance(unit(a)->pos, ship.pos) < distance(unit(b)->pos, ship.pos); });
    std::erase_if(ids, [&](EntityId id) {
        const int need = def(*unit(id)).berth();
        if (need > left) return true;
        left -= need;
        return false;
    });
    if (ids.empty()) return Result::NoRoom;

    MoveClass m = MoveClass::Foot;  // the shore has to suit the least able of them
    Vec2 middle{};
    for (EntityId id : ids) {
        const Unit& u = *unit(id);
        if (def(u).move == MoveClass::Wheeled || m == MoveClass::Foot) m = def(u).move;
        middle = middle + u.pos * (1 / static_cast<float>(ids.size()));
    }
    const int start = nav_.nearestPassable(m, middle, 0, 6), land = start < 0 ? 0 : map_.region(m, start);
    const Vec2 lies = awaited && ship.order.type == OrderType::Move ? ship.order.slot : ship.pos;
    int meet = def(ship).flies() ? start : land ? beach(lies, sea, m, land, 2, {}) : -1;
    if (meet < 0 && land) meet = beach(middle, sea, m, land, 45, {});
    if (meet < 0 && land) meet = beach(lies, sea, m, land, 45, {});  // troops far inland come to the ship
    if (meet < 0) return Result::Unreachable;
    const Vec2 at = map_.centre(meet);
    if (distance(lies, at) > 1.5f) {
        ship.order = {OrderType::Move, at, at, 0, 0};
        ship.stall = 0;
        ship.closest = 1e9f;
    }
    bool any = false;
    for (EntityId id : ids) {
        Unit& u = *mutableUnit(id);
        const MoveClass mine = def(u).move;
        const int door = nav_.nearestPassable(mine, at, map_.region(mine, map_.index(u.pos)), 3);
        if (door < 0) continue;
        u.order = {OrderType::Board, map_.centre(door), map_.centre(door), shipId, 0};
        u.target = 0;
        u.stall = 0;
        u.closest = 1e9f;
        any = true;
    }
    return any ? Result::Ok : Result::Unreachable;
}

Result World::land(const std::vector<EntityId>& ships, Vec2 pos) {
    std::vector<Vec2> taken;
    for (EntityId id : ships) {
        Unit& u = *mutableUnit(id);
        MoveClass m = MoveClass::Foot;
        for (const Rider& r : u.riders) if (data_[r.type].move == MoveClass::Wheeled || m == MoveClass::Foot) m = data_[r.type].move;
        const int dry = nav_.nearestPassable(m, pos, 0, 6);
        if (dry < 0) continue;
        const int cell = def(u).flies() ? dry : beach(map_.centre(dry), map_.region(MoveClass::Ship, map_.index(u.pos)), m, map_.region(m, dry), 45, taken);
        if (cell < 0) continue;
        const Vec2 at = map_.centre(cell);
        u.order = {OrderType::Land, at, at, 0, 0, map_.centre(dry)};
        u.target = 0;
        u.stall = 0;
        u.closest = 1e9f;
        taken.push_back(at);
    }
    return taken.empty() ? Result::Unreachable : Result::Ok;
}

// Moves troops over the ramps. Runs after the units have moved, because landing adds to their list.
void World::updateTransports() {
    for (size_t i = 0; i < units_.size(); ++i) {
        if (!units_[i].alive) continue;
        if (units_[i].order.type == OrderType::Board) {
            Unit& u = units_[i];
            Unit* ship = mutableUnit(u.order.target);
            if (!ship || (def(*ship).flies() && ship->flight != Flight::Air && ship->flight != Flight::Parked) || ship->moving || ship->cooldown > 0 || distance(u.pos, ship->pos) > kBoardRange || room(*ship) < def(u).berth()) continue;
            ship->riders.push_back({u.type, u.hp, u.level});
            ship->cooldown = kBoardSeconds;
            emit({EventType::Embarked, u.pos, ship->pos, u.owner, static_cast<uint8_t>(u.type), ship->id});
            u.alive = false;
        } else if (units_[i].order.type == OrderType::Land) {
            Unit& s = units_[i];
            const float left = distance(s.pos, s.order.slot);  // a ship that is still turning towards its goal does not move either
            if (s.moving || s.cooldown > 0 || (def(s).flies() ? (s.flight != Flight::Air || left > 0.5f) : (left > 4 || (left > 0.2f && s.stall < 1.5f)))) continue;
            if (s.riders.empty()) { s.order.type = OrderType::Idle; continue; }
            const PlayerId owner = s.owner;
            const Vec2 from = s.pos, shore = s.order.shore;
            const Rider r = s.riders.back();
            const MoveClass m = data_[r.type].move;
            const int goal = nav_.nearestPassable(m, shore, 0, 6), region = goal < 0 ? 0 : map_.region(m, goal);
            const int cell = nav_.nearestPassable(m, from, region, 3);
            const EntityId id = cell < 0 ? 0 : spawnUnit(owner, r.type, map_.centre(cell), r.level);
            if (!id) { units_[i].order.type = OrderType::Idle; continue; }  // pushed away from the shore: they stay on board
            units_[i].riders.pop_back();
            units_[i].cooldown = kBoardSeconds;
            mutableUnit(id)->hp = r.hp;
            orderGroup(owner, {id}, OrderType::AttackMove, shore, 0);
            emit({EventType::Landed, map_.centre(cell), from, owner, static_cast<uint8_t>(r.type), id});
        }
    }
}

void World::updateSonar() {
    const auto tell = [&](Unit& s, PlayerId finder) { for (size_t p = 0; p < players_.size(); ++p) if (allied(finder, static_cast<PlayerId>(p))) s.spotted |= 1u << p; };
    for (Unit& s : units_) {
        if (!s.alive || !def(s).dives()) continue;
        s.spotted = 0;
        for (const Unit& u : units_)
            if (u.alive && !allied(u.owner, s.owner) && def(u).sonar > 0 && (!def(u).flies() || u.aloft()) && distance(u.pos, s.pos) <= def(u).sonar) tell(s, u.owner);
        for (const Building& b : buildings_)
            if (b.alive && !allied(b.owner, s.owner) && b.done() && def(b).sonar > 0 && !players_[b.owner].lowPower() && distanceTo(b, s.pos) <= def(b).sonar) tell(s, b.owner);
    }
}

}  // namespace gc
