#include "gc/Path.h"
#include <algorithm>

namespace gc {
namespace {
constexpr uint32_t kUnreached = 0xFFFFFFFFu;
struct Step { int dx, dy; uint32_t scale; };
constexpr Step kSteps[8] = {{1, 0, 5}, {-1, 0, 5}, {0, 1, 5}, {0, -1, 5}, {1, 1, 7}, {1, -1, 7}, {-1, 1, 7}, {-1, -1, 7}};
}  // namespace

NavGrid::NavGrid(const Map& map) : map_(&map), blocked_(map.cells.size(), 0) {
    for (size_t c = 0; c < cost_.size(); ++c) {
        cost_[c].resize(map.cells.size());
        for (size_t i = 0; i < map.cells.size(); ++i) cost_[c][i] = map.moveCost(static_cast<MoveClass>(c), static_cast<int>(i));
    }
}

void NavGrid::block(int x, int y, int w, int h, bool on) {
    for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; ++i) {
            if (!map_->inside(i, j)) continue;
            const int cell = map_->index(i, j);
            blocked_[cell] = on ? 1 : 0;
            for (size_t c = 0; c < cost_.size(); ++c)  // aircraft pass over buildings
                if (static_cast<MoveClass>(c) != MoveClass::Air) cost_[c][static_cast<size_t>(cell)] = on ? 0 : map_->moveCost(static_cast<MoveClass>(c), cell);
        }
    changes_.push_back({x, y, w, h});
}

int NavGrid::nearestPassable(MoveClass c, Vec2 p, int region, int radius) const {
    const int px = std::clamp(static_cast<int>(p.x), 0, map_->w - 1), py = std::clamp(static_cast<int>(p.y), 0, map_->h - 1);
    for (int r = 0; r <= radius; ++r) {
        int best = -1, bestD = 0;
        for (int dy = -r; dy <= r; ++dy) {
            const int stride = (dy == -r || dy == r || r == 0) ? 1 : 2 * r;
            for (int dx = -r; dx <= r; dx += stride) {
                if (!map_->inside(px + dx, py + dy)) continue;
                const int i = map_->index(px + dx, py + dy);
                if (!cost(c, i) || (region && map_->region(c, i) != region)) continue;
                const int d = dx * dx + dy * dy;
                if (best < 0 || d < bestD) { best = i; bestD = d; }
            }
        }
        if (best >= 0) return best;
    }
    return -1;
}

bool NavGrid::lineClear(MoveClass c, Vec2 a, Vec2 b, uint8_t maxCost) const {
    const float d = distance(a, b);
    if (d < 1e-4f) return true;
    const int steps = static_cast<int>(d / 0.3f) + 1;
    const Vec2 side = Vec2{a.y - b.y, b.x - a.x} * (0.25f / d);  // a unit is wider than a point
    for (int i = 0; i <= steps; ++i) {
        const Vec2 p = a + (b - a) * (static_cast<float>(i) / static_cast<float>(steps));
        for (Vec2 q : {p + side, p - side}) {
            if (!map_->inside(q)) return false;
            const uint8_t k = cost(c, map_->index(q));
            if (!k || k > maxCost) return false;
        }
    }
    return true;
}

FlowField::FlowField(const NavGrid& nav, MoveClass c, int goal)
    : nav_(&nav), class_(c), goal_(goal), cost_(nav.map().cells.size(), kUnreached), settled_(nav.map().cells.size(), 0) {
    if (nav.cost(c, goal)) {
        cost_[goal] = 0;
        open(goal, 0);
    }
}

bool FlowField::reach(int target) {
    const int w = nav_->map().w, last = w * (nav_->map().h - 1);
    const uint8_t* const cost = nav_->costs(class_);
    while (!settled_[target] && openCount_ > 0) {
        while (open_[level_ % kBuckets].empty()) ++level_;
        const int cell = open_[level_ % kBuckets].back();
        open_[level_ % kBuckets].pop_back();
        --openCount_;
        if (settled_[cell]) continue;  // reached earlier by a cheaper way
        settled_[cell] = 1;
        const uint32_t here = cost[cell];
        const auto relax = [&](int j, uint32_t scale) {
            if (settled_[j]) return;
            const uint32_t c = level_ + scale * (here + cost[j]);
            if (c >= cost_[j]) return;
            cost_[j] = c;
            open(j, c);
        };
        const int x = cell % w;
        const bool east = x < w - 1 && cost[cell + 1], west = x > 0 && cost[cell - 1], south = cell < last && cost[cell + w], north = cell >= w && cost[cell - w];
        if (east) relax(cell + 1, 5);
        if (west) relax(cell - 1, 5);
        if (south) relax(cell + w, 5);
        if (north) relax(cell - w, 5);
        // No cutting corners past water, cliffs or buildings.
        if (east && south && cost[cell + w + 1]) relax(cell + w + 1, 7);
        if (east && north && cost[cell - w + 1]) relax(cell - w + 1, 7);
        if (west && south && cost[cell + w - 1]) relax(cell + w - 1, 7);
        if (west && north && cost[cell - w - 1]) relax(cell - w - 1, 7);
    }
    return settled_[target] != 0;
}

bool FlowField::touches(const NavGrid::Change& c) const {
    const Map& map = nav_->map();
    for (int y = std::max(0, c.y - 1); y <= std::min(map.h - 1, c.y + c.h); ++y)
        for (int x = std::max(0, c.x - 1); x <= std::min(map.w - 1, c.x + c.w); ++x)
            if (cost_[static_cast<size_t>(map.index(x, y))] != kUnreached) return true;
    return map.index(c.x, c.y) == goal_;
}

int FlowField::next(int cell) const {
    const Map& map = nav_->map();
    const int x = cell % map.w, y = cell / map.w;
    int best = cell;
    uint32_t bestCost = cost_[cell];
    for (const Step& s : kSteps) {
        const int nx = x + s.dx, ny = y + s.dy;
        if (!map.inside(nx, ny)) continue;
        const int j = map.index(nx, ny);
        if (!settled_[j] || cost_[j] >= bestCost) continue;
        if (s.dx && s.dy && (!nav_->cost(class_, map.index(x, ny)) || !nav_->cost(class_, map.index(nx, y)))) continue;
        // Compare by total cost through the neighbour, not the neighbour's cost alone.
        const uint32_t via = cost_[j] + s.scale * (nav_->cost(class_, cell) + nav_->cost(class_, j));
        if (via <= cost_[cell]) { best = j; bestCost = cost_[j]; }
    }
    return best;
}

FlowField& PathCache::get(MoveClass c, int goal) {
    ++clock_;
    Entry* replace = nullptr;  // a field that a building change has spoiled, else the least recently used
    const auto& changes = nav_->changes();
    for (Entry& e : entries_) {
        bool stale = !e.field;
        for (; !stale && e.changes < changes.size(); ++e.changes) stale = e.field->touches(changes[e.changes]);
        if (stale) e.field.reset();
        if (!stale && e.c == c && e.goal == goal) { e.used = clock_; return *e.field; }
        if (stale) e.used = 0;
        if (!replace || e.used < replace->used) replace = &e;
    }
    if (entries_.size() < kMax && (!replace || replace->used != 0)) {
        entries_.emplace_back();
        replace = &entries_.back();
    }
    *replace = Entry{c, goal, changes.size(), clock_, std::make_unique<FlowField>(*nav_, c, goal)};
    return *replace->field;
}

}  // namespace gc
