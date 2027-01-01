#pragma once

#include <cmath>
#include <array>
#include <string_view>
#include <algorithm>
#include "gc/World.h"

// Pure decisions for a renderer consuming the local world or its fog-filtered mirror.
namespace presentation {
inline constexpr std::array<std::string_view, 5> landmarks{"riyadh", "jeddah", "dammam", "kharj", "jizan"};
template <typename Firm, typename Road>
gc::Vec2 anchor(const gc::Site& site, Firm firm, Road road) {
    for (int n = 0; n < 24; ++n) {
        const float a = static_cast<float>(n) * 0.2617994f;
        const gc::Vec2 test = site.pos + gc::Vec2{std::cos(a), std::sin(a)} * 1.55f;
        if (firm(test) && !road(test) && firm(test + gc::Vec2{0.65f, 0}) && firm(test - gc::Vec2{0.65f, 0})) return test;
    }
    return site.pos;
}
constexpr bool repeatAlarm(float elapsed, int interval) { return elapsed >= static_cast<float>(interval); }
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
