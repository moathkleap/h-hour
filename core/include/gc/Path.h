// Path finding with lazily expanded flow fields.
// One field serves every unit heading for the same cell. It only searches as far as the
// furthest unit that asks, so a short chase costs little even on a country-sized map.
#pragma once
#include <array>
#include <memory>
#include <vector>
#include "gc/Map.h"

namespace gc {

class NavGrid {
public:
    explicit NavGrid(const Map& map);
    uint8_t cost(MoveClass c, int cell) const { return cost_[static_cast<size_t>(c)][static_cast<size_t>(cell)]; }
    const uint8_t* costs(MoveClass c) const { return cost_[static_cast<size_t>(c)].data(); }
    bool passable(MoveClass c, Vec2 p) const { return map_->inside(p) && cost(c, map_->index(p)) != 0; }
    bool blocked(int cell) const { return blocked_[cell] != 0; }
    void block(int x, int y, int w, int h, bool on);
    // Every change to the grid in order, so that a finished search can tell whether any of them concerns it.
    struct Change { int x, y, w, h; };
    const std::vector<Change>& changes() const { return changes_; }
    const Map& map() const { return *map_; }
    // Nearest enterable cell to p in the given region (0 = any region). -1 if none within the radius.
    int nearestPassable(MoveClass c, Vec2 p, int region, int radius) const;
    // True when the straight line only crosses cells no more expensive than maxCost.
    bool lineClear(MoveClass c, Vec2 a, Vec2 b, uint8_t maxCost) const;

private:
    const Map* map_;
    std::vector<uint8_t> blocked_;
    std::array<std::vector<uint8_t>, static_cast<size_t>(MoveClass::Count)> cost_;  // buildings included
    std::vector<Change> changes_;
};

class FlowField {
public:
    FlowField(const NavGrid& nav, MoveClass c, int goal);
    bool reach(int cell);         // false if the goal cannot be reached from here
    int next(int cell) const;     // the neighbour to move to; the cell itself at the goal
    int goal() const { return goal_; }
    bool touches(const NavGrid::Change& c) const;  // the search has already been there

private:
    // Step costs are small integers, so a ring of buckets replaces a heap (Dial's algorithm).
    static constexpr uint32_t kBuckets = 512;  // must exceed the dearest single step
    void open(int cell, uint32_t cost) { open_[cost % kBuckets].push_back(cell); ++openCount_; }
    const NavGrid* nav_;
    MoveClass class_;
    int goal_;
    std::vector<uint32_t> cost_;
    std::vector<uint8_t> settled_;
    std::array<std::vector<int>, kBuckets> open_;
    size_t openCount_ = 0;
    uint32_t level_ = 0;
};

class PathCache {
public:
    explicit PathCache(const NavGrid& nav) : nav_(&nav) {}
    FlowField& get(MoveClass c, int goal);
    void room(size_t fields) { max_ = fields; }  // each takes some 700 KB

private:
    struct Entry { MoveClass c; int goal; size_t changes; uint64_t used; std::unique_ptr<FlowField> field; };
    size_t max_ = 40;
    const NavGrid* nav_;
    std::vector<Entry> entries_;
    uint64_t clock_ = 0;
};

}  // namespace gc
