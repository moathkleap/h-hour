// Shared vocabulary of the simulation core.
// The core has no engine, OS or graphics dependency and is built without exceptions or RTTI,
// so the same sources compile into the Windows client, a headless server and an Unreal module.
#pragma once
#include <cmath>
#include <cstdint>

namespace gc {

constexpr int kTicksPerSecond = 20;
constexpr float kDt = 1.0f / kTicksPerSecond;
constexpr float kPi = 3.14159265f;

struct Vec2 {
    float x = 0, y = 0;
    Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
};
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float length(Vec2 v) { return std::sqrt(dot(v, v)); }
inline float distance(Vec2 a, Vec2 b) { return length(a - b); }
inline Vec2 direction(float angle) { return {std::cos(angle), std::sin(angle)}; }
inline float wrapAngle(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

using PlayerId = uint8_t;
constexpr PlayerId kNeutral = 0xFF;

// bit 31: building, bits 16-30: generation, bits 0-15: slot + 1. Zero is never a valid id.
using EntityId = uint32_t;
constexpr bool isBuildingId(EntityId id) { return (id >> 31) != 0; }

// How well the computer plays; in a mission also how large the enemy's scripted forces are.
enum class Difficulty : uint8_t { Easy, Normal, Hard, Expert };

// Money is a whole number of hundredths of a Military Credit, so no value is lost to rounding.
using Money = int64_t;
constexpr Money kCredit = 100;

struct Rng {
    uint64_t s = 0x9E3779B97F4A7C15ull;
    uint32_t next() {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        return static_cast<uint32_t>(s >> 32);
    }
    float unit() { return static_cast<float>(next() >> 8) / 16777216.0f; }
};

}  // namespace gc
