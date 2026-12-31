#pragma once

#include <algorithm>
#include "gc/World.h"

// Pure decisions for a renderer consuming the local world or its fog-filtered mirror.
namespace presentation {
constexpr int tier(int level) { return (std::clamp(level, 1, gc::kLevels) - 1) / 2; }
constexpr int threat(int seen, bool base, bool hq) {
    return hq || seen >= 8 ? 3 : base || seen >= 3 ? 2 : 1;
}
constexpr bool show(int mode, int severity) { return mode == 0 || (mode == 1 && severity >= 2); }
constexpr float music(float combat, bool planning, int danger, bool over) {
    return over ? 0.f : std::clamp(std::max(combat, danger == 3 ? 1.f : danger == 2 ? 0.55f : planning ? 0.28f : 0.f), 0.f, 1.f);
}
inline bool reserve(const gc::Unit& u, const gc::UnitDef& d, gc::PlayerId me, gc::Vec2 at) {
    return u.alive && u.owner == me && !u.plan && !u.scripted && !u.target && u.order.type == gc::OrderType::Idle &&
           d.walks() && d.weapon.armed() && gc::distance(at, u.pos) <= 25;
}
}  // namespace presentation
