// Base buildings. Forward is +X, up is +Y, one unit is one map cell; new units leave on the +Z side.
#include "Models.h"

namespace {

constexpr float kPadTop = 0.06f;  // height of the concrete everything stands on

// Foundation: reaches down so that it still meets the ground on a slope.
void pad(Builder& b, float w, float h, Paint top = kPad) {
    b.slab({0, -0.7f, 0}, {w - 0.12f, 0.7f + kPadTop, h - 0.12f}, kConcreteDark, top, 0.02f);
    const float x = w / 2 - 0.09f, z = h / 2 - 0.09f;
    for (float s : {-1.0f, 1.0f}) {  // kerbs, open in front for vehicles
        b.box({s * x, kPadTop, 0}, {0.045f, 0.03f, h - 0.18f}, kConcrete, 0.008f);
        b.box({s * (w * 0.375f), kPadTop, z}, {w * 0.25f - 0.12f, 0.03f, 0.045f}, kConcrete, 0.008f);
    }
    b.box({0, kPadTop, -z}, {w - 0.18f, 0.03f, 0.045f}, kConcrete, 0.008f);
}

void line(Builder& b, float x, float z, float w, float h, Paint c) { b.box({x, kPadTop - 0.01f, z}, {w, 0.013f, h}, c, 0); }

// Roll-up door set in a wall that faces +Z.
void gate(Builder& b, float x, float z, float w, float h, Paint door) {
    b.box({x, kPadTop, z}, {w + 0.09f, h + 0.05f, 0.05f}, kSteelDark, 0.006f);
    door.m = Louver;
    b.box({x, kPadTop, z + 0.018f}, {w, h, 0.03f}, door, 0);
    b.box({x, kPadTop + h, z + 0.05f}, {w + 0.16f, 0.025f, 0.13f}, kSteelDark, 0.004f);
    for (float s : {-1.0f, 1.0f}) b.tube({x + s * (w / 2 + 0.075f), kPadTop, z + 0.12f}, {x + s * (w / 2 + 0.075f), kPadTop + 0.13f, z + 0.12f}, 0.018f, 0.018f, kYellow, 8);
    line(b, x, z + 0.2f, w * 0.9f, 0.018f, kYellow);
}

// Personnel door with a step and a lamp, on a wall that faces +Z.
void door(Builder& b, float x, float y, float z, float w = 0.11f, float h = 0.21f) {
    b.box({x, y, z}, {w + 0.03f, h + 0.02f, 0.025f}, kConcreteDark, 0.004f);
    b.box({x, y, z + 0.01f}, {w, h, 0.012f}, {70, 78, 84, Steel}, 0);
    b.box({x, y - 0.005f, z + 0.05f}, {w + 0.08f, 0.018f, 0.09f}, kConcrete, 0.003f);
    b.box({x, y + h + 0.03f, z + 0.045f}, {w + 0.09f, 0.012f, 0.09f}, kSteelDark, 0.002f);
    b.box({x, y + h + 0.045f, z + 0.015f}, {0.035f, 0.02f, 0.02f}, kLamp, 0);
}

void flagpole(Builder& b, float x, float y, float z, float h) {
    b.box({x, y, z}, {0.12f, 0.04f, 0.12f}, kConcrete, 0.01f);
    b.tube({x, y, z}, {x, y + h, z}, 0.013f, 0.008f, kSteel, 8);
    b.ball({x, y + h, z}, 0.016f, kYellow, 8);
    Vector3 a{x, y + h - 0.02f, z}, c{x, y + h - 0.2f, z};
    for (int i = 1; i <= 6; ++i) {  // cloth in the wind
        const float t = static_cast<float>(i) / 6, w = 0.028f * std::sin(t * 6.0f) * t;
        const Vector3 d{x + 0.32f * t, y + h - 0.02f - 0.02f * t, z + w}, e{x + 0.32f * t, y + h - 0.2f - 0.02f * t, z + w};
        b.sheet(a, d, e, c, {255, 255, 255, Cloth, 255});
        a = d; c = e;
    }
}

void antenna(Builder& b, Vector3 o, float h) {
    b.box(o, {0.05f, 0.04f, 0.05f}, kSteelDark, 0.004f);
    b.tube(o, {o.x, o.y + h, o.z}, 0.007f, 0.003f, kSteel, 6);
    for (float k : {0.55f, 0.7f, 0.85f}) b.beam({o.x - 0.05f, o.y + h * k, o.z}, {o.x + 0.05f, o.y + h * k, o.z}, 0.005f, kSteel);
}

void mast(Builder& b, Vector3 o, float h, float w) {
    b.lattice(o, h, w, w * 0.35f, static_cast<int>(h / w * 0.9f), 0.014f, {190, 60, 44, Painted});
    b.ball({o.x, o.y + h + 0.02f, o.z}, 0.022f, kBeacon, 8);
    for (int i = 0; i < 3; ++i) {
        const float a = 2.1f * static_cast<float>(i), y = o.y + h * 0.82f;
        b.box({o.x + std::cos(a) * 0.07f, y, o.z + std::sin(a) * 0.07f}, {0.035f, 0.17f, 0.035f}, kWhite, 0.006f);
    }
    b.tube({o.x + 0.03f, o.y + h * 0.62f, o.z}, {o.x + 0.09f, o.y + h * 0.62f, o.z}, 0.055f, 0.055f, kWhite, 14);
}

void roofClutter(Builder& b, float x0, float x1, float z0, float z1, float y, int seed, int n) {
    for (int i = 0; i < n; ++i) {
        const auto r = [&](int k) { const unsigned h = static_cast<unsigned>(seed * 7349 + i * 911 + k * 131) * 2654435761u; return static_cast<float>(h >> 16 & 0xFFF) / 4095.0f; };
        const float x = x0 + (x1 - x0) * r(1), z = z0 + (z1 - z0) * r(2);
        switch (i % 4) {
        case 0: b.cooler({x, y, z}, 0.9f + 0.3f * r(3)); break;
        case 1: b.box({x, y, z}, {0.1f, 0.05f, 0.1f}, kConcrete, 0.006f); b.tube({x, y + 0.05f, z}, {x, y + 0.12f, z}, 0.026f, 0.026f, kSteel, 10); b.tube({x, y + 0.12f, z}, {x, y + 0.15f, z}, 0.045f, 0.012f, kSteel, 10); break;
        case 2: b.pipe({{x, y, z}, {x, y + 0.05f, z}, {x + 0.2f, y + 0.05f, z}, {x + 0.2f, y, z}}, 0.012f, kSteel, 6); break;
        default: b.box({x, y, z}, {0.12f, 0.09f, 0.09f}, kVent, 0.006f); break;
        }
    }
}

void waterTank(Builder& b, Vector3 o, float s) {
    for (float x : {-1.0f, 1.0f}) for (float z : {-1.0f, 1.0f}) b.beam({o.x + x * 0.05f * s, o.y, o.z + z * 0.05f * s}, {o.x + x * 0.05f * s, o.y + 0.07f * s, o.z + z * 0.05f * s}, 0.01f, kSteelDark);
    b.tube({o.x, o.y + 0.07f * s, o.z}, {o.x, o.y + 0.21f * s, o.z}, 0.075f * s, 0.075f * s, kWhite, 14);
    b.tube({o.x, o.y + 0.21f * s, o.z}, {o.x, o.y + 0.24f * s, o.z}, 0.075f * s, 0.02f * s, kWhite, 14);
}

// Simple parked lorry, seen on several aprons.
void lorry(Builder& b, float x, float z, float yaw, Paint load) {
    b.enter({x, kPadTop, z}, yaw);
    b.box({-0.08f, 0.09f, 0}, {0.62f, 0.03f, 0.16f}, kSteelDark, 0.004f);
    b.hull({{0.16f, 0.1f}, {0.37f, 0.1f}, {0.37f, 0.2f}, {0.33f, 0.31f}, {0.16f, 0.32f}}, 0.1f, kTan, 0.22f, 0.008f);
    b.box({0.352f, 0.215f, 0}, {0.03f, 0.07f, 0.15f}, {60, 78, 88, Glass}, 0);
    b.box({0.38f, 0.1f, 0}, {0.02f, 0.05f, 0.2f}, kBlack, 0.004f);
    load.m = Cloth;
    b.hull({{-0.4f, 0.12f}, {0.13f, 0.12f}, {0.13f, 0.27f}, {0.1f, 0.33f}, {-0.37f, 0.33f}, {-0.4f, 0.27f}}, 0.11f, load, 0.29f, 0.03f);
    for (float wx : {-0.32f, -0.2f, 0.27f}) for (float s : {-1.0f, 1.0f}) b.wheel(wx, s * 0.085f, 0.06f, 0.045f, s);
    b.leave();
}

// ---------------------------------------------------------------- headquarters, 4 x 4

void hq(Builder& b) {
    pad(b, 4, 4);
    // Office wing, command block, and the control room above it.
    b.walls({0.95f, kPadTop, -0.35f}, {1.45f, 0.86f, 2.3f}, Office, kWallPale, 3, 0.145f, own(kRoofPale), 0.06f);
    b.walls({-0.75f, kPadTop, -0.55f}, {1.95f, 1.15f, 1.9f}, Office, kWall, 4, 0.145f, own(kRoof), 0.06f);
    b.box({-0.75f, 1.12f, -0.55f}, {2.02f, 0.075f, 1.97f}, kTeam, 0.008f);
    b.walls({-1.0f, 1.21f, -0.75f}, {1.05f, 0.42f, 1.05f}, Facade, kWallPale, 1, 0.21f, own(kRoof), 0);
    const auto ring = [](float r) { return std::vector<Vector2>{{-1.0f - r, -0.75f - r * 0.6f}, {-1.0f - r * 0.6f, -0.75f - r}, {-1.0f + r * 0.6f, -0.75f - r}, {-1.0f + r, -0.75f - r * 0.6f}, {-1.0f + r, -0.75f + r * 0.6f}, {-1.0f + r * 0.6f, -0.75f + r}, {-1.0f - r * 0.6f, -0.75f + r}, {-1.0f - r, -0.75f + r * 0.6f}}; };
    b.loft(ring(0.60f), ring(0.64f), 1.62f, 1.68f, kConcrete, kConcrete);
    b.loft(ring(0.55f), ring(0.66f), 1.68f, 1.93f, {120, 150, 168, Glass}, kSteelDark);
    b.loft(ring(0.72f), ring(0.68f), 1.93f, 2.0f, kTeam, own(kRoofPale));
    for (int i = 0; i < 8; ++i) {
        const auto lo = ring(0.555f), hi = ring(0.665f);
        b.beam({lo[static_cast<size_t>(i)].x, 1.68f, lo[static_cast<size_t>(i)].y}, {hi[static_cast<size_t>(i)].x, 1.93f, hi[static_cast<size_t>(i)].y}, 0.022f, kSteelDark);
    }
    mast(b, {-1.25f, 2.0f, -1.0f}, 0.95f, 0.17f);
    b.dish({-0.72f, 2.0f, -0.55f}, 0.19f, 0.8f, 0.6f);
    antenna(b, {-0.7f, 2.0f, -1.1f}, 0.45f);
    antenna(b, {-1.35f, 2.0f, -0.4f}, 0.35f);
    b.dish({-0.1f, 1.21f, -1.2f}, 0.24f, 2.4f, 0.7f);
    roofClutter(b, -0.2f, 0.1f, -0.7f, 0.1f, 1.21f, 3, 5);
    // Helipad on the office wing.
    b.tube({0.95f, 0.92f, -0.85f}, {0.95f, 0.965f, -0.85f}, 0.6f, 0.6f, {96, 98, 100, Apron}, 28);
    b.tube({0.95f, 0.955f, -0.85f}, {0.95f, 0.972f, -0.85f}, 0.5f, 0.5f, kYellow, 28);
    b.tube({0.95f, 0.957f, -0.85f}, {0.95f, 0.976f, -0.85f}, 0.465f, 0.465f, {96, 98, 100, Apron}, 28);
    for (float s : {-1.0f, 1.0f}) b.box({0.95f + s * 0.13f, 0.975f, -0.85f}, {0.055f, 0.018f, 0.4f}, kWhite, 0);
    b.box({0.95f, 0.975f, -0.85f}, {0.22f, 0.018f, 0.055f}, kWhite, 0);
    for (int i = 0; i < 12; ++i) { const float a = PI / 6 * static_cast<float>(i); b.ball({0.95f + std::cos(a) * 0.57f, 0.975f, -0.85f + std::sin(a) * 0.57f}, 0.014f, kLamp, 6); }
    roofClutter(b, 0.45f, 1.45f, 0.05f, 0.65f, 0.92f, 9, 7);
    // Entrance hall with a colonnade.
    b.walls({-0.75f, kPadTop, 0.62f}, {1.2f, 0.42f, 0.5f}, Glass, {168, 190, 200, Glass}, 2, 0.15f, own(kRoofPale), 0.05f);
    b.box({-0.75f, 0.5f, 0.95f}, {1.45f, 0.05f, 0.42f}, kConcrete, 0.012f);
    for (int i = 0; i < 5; ++i) b.tube({-1.38f + 0.315f * static_cast<float>(i), kPadTop, 1.1f}, {-1.38f + 0.315f * static_cast<float>(i), 0.5f, 1.1f}, 0.034f, 0.03f, kConcrete, 14);
    for (int i = 0; i < 3; ++i) b.box({-0.75f, kPadTop + 0.02f * static_cast<float>(i) - 0.005f, 1.22f - 0.06f * static_cast<float>(i)}, {1.4f, 0.025f, 0.14f}, kConcrete, 0.004f);
    b.box({-0.75f, 0.552f, 1.12f}, {0.62f, 0.13f, 0.03f}, kTeam, 0.004f);
    for (float x : {-0.98f, -0.75f, -0.52f}) b.box({x, 0.58f, 1.137f}, {0.075f, 0.075f, 0.012f}, kYellow, 0.003f);
    flagpole(b, -1.72f, kPadTop, 1.35f, 0.95f);
    flagpole(b, 0.18f, kPadTop, 1.35f, 0.95f);
    // Plinth, generators, blast walls and gate.
    b.box({0.95f, kPadTop, -0.35f}, {1.5f, 0.06f, 2.35f}, kConcreteDark, 0.01f);
    b.box({-0.75f, kPadTop, -0.55f}, {2.0f, 0.06f, 1.95f}, kConcreteDark, 0.01f);
    door(b, 0.95f, kPadTop, 0.81f, 0.16f);
    for (float x : {0.55f, 1.35f}) b.lamp({x, kPadTop, 1.2f}, 0.5f);
    for (int i = 0; i < 2; ++i) {
        const float x = -1.45f + 0.62f * static_cast<float>(i);
        b.box({x, kPadTop, -1.73f}, {0.46f, 0.21f, 0.2f}, {150, 160, 140, Louver}, 0.01f);
        b.tube({x + 0.15f, 0.27f, -1.73f}, {x + 0.15f, 0.4f, -1.73f}, 0.018f, 0.018f, kSteelDark, 8);
    }
    for (int i = 0; i < 6; ++i) {
        b.enter({0, 0, -1.4f + 0.42f * static_cast<float>(i)});
        b.hull({{-1.93f, kPadTop}, {-1.77f, kPadTop}, {-1.82f, 0.12f}, {-1.83f, 0.31f}, {-1.87f, 0.31f}, {-1.88f, 0.12f}}, 0.2f, kConcrete);
        b.leave();
    }
    line(b, 1.35f, 1.45f, 0.7f, 0.016f, kWhite);
    for (float x : {1.0f, 1.35f, 1.7f}) line(b, x, 1.3f, 0.016f, 0.3f, kWhite);
    lorry(b, 1.18f, 1.62f, 0.05f, kCanvas);
    b.sandbags({-0.35f, kPadTop, 1.75f}, {0.1f, kPadTop, 1.75f}, 3);
    b.sandbags({0.1f, kPadTop, 1.75f}, {0.1f, kPadTop, 1.52f}, 3);
    for (float x : {-1.55f, -1.25f}) b.barrel({x, kPadTop, 1.72f}, kSteelDark);
}

// ---------------------------------------------------------------- power station, 2 x 2

// Inner face of something hollow, seen from above.
void bore(Builder& b, float x, float z, float y0, float r0, float y1, float r1, int seg, Paint c) {
    for (int i = 0; i < seg; ++i) {
        const float a = 2 * PI * static_cast<float>(i) / static_cast<float>(seg), d = 2 * PI * static_cast<float>(i + 1) / static_cast<float>(seg), m = (a + d) / 2;
        b.face({{x + std::cos(a) * r0, y0, z + std::sin(a) * r0}, {x + std::cos(d) * r0, y0, z + std::sin(d) * r0}, {x + std::cos(d) * r1, y1, z + std::sin(d) * r1}, {x + std::cos(a) * r1, y1, z + std::sin(a) * r1}}, {x + std::cos(m) * 9, (y0 + y1) / 2 + (y0 == y1 ? -9.0f : 0.0f), z + std::sin(m) * 9}, c);
    }
}

void coolingTower(Builder& b, float x, float z, float s) {
    const float r[] = {0.40f, 0.352f, 0.312f, 0.286f, 0.272f, 0.272f, 0.284f, 0.298f};
    const float h = 0.98f * s;
    for (int i = 0; i < 8; ++i) {  // legs that let the air in
        const float a = PI / 4 * static_cast<float>(i), a2 = a + PI / 8;
        b.beam({x + std::cos(a) * r[0] * s, kPadTop, z + std::sin(a) * r[0] * s}, {x + std::cos(a2) * r[0] * s * 0.97f, kPadTop + 0.09f, z + std::sin(a2) * r[0] * s * 0.97f}, 0.022f, kConcreteDark);
        b.beam({x + std::cos(a + PI / 4) * r[0] * s, kPadTop, z + std::sin(a + PI / 4) * r[0] * s}, {x + std::cos(a2) * r[0] * s * 0.97f, kPadTop + 0.09f, z + std::sin(a2) * r[0] * s * 0.97f}, 0.022f, kConcreteDark);
    }
    b.tube({x, kPadTop - 0.01f, z}, {x, kPadTop + 0.02f, z}, 0.36f * s, 0.36f * s, {52, 78, 88, Painted}, 24);
    for (int i = 0; i < 7; ++i) {
        const float y0 = kPadTop + 0.09f + h * static_cast<float>(i) / 7, y1 = kPadTop + 0.09f + h * static_cast<float>(i + 1) / 7;
        b.tube({x, y0, z}, {x, y1, z}, r[i] * s, r[i + 1] * s, i == 5 ? kTeam : dye(kConcrete, 206, 200, 188), 28, false);
        if (i >= 3) bore(b, x, z, y0, r[i] * s * 0.94f, y1, r[i + 1] * s * 0.94f, 28, dye(kConcreteDark, 104, 98, 90));
    }
    const float top = kPadTop + 0.09f + h;
    b.tube({x, top - 0.02f, z}, {x, top + 0.012f, z}, r[7] * s * 1.03f, r[7] * s * 1.03f, kConcrete, 28, false);
    for (int i = 0; i < 28; ++i) {  // rim
        const float a = 2 * PI * static_cast<float>(i) / 28, d = 2 * PI * static_cast<float>(i + 1) / 28, o = r[7] * s * 1.03f, in = r[7] * s * 0.94f;
        b.face({{x + std::cos(a) * in, top + 0.012f, z + std::sin(a) * in}, {x + std::cos(d) * in, top + 0.012f, z + std::sin(d) * in}, {x + std::cos(d) * o, top + 0.012f, z + std::sin(d) * o}, {x + std::cos(a) * o, top + 0.012f, z + std::sin(a) * o}}, {x, -9, z}, kConcrete);
    }
    b.tube({x, kPadTop + 0.5f * h, z}, {x, kPadTop + 0.51f * h, z}, r[3] * s * 0.96f, r[3] * s * 0.96f, dye(kConcreteDark, 60, 58, 56), 24);
    b.ladder({x + r[2] * s * 1.05f, kPadTop + 0.1f, z}, h * 0.85f, 0, kSteelDark);
}

void power(Builder& b) {
    pad(b, 2, 2);
    coolingTower(b, -0.47f, -0.47f, 1);
    coolingTower(b, -0.47f, 0.45f, 0.92f);
    // Turbine hall
    b.box({0.45f, kPadTop, -0.3f}, {0.72f, 0.12f, 1.12f}, kConcrete, 0.01f);
    b.hull({{0.1f, 0.18f}, {0.8f, 0.18f}, {0.8f, 0.55f}, {0.45f, 0.68f}, {0.1f, 0.55f}}, 0.55f, own(kSheet));
    b.box({0.45f, 0.66f, 0}, {0.16f, 0.07f, 0.95f}, kVent, 0.008f);
    b.box({0.45f, 0.42f, 0.555f}, {0.5f, 0.09f, 0.012f}, {90, 116, 130, Glass}, 0);
    gate(b, 0.45f, 0.555f, 0.3f, 0.26f, {150, 158, 160, Louver});
    for (float z : {-0.38f, 0.0f, 0.38f}) b.box({0.812f, 0.36f, z}, {0.012f, 0.1f, 0.24f}, {90, 116, 130, Glass}, 0);
    for (float z : {-0.72f, -0.86f}) {
        b.tube({0.18f, kPadTop, z}, {0.18f, 1.12f, z}, 0.05f, 0.042f, own(kSheet), 16);
        b.tube({0.18f, 0.98f, z}, {0.18f, 1.06f, z}, 0.047f, 0.046f, kRed, 16, false);
    }
    // Transformer yard
    for (int i = 0; i < 2; ++i) {
        const float x = 0.5f + 0.27f * static_cast<float>(i), z = -0.8f;
        b.box({x, kPadTop, z}, {0.19f, 0.16f, 0.14f}, {120, 134, 126, Louver}, 0.008f);
        for (float s : {-0.055f, 0.0f, 0.055f}) for (int k = 0; k < 3; ++k) b.tube({x + s, 0.22f + 0.022f * static_cast<float>(k), z}, {x + s, 0.236f + 0.022f * static_cast<float>(k), z}, 0.017f, 0.012f, {150, 84, 60, Painted}, 8);
    }
    b.lattice({0.85f, kPadTop, 0.8f}, 0.92f, 0.13f, 0.05f, 5, 0.012f, kSteel);
    for (float y : {0.75f, 0.9f}) { b.beam({0.85f, y, 0.62f}, {0.85f, y, 0.98f}, 0.012f, kSteel); for (float z : {0.63f, 0.97f}) b.tube({0.85f, y - 0.05f, z}, {0.85f, y, z}, 0.01f, 0.01f, {150, 84, 60, Painted}, 6); }
    b.pipe({{-0.1f, 0.16f, -0.35f}, {0.1f, 0.16f, -0.35f}}, 0.035f, kSteel, 10);
    b.pipe({{-0.1f, 0.16f, 0.35f}, {0.1f, 0.16f, 0.35f}}, 0.035f, kSteel, 10);
    b.box({0.02f, kPadTop, 0.86f}, {0.24f, 0.2f, 0.16f}, kWallPale, 0.008f);
    door(b, 0.02f, kPadTop, 0.945f, 0.07f, 0.14f);
}

// ---------------------------------------------------------------- barracks, 3 x 2

void tent(Builder& b, float x, float z, float len) {
    b.enter({x, kPadTop, z});
    b.hull({{-len / 2, 0}, {len / 2, 0}, {len / 2, 0.13f}, {len / 2, 0.2f}, {-len / 2, 0.2f}, {-len / 2, 0.13f}}, 0.17f, kCanvas, 0.15f, 0.12f);
    b.box({len / 2 + 0.004f, 0, 0}, {0.006f, 0.15f, 0.12f}, {70, 62, 46, Cloth}, 0);
    for (float s : {-1.0f, 1.0f}) for (float k : {-0.4f, 0.0f, 0.4f}) b.beam({k * len, 0.13f, s * 0.165f}, {k * len, 0, s * 0.24f}, 0.004f, kWhite);
    b.leave();
}

void barracks(Builder& b) {
    pad(b, 3, 2);
    b.walls({-0.25f, kPadTop, -0.52f}, {2.2f, 0.62f, 0.74f}, Facade, kWall, 3, 0.2f, own(kRoofPale), 0.05f);
    b.box({-0.25f, kPadTop, -0.52f}, {2.24f, 0.07f, 0.78f}, kConcreteDark, 0.008f);
    b.box({-0.25f, 0.6f, -0.52f}, {2.25f, 0.045f, 0.79f}, kTeam, 0.006f);
    b.walls({-0.25f, kPadTop, -0.1f}, {0.42f, 0.78f, 0.24f}, Plaster, kWallPale, 1, 0.2f, own(kRoofPale), 0.04f);  // stair tower
    b.box({-0.25f, 0.34f, 0.025f}, {0.12f, 0.36f, 0.01f}, {96, 122, 136, Glass}, 0);
    door(b, -0.25f, kPadTop, 0.025f, 0.15f, 0.2f);
    b.box({-0.25f, 0.3f, 0.12f}, {0.4f, 0.025f, 0.2f}, kConcrete, 0.005f);
    for (float x : {-0.42f, -0.08f}) b.tube({x, kPadTop, 0.2f}, {x, 0.3f, 0.2f}, 0.014f, 0.014f, kSteelDark, 8);
    roofClutter(b, -1.2f, 0.7f, -0.75f, -0.35f, 0.69f, 5, 9);
    waterTank(b, {0.62f, 0.69f, -0.6f}, 1.1f);
    waterTank(b, {-1.15f, 0.69f, -0.45f}, 1);
    antenna(b, {-0.25f, 0.84f, -0.1f}, 0.35f);
    tent(b, -1.0f, 0.42f, 0.5f);
    tent(b, -1.0f, 0.78f, 0.5f);
    // Guard tower
    b.lattice({1.22f, kPadTop, -0.62f}, 0.62f, 0.3f, 0.26f, 3, 0.02f, {128, 110, 82, Painted});
    b.box({1.22f, 0.68f, -0.62f}, {0.36f, 0.025f, 0.36f}, {140, 118, 88, Painted}, 0.005f);
    for (float s : {-1.0f, 1.0f}) {
        b.box({1.22f + s * 0.165f, 0.7f, -0.62f}, {0.018f, 0.12f, 0.35f}, {150, 130, 98, Corrugated}, 0.003f);
        b.box({1.22f, 0.7f, -0.62f + s * 0.165f}, {0.35f, 0.12f, 0.018f}, {150, 130, 98, Corrugated}, 0.003f);
        for (float t : {-1.0f, 1.0f}) b.beam({1.22f + s * 0.16f, 0.7f, -0.62f + t * 0.16f}, {1.22f + s * 0.16f, 0.98f, -0.62f + t * 0.16f}, 0.014f, kSteelDark);
    }
    b.loft({{0.99f, -0.85f}, {1.45f, -0.85f}, {1.45f, -0.39f}, {0.99f, -0.39f}}, {{1.17f, -0.67f}, {1.27f, -0.67f}, {1.27f, -0.57f}, {1.17f, -0.57f}}, 0.97f, 1.07f, own(kSheetTan), own(kSheetTan));
    b.tube({1.22f, 0.86f, -0.45f}, {1.3f, 0.85f, -0.4f}, 0.035f, 0.045f, kLamp, 10);
    b.ladder({1.05f, kPadTop, -0.42f}, 0.62f, 0.5f, kSteelDark);
    // Parade ground with obstacles, sandbag post at the gate
    for (int i = 0; i < 4; ++i) line(b, 0.42f + 0.22f * static_cast<float>(i), 0.45f, 0.012f, 0.5f, kWhite);
    for (float x : {0.3f, 0.62f}) { b.beam({x, kPadTop, 0.18f}, {x, 0.26f, 0.18f}, 0.018f, {128, 100, 70, Painted}); b.beam({x, 0.25f, 0.18f}, {x + 0.32f, 0.25f, 0.18f}, 0.016f, {128, 100, 70, Painted}); }
    b.beam({0.94f, kPadTop, 0.18f}, {0.94f, 0.26f, 0.18f}, 0.018f, {128, 100, 70, Painted});
    flagpole(b, 1.25f, kPadTop, 0.15f, 0.72f);
    b.sandbags({0.95f, kPadTop, 0.78f}, {1.35f, kPadTop, 0.78f}, 3);
    b.sandbags({1.35f, kPadTop, 0.78f}, {1.35f, kPadTop, 0.5f}, 3);
    b.lamp({-0.62f, kPadTop, 0.86f}, 0.45f);
    for (int i = 0; i < 3; ++i) b.box({-0.42f + 0.13f * static_cast<float>(i), kPadTop, 0.62f}, {0.11f, 0.075f, 0.08f}, {104, 112, 76, Painted}, 0.006f);
}

// ---------------------------------------------------------------- tank factory, 4 x 3

// The slipway opens to the sea at +X; the renderer turns the whole yard that way.
void shipyard(Builder& b) {
    constexpr float y = 0.15f;  // height of the quay above the water
    constexpr Paint kCrane{212, 146, 38, Painted}, kQuay{168, 162, 148, Concrete};
    // Quay in the shape of a U around the slipway, on foundations that reach under water
    b.slab({-0.82f, -0.95f, 0}, {2.26f, 0.95f + y, 3.88f}, kConcreteDark, kPad, 0.02f);
    b.hull({{0.31f, y - 0.01f}, {1.94f, -0.12f}, {1.94f, -0.95f}, {0.31f, -0.95f}}, 1.3f, kQuay);
    for (float s : {-1.0f, 1.0f}) {
        b.slab({1.13f, -0.95f, s * 1.62f}, {1.64f, 0.95f + y, 0.64f}, kConcreteDark, kPad, 0.02f);
        b.box({1.13f, y, s * 1.32f}, {1.62f, 0.022f, 0.04f}, kConcrete, 0.006f);
        for (int i = 0; i < 5; ++i) {  // bollards and tyres
            const float x = 0.5f + 0.34f * static_cast<float>(i);
            b.tube({x, y, s * 1.88f}, {x, y + 0.05f, s * 1.88f}, 0.02f, 0.026f, kSteelDark, 10);
            b.tube({x + 0.17f, 0.06f, s * 1.94f}, {x + 0.17f, 0.06f, s * 1.975f}, 0.055f, 0.055f, kRubber, 14);
        }
        b.tube({1.9f, y, s * 1.62f}, {1.9f, y + 0.2f, s * 1.62f}, 0.02f, 0.014f, s < 0 ? kRed : kWhite, 10);  // harbour lights
        b.ball({1.9f, y + 0.21f, s * 1.62f}, 0.022f, s < 0 ? kBeacon : Paint{80, 255, 120, Painted, 64}, 8);
        // Slipway rails with the launching cradle
        b.beam({0.2f, y + 0.012f, s * 0.42f}, {1.92f, -0.1f, s * 0.42f}, 0.02f, kSteel);
        b.beam({0.2f, y + 0.012f, s * 0.16f}, {1.92f, -0.1f, s * 0.16f}, 0.014f, kSteel);
    }
    for (int i = 0; i < 6; ++i) {
        const float x = 0.42f + 0.17f * static_cast<float>(i), top = y - 0.005f - (x - 0.31f) * 0.159f;
        b.box({x, top, 0}, {0.05f, 0.05f, 0.98f}, kRustPipe, 0.006f);
        for (float s : {-1.0f, 1.0f}) b.beam({x, top + 0.04f, s * 0.46f}, {x, top + 0.2f, s * 0.36f}, 0.022f, kYellow);
        b.box({x, top + 0.04f, 0}, {0.09f, 0.05f, 0.09f}, {140, 104, 66, Painted}, 0.006f);
    }
    // Building hall with its door to the slipway
    const float x0 = -1.72f, x1 = -0.12f, half = 1.02f, eaves = y + 0.92f, ridge = y + 1.24f, xm = (x0 + x1) / 2;
    b.box({xm, y, 0}, {x1 - x0 + 0.05f, 0.12f, half * 2 + 0.05f}, kConcrete, 0.008f);
    b.box({xm, y + 0.1f, 0}, {x1 - x0, 0.82f, half * 2}, own(kSheet), 0.006f);
    const Vector3 in{xm, y + 0.8f, 0};
    for (float s : {-1.0f, 1.0f}) {
        const auto roof = [&](float a, float c, float lift, Paint p) { b.face({{a, eaves + lift, s * (half + 0.03f)}, {c, eaves + lift, s * (half + 0.03f)}, {c, ridge + lift, 0}, {a, ridge + lift, 0}}, in, p); };
        roof(x0 - 0.03f, x1 + 0.03f, 0, {150, 158, 164, Corrugated});
        roof(x1 - 0.32f, x1 + 0.03f, 0.004f, kTeamSheet);
        for (int i = 0; i < 4; ++i) {  // skylights
            const float a = x0 + 0.16f + 0.28f * static_cast<float>(i);
            b.face({{a, eaves + 0.085f, s * (half * 0.78f)}, {a + 0.11f, eaves + 0.085f, s * (half * 0.78f)}, {a + 0.11f, eaves + 0.245f, s * (half * 0.28f)}, {a, eaves + 0.245f, s * (half * 0.28f)}}, in, {112, 140, 154, Glass});
        }
        for (int i = 0; i < 6; ++i) b.box({x0 + 0.05f + 0.3f * static_cast<float>(i), y + 0.1f, s * (half + 0.01f)}, {0.045f, 0.82f, 0.03f}, kSteelDark, 0.004f);
        b.beam({x0 - 0.03f, eaves, s * (half + 0.035f)}, {x1 + 0.03f, eaves, s * (half + 0.035f)}, 0.022f, kSteelDark);
    }
    for (float x : {x0, x1}) b.face({{x, eaves - 0.01f, -half}, {x, eaves - 0.01f, half}, {x, ridge, 0}}, in, own(kSheet));
    b.beam({x0 - 0.04f, ridge + 0.004f, 0}, {x1 + 0.04f, ridge + 0.004f, 0}, 0.03f, kSteelDark);
    for (int i = 0; i < 4; ++i) b.tube({x0 + 0.2f + 0.36f * static_cast<float>(i), ridge - 0.02f, 0}, {x0 + 0.2f + 0.36f * static_cast<float>(i), ridge + 0.1f, 0}, 0.045f, 0.045f, kSteel, 12);
    b.enter({x1 + 0.01f, y - kPadTop, 0}, -PI / 2);
    gate(b, 0, 0, 1.36f, 0.8f, {120, 140, 156, Louver});
    b.box({0, kPadTop + 0.9f, 0.012f}, {0.7f, 0.1f, 0.02f}, kTeam, 0.003f);
    b.leave();
    // Portal crane over the slipway
    for (float s : {-1.0f, 1.0f}) {
        b.box({0.98f, y, s * 1.5f}, {0.78f, 0.05f, 0.08f}, kSteelDark, 0.008f);
        for (float k : {-1.0f, 1.0f}) b.beam({0.98f + k * 0.32f, y + 0.04f, s * 1.5f}, {0.98f + k * 0.1f, y + 1.52f, s * 1.5f}, 0.05f, kCrane);
        b.beam({0.77f, y + 0.6f, s * 1.5f}, {1.19f, y + 0.6f, s * 1.5f}, 0.03f, kCrane);
    }
    for (float x : {0.86f, 1.1f}) b.truss({x, y + 1.7f, -1.78f}, {x, y + 1.7f, 1.78f}, 0.2f, 16, 0.032f, kCrane);
    for (float z : {-1.78f, -0.9f, 0.0f, 0.9f, 1.78f}) b.beam({0.86f, y + 1.7f, z}, {1.1f, y + 1.7f, z}, 0.024f, kCrane);
    b.box({0.98f, y + 1.68f, 0.32f}, {0.34f, 0.1f, 0.24f}, kSteelDark, 0.01f);
    b.box({0.98f, y + 1.3f, -0.9f}, {0.2f, 0.17f, 0.2f}, {186, 196, 200, Glass}, 0.012f);
    for (float o : {-0.04f, 0.04f}) b.beam({0.98f + o, y + 0.8f, 0.32f}, {0.98f + o, y + 1.68f, 0.32f}, 0.006f, kBlack);
    b.box({0.98f, y + 0.74f, 0.32f}, {0.14f, 0.07f, 0.06f}, kYellow, 0.008f);
    // Quay crane on the corner
    b.tube({1.5f, y, -1.64f}, {1.5f, y + 0.66f, -1.64f}, 0.1f, 0.075f, kCrane, 18);
    b.box({1.46f, y + 0.66f, -1.64f}, {0.34f, 0.18f, 0.22f}, kCrane, 0.012f);
    b.box({1.6f, y + 0.68f, -1.5f}, {0.13f, 0.15f, 0.1f}, kGlass, 0.01f);
    for (float o : {-0.05f, 0.05f}) b.beam({1.58f, y + 0.8f, -1.64f + o}, {1.92f, y + 1.72f, -1.64f + o * 0.3f}, 0.022f, kCrane);
    for (int i = 1; i < 6; ++i) { const float k = static_cast<float>(i) / 6, w = 0.05f * (1 - 0.7f * k); b.beam({1.58f + 0.34f * k, y + 0.8f + 0.92f * k, -1.64f - w}, {1.58f + 0.34f * k, y + 0.8f + 0.92f * k, -1.64f + w}, 0.014f, kCrane); }
    b.beam({1.36f, y + 0.84f, -1.64f}, {1.92f, y + 1.72f, -1.64f}, 0.007f, kBlack);
    b.beam({1.92f, y + 0.5f, -1.64f}, {1.92f, y + 1.72f, -1.64f}, 0.006f, kBlack);
    // Offices, stores, steel for the next hull
    b.walls({-1.35f, y, 1.54f}, {0.95f, 0.5f, 0.56f}, Facade, kWallPale, 2, 0.2f, own(kRoofPale), 0.05f);
    door(b, -1.35f, y, 1.83f, 0.12f, 0.2f);
    antenna(b, {-1.7f, y + 0.55f, 1.4f}, 0.45f);
    b.walls({-1.5f, y, -1.55f}, {0.62f, 0.4f, 0.5f}, Plaster, kWall, 1, 0.3f, own(kRoof), 0.04f);
    b.tube({-1.55f, y + 0.4f, -1.55f}, {-1.55f, y + 0.82f, -1.55f}, 0.045f, 0.036f, kSteel, 14);
    for (int i = 0; i < 5; ++i) b.box({-0.62f, y + 0.02f * static_cast<float>(i), -1.55f}, {0.62f, 0.016f, 0.34f}, i % 2 ? kSteelDark : kRustPipe, 0.002f);
    for (int i = 0; i < 5; ++i) b.tube({-0.05f, y + 0.035f + 0.06f * static_cast<float>(i / 3), -1.72f + 0.075f * static_cast<float>(i % 3) + 0.037f * static_cast<float>(i / 3)}, {0.62f, y + 0.035f + 0.06f * static_cast<float>(i / 3), -1.72f + 0.075f * static_cast<float>(i % 3) + 0.037f * static_cast<float>(i / 3)}, 0.034f, 0.034f, i % 2 ? kSteel : kRustPipe, 12);
    b.container({-0.35f, y, 1.6f}, 0, {70, 98, 122});
    b.container({0.2f, y, 1.6f}, 0, {150, 66, 48});
    flagpole(b, -0.72f, y, 1.8f, 0.9f);
    for (float s : {-1.0f, 1.0f}) b.lamp({0.12f, y, s * 1.2f}, 0.6f);
    b.lamp({1.62f, y, 1.66f}, 0.55f);
}

void factory(Builder& b) {
    pad(b, 4, 3);
    // Assembly hall: concrete plinth, sheet walls, saw-tooth roof with skylights to the north
    b.box({-0.35f, kPadTop, -0.4f}, {2.75f, 0.16f, 1.75f}, kConcrete, 0.01f);
    b.box({-0.35f, 0.2f, -0.4f}, {2.7f, 0.72f, 1.7f}, own(kSheetTan), 0.008f);
    b.box({-0.35f, 0.84f, -0.4f}, {2.74f, 0.1f, 1.74f}, kTeamSheet, 0.006f);
    for (int i = 0; i < 5; ++i) {
        const float x0 = -1.7f + 0.54f * static_cast<float>(i), x1 = x0 + 0.54f, y = 0.94f, h = 0.27f, z0 = -1.25f, z1 = 0.45f;
        const Vector3 in{x0 + 0.2f, y + 0.05f, -0.4f};
        b.face({{x0, y + h, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y + h, z1}}, in, own(kSheet));
        b.face({{x0, y, z0}, {x0, y + h, z0}, {x0, y + h, z1}, {x0, y, z1}}, in, {112, 140, 154, Glass});
        for (float z : {z0, z1}) b.face({{x0, y, z}, {x1, y, z}, {x0, y + h, z}}, in, own(kSheetTan));
        b.beam({x0, y + h, z0 - 0.01f}, {x0, y + h, z1 + 0.01f}, 0.02f, kSteelDark);
        for (float z : {-0.95f, -0.4f, 0.15f}) b.tube({x0 + 0.3f, y + 0.08f, z}, {x0 + 0.3f, y + 0.2f, z}, 0.035f, 0.035f, kSteel, 10);
    }
    for (int i = 0; i < 6; ++i) b.box({-1.7f + 0.54f * static_cast<float>(i), 0.2f, 0.462f}, {0.05f, 0.72f, 0.03f}, kSteelDark, 0.004f);
    gate(b, -0.95f, 0.47f, 0.82f, 0.6f, {166, 172, 172, Louver});
    gate(b, 0.25f, 0.47f, 0.82f, 0.6f, {166, 172, 172, Louver});
    for (float x : {-0.95f, 0.25f}) {
        b.box({x, 0.76f, 0.476f}, {0.5f, 0.1f, 0.02f}, kTeam, 0.003f);
        line(b, x - 0.46f, 0.95f, 0.02f, 0.85f, kYellow);
        line(b, x + 0.46f, 0.95f, 0.02f, 0.85f, kYellow);
    }
    // Offices, stack, services
    b.walls({1.42f, kPadTop, -0.85f}, {0.85f, 0.62f, 0.85f}, Facade, kWallPale, 3, 0.2f, own(kRoofPale), 0.05f);
    door(b, 1.42f, kPadTop, -0.42f, 0.13f, 0.2f);
    roofClutter(b, 1.15f, 1.65f, -1.1f, -0.6f, 0.68f, 12, 4);
    b.tube({1.45f, kPadTop, -0.05f}, {1.45f, 1.72f, -0.05f}, 0.1f, 0.072f, dye(kConcrete, 196, 186, 172), 18);
    for (float y : {1.3f, 1.5f}) b.tube({1.45f, y, -0.05f}, {1.45f, y + 0.1f, -0.05f}, 0.084f, 0.081f, kRed, 18, false);
    b.tube({1.45f, 1.71f, -0.05f}, {1.45f, 1.75f, -0.05f}, 0.085f, 0.085f, kSteelDark, 18);
    b.ladder({1.56f, kPadTop, -0.05f}, 1.6f, 0, kSteelDark);
    b.pipe({{1.0f, 0.75f, -0.05f}, {1.4f, 0.75f, -0.05f}}, 0.055f, kSteel, 12);
    b.tube({-1.78f, kPadTop, -1.1f}, {-1.78f, 0.62f, -1.1f}, 0.12f, 0.12f, kSteel, 18);
    b.tube({-1.78f, 0.62f, -1.1f}, {-1.78f, 0.7f, -1.1f}, 0.12f, 0.03f, kSteel, 18);
    b.pipe({{-1.78f, 0.35f, -0.98f}, {-1.78f, 0.35f, -0.3f}, {-1.7f, 0.35f, -0.3f}}, 0.022f, kYellow, 8);
    // Yard: gantry crane over a tank hull, steel plate, containers
    for (float x : {0.95f, 1.8f}) for (float s : {-1.0f, 1.0f}) b.beam({x, kPadTop, 0.8f + s * 0.28f}, {x, 0.78f, 0.8f + s * 0.06f}, 0.03f, kYellow);
    b.box({1.375f, 0.76f, 0.8f}, {1.0f, 0.07f, 0.12f}, kYellow, 0.006f);
    b.box({1.3f, 0.7f, 0.8f}, {0.13f, 0.07f, 0.16f}, kSteelDark, 0.006f);
    b.beam({1.3f, 0.42f, 0.8f}, {1.3f, 0.7f, 0.8f}, 0.006f, kBlack);
    b.enter({0, 0, 0.8f});
    b.hull({{1.05f, 0.14f}, {1.62f, 0.14f}, {1.72f, 0.22f}, {1.6f, 0.28f}, {1.02f, 0.28f}}, 0.17f, kTan);
    for (float x : {1.15f, 1.55f}) for (float s : {-0.12f, 0.12f}) b.beam({x, kPadTop, s}, {x, 0.15f, s}, 0.03f, kYellow);
    b.leave();
    for (int i = 0; i < 4; ++i) b.box({-1.72f, kPadTop + 0.022f * static_cast<float>(i), 0.95f}, {0.32f, 0.018f, 0.5f}, i % 2 ? kSteelDark : kRustPipe, 0.002f);
    b.container({-1.55f, kPadTop, 0.35f}, PI / 2, {70, 98, 122});
    for (int i = 0; i < 3; ++i) b.barrel({-0.35f + 0.09f * static_cast<float>(i), kPadTop, 0.62f}, i == 1 ? kRed : kSteelDark);
    b.lamp({-0.35f, kPadTop, 1.3f}, 0.55f);
    b.lamp({0.8f, kPadTop, 1.3f}, 0.55f);
}

// ---------------------------------------------------------------- logistics centre, 3 x 3

void logistics(Builder& b) {
    pad(b, 3, 3);
    b.box({-0.35f, kPadTop, -0.72f}, {2.05f, 0.14f, 1.2f}, kConcrete, 0.01f);
    b.enter({0, 0, -0.72f});
    b.hull({{-1.36f, 0.18f}, {0.66f, 0.18f}, {0.66f, 0.62f}, {-0.35f, 0.82f}, {-1.36f, 0.62f}}, 0.58f, own(kSheet));
    b.box({-0.35f, 0.8f, 0}, {0.2f, 0.07f, 1.0f}, kVent, 0.008f);
    for (float x : {-1.0f, 0.3f}) for (float z : {-0.3f, 0.3f}) b.box({x, 0.68f, z}, {0.12f, 0.05f, 0.12f}, kVent, 0.006f);
    b.leave();
    b.box({-0.35f, 0.54f, -0.138f}, {2.02f, 0.09f, 0.03f}, kTeam, 0.004f);
    for (int i = 0; i < 4; ++i) {  // loading docks
        const float x = -1.1f + 0.5f * static_cast<float>(i);
        b.box({x, 0.2f, -0.132f}, {0.34f, 0.3f, 0.02f}, {206, 206, 200, Louver}, 0);
        for (float s : {-1.0f, 1.0f}) b.box({x + s * 0.19f, 0.18f, -0.115f}, {0.035f, 0.34f, 0.06f}, kBlack, 0.006f);
        b.box({x, 0.5f, -0.115f}, {0.42f, 0.035f, 0.06f}, kBlack, 0.006f);
        b.box({x, kPadTop, -0.06f}, {0.36f, 0.12f, 0.12f}, kConcreteDark, 0.006f);
    }
    // Container yard under a rail gantry
    const Paint colour[] = {{178, 72, 44}, {58, 92, 128}, {74, 118, 82}, {190, 150, 60}, {150, 152, 152}};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 2; ++i)
            for (int k = 0; k < 2 + (i + j) % 2; ++k) b.container({-1.0f + 0.66f * static_cast<float>(i), kPadTop + 0.217f * static_cast<float>(k), 0.48f + 0.27f * static_cast<float>(j)}, 0, colour[(i * 2 + j * 3 + k) % 5]);
    for (float x : {-1.38f, 0.12f}) {
        for (float z : {0.3f, 1.2f}) { b.beam({x, kPadTop, z}, {x, 1.0f, z}, 0.035f, kYellow); b.box({x, kPadTop, z}, {0.1f, 0.05f, 0.14f}, kSteelDark, 0.006f); }
        b.box({x, 0.97f, 0.75f}, {0.06f, 0.07f, 1.02f}, kYellow, 0.006f);
    }
    b.truss({-1.4f, 1.12f, 0.62f}, {0.14f, 1.12f, 0.62f}, 0.1f, 10, 0.016f, kYellow);
    b.truss({-1.4f, 1.12f, 0.8f}, {0.14f, 1.12f, 0.8f}, 0.1f, 10, 0.016f, kYellow);
    b.box({-0.34f, 0.93f, 0.71f}, {0.2f, 0.1f, 0.2f}, kSteelDark, 0.008f);
    for (float s : {-0.07f, 0.07f}) b.beam({-0.34f + s, 0.74f, 0.71f}, {-0.34f + s, 0.95f, 0.71f}, 0.006f, kBlack);
    // Control building, trucks, pallets
    b.walls({1.05f, kPadTop, -0.95f}, {0.6f, 0.62f, 0.7f}, Office, kWallPale, 2, 0.15f, own(kRoofPale), 0.05f);
    b.box({1.05f, 0.62f, -0.95f}, {0.64f, 0.05f, 0.74f}, kTeam, 0.006f);
    door(b, 1.05f, kPadTop, -0.595f, 0.12f, 0.2f);
    b.dish({1.05f, 0.7f, -1.05f}, 0.14f, 0.5f, 0.7f);
    lorry(b, 0.75f, 0.42f, PI / 2, {120, 130, 90});
    lorry(b, 1.15f, 0.42f, PI / 2, kCanvas);
    for (int i = 0; i < 4; ++i) {
        const float x = 0.6f + 0.2f * static_cast<float>(i);
        b.box({x, kPadTop, 1.18f}, {0.16f, 0.018f, 0.16f}, {150, 118, 78, Painted}, 0);
        b.box({x, 0.078f, 1.18f}, {0.14f, 0.08f + 0.04f * static_cast<float>(i % 2), 0.14f}, i % 2 ? Paint{108, 116, 80, Painted} : Paint{170, 140, 96, Cloth}, 0.008f);
    }
    b.lamp({0.36f, kPadTop, 1.3f}, 0.6f);
}

// ---------------------------------------------------------------- radar station, 2 x 2

void radar(Builder& b) {
    pad(b, 2, 2);
    b.walls({-0.42f, kPadTop, -0.45f}, {0.9f, 0.42f, 0.8f}, Facade, kWall, 2, 0.2f, own(kRoofPale), 0.045f);
    b.box({-0.42f, 0.42f, -0.45f}, {0.94f, 0.045f, 0.84f}, kTeam, 0.006f);
    door(b, -0.42f, kPadTop, -0.045f, 0.12f, 0.2f);
    roofClutter(b, -0.75f, -0.45f, -0.7f, -0.2f, 0.48f, 21, 4);
    b.loft({{-0.36f, -0.36f}, {0.36f, -0.36f}, {0.36f, 0.36f}, {-0.36f, 0.36f}}, {{-0.27f, -0.27f}, {0.27f, -0.27f}, {0.27f, 0.27f}, {-0.27f, 0.27f}}, kPadTop, 0.5f, kConcrete, kConcrete);
    b.lattice({0, 0.5f, 0}, 0.52f, 0.42f, 0.28f, 3, 0.026f, kSteel);
    b.tube({0, 1.0f, 0}, {0, 1.06f, 0}, 0.26f, 0.26f, kSteelDark, 20);
    b.railing({{-0.22f, 1.05f, -0.22f}, {0.22f, 1.05f, -0.22f}, {0.22f, 1.05f, 0.22f}, {-0.22f, 1.05f, 0.22f}, {-0.22f, 1.05f, -0.22f}}, 0.09f, kYellow);
    b.tube({0, 1.05f, 0}, {0, 1.15f, 0}, 0.1f, 0.08f, kSteelDark, 16);
    b.ladder({0.2f, 0.5f, 0}, 0.55f, 0, kSteelDark);
    // Radome, equipment shelters, generator
    b.tube({0.6f, kPadTop, -0.58f}, {0.6f, 0.3f, -0.58f}, 0.2f, 0.2f, kWallPale, 18);
    b.ball({0.6f, 0.42f, -0.58f}, 0.25f, {236, 236, 232, Painted}, 20);
    b.container({0.6f, kPadTop, 0.42f}, PI / 2, {120, 128, 96});
    b.container({0.3f, kPadTop, 0.62f}, PI / 2, {150, 140, 108});
    b.box({-0.55f, kPadTop, 0.55f}, {0.4f, 0.2f, 0.2f}, {150, 160, 140, Louver}, 0.01f);
    b.pipe({{-0.35f, 0.1f, 0.55f}, {-0.1f, 0.1f, 0.55f}, {-0.1f, 0.1f, 0.3f}}, 0.012f, kBlack, 6);
    antenna(b, {-0.75f, 0.48f, -0.75f}, 0.6f);
    antenna(b, {-0.2f, 0.48f, -0.78f}, 0.45f);
    b.fence({{-0.88f, kPadTop, 0.86f}, {-0.3f, kPadTop, 0.86f}}, 0.16f);
    b.fence({{0.3f, kPadTop, 0.86f}, {0.88f, kPadTop, 0.86f}, {0.88f, kPadTop, -0.86f}}, 0.16f);
}

// Search antenna: a curved lattice reflector with its feed horn; turns about the origin.
void radarHead(Builder& b) {
    b.box({0, 0, 0}, {0.26f, 0.13f, 0.3f}, kTeam, 0.012f);
    b.tube({0, 0.12f, 0}, {0, 0.2f, 0}, 0.07f, 0.06f, kSteelDark, 14);
    const auto at = [](int i, int j) {  // i across, j up
        const float u = (static_cast<float>(i) / 14 - 0.5f) * 2, w = static_cast<float>(j) / 6;
        return Vector3{-0.16f + 0.24f * u * u + 0.10f * (w - 0.5f) * (w - 0.5f) * 4, 0.18f + 0.5f * w, u * 0.82f};
    };
    for (int i = 0; i < 14; ++i)
        for (int j = 0; j < 6; ++j) {
            b.sheet(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), {214, 212, 204, Louver});
        }
    for (int i = 0; i <= 14; i += 2) for (int j = 0; j < 6; ++j) { Vector3 p = at(i, j), q = at(i, j + 1); p.x -= 0.02f; q.x -= 0.02f; b.beam(p, q, 0.016f, kSteelDark); }
    for (int j = 0; j <= 6; j += 3) for (int i = 0; i < 14; ++i) { Vector3 p = at(i, j), q = at(i + 1, j); p.x -= 0.02f; q.x -= 0.02f; b.beam(p, q, 0.016f, kSteelDark); }
    for (float s : {-0.45f, 0.45f}) b.beam({-0.06f, 0.16f, s * 0.3f}, {-0.12f, 0.45f, s}, 0.022f, kSteelDark);
    b.beam({0.1f, 0.12f, 0}, {0.42f, 0.36f, 0}, 0.024f, kSteelDark);
    b.box({0.42f, 0.33f, 0}, {0.08f, 0.09f, 0.16f}, kWhite, 0.01f);
    b.box({-0.2f, 0.66f, 0}, {0.04f, 0.05f, 1.0f}, kWhite, 0.006f);
}

// ---------------------------------------------------------------- research centre, 3 x 3

void research(Builder& b) {
    pad(b, 3, 3);
    b.walls({-0.55f, kPadTop, -0.62f}, {1.6f, 0.66f, 1.3f}, Office, {236, 236, 230}, 3, 0.15f, own(kRoofPale), 0.06f);
    b.box({-0.55f, 0.665f, -0.62f}, {1.66f, 0.045f, 1.36f}, kTeam, 0.006f);
    // Glass atrium
    b.loft({{0.27f, -1.2f}, {1.05f, -1.2f}, {1.25f, -0.9f}, {1.25f, -0.1f}, {0.95f, 0.2f}, {0.27f, 0.2f}}, {{0.27f, -1.1f}, {0.92f, -1.1f}, {1.08f, -0.85f}, {1.08f, -0.18f}, {0.85f, 0.05f}, {0.27f, 0.05f}}, kPadTop, 0.86f, {140, 176, 192, Glass}, own(kRoofPale));
    b.box({0.72f, 0.86f, -0.52f}, {0.5f, 0.08f, 0.7f}, {150, 184, 198, Glass}, 0.01f);
    for (float z : {-1.2f, -0.5f, 0.2f}) b.beam({0.27f, kPadTop, z}, {0.27f, 0.88f, z * 0.93f - 0.06f}, 0.03f, kWhite);
    // Observatory dome on its drum
    b.tube({-0.75f, 0.72f, -0.75f}, {-0.75f, 0.86f, -0.75f}, 0.38f, 0.38f, kWallPale, 24);
    b.ball({-0.75f, 0.86f, -0.75f}, 0.375f, {226, 228, 228, Steel}, 24, 0.92f, true);
    b.box({-0.53f, 0.9f, -0.6f}, {0.2f, 0.2f, 0.1f}, kBlack, 0.01f);
    for (int i = 0; i < 6; ++i) {  // solar panels
        const float x = -0.16f + 0.17f * static_cast<float>(i % 2), z = -1.08f + 0.27f * static_cast<float>(i / 2);
        for (float s : {-0.09f, 0.09f}) b.beam({x - 0.07f, 0.72f, z + s}, {x - 0.07f, 0.84f, z + s}, 0.01f, kSteelDark);
        b.sheet({x - 0.075f, 0.845f, z - 0.115f}, {x + 0.075f, 0.775f, z - 0.115f}, {x + 0.075f, 0.775f, z + 0.115f}, {x - 0.075f, 0.845f, z + 0.115f}, {38, 60, 108, Glass});
    }
    roofClutter(b, -1.2f, -0.9f, -0.35f, -0.1f, 0.72f, 31, 3);
    // Test hall with pressure vessels and pipes
    b.walls({-0.75f, kPadTop, 0.55f}, {1.2f, 0.42f, 0.62f}, Corrugated, own(kSheet), 1, 0.3f, own(kRoof), 0.03f);
    gate(b, -0.95f, 0.87f, 0.4f, 0.3f, {166, 172, 172, Louver});
    door(b, -0.42f, kPadTop, 0.865f, 0.11f, 0.19f);
    roofClutter(b, -1.2f, -0.3f, 0.4f, 0.7f, 0.48f, 33, 4);
    for (int i = 0; i < 3; ++i) {
        const float x = 0.32f + 0.3f * static_cast<float>(i);
        b.tube({x, 0.14f, 0.62f}, {x, 0.52f, 0.62f}, 0.1f, 0.1f, i == 1 ? kSteel : kWhite, 18, false);
        b.ball({x, 0.52f, 0.62f}, 0.1f, i == 1 ? kSteel : kWhite, 18, 0.6f, true);
        for (int k = 0; k < 3; ++k) { const float a = 2.1f * static_cast<float>(k); b.beam({x + std::cos(a) * 0.08f, kPadTop, 0.62f + std::sin(a) * 0.08f}, {x + std::cos(a) * 0.08f, 0.16f, 0.62f + std::sin(a) * 0.08f}, 0.018f, kSteelDark); }
        b.pipe({{x, 0.58f, 0.62f}, {x, 0.66f, 0.62f}, {x, 0.66f, 0.3f}}, 0.014f, kSteel, 8);
    }
    b.pipe({{-0.15f, 0.36f, 0.62f}, {0.22f, 0.36f, 0.62f}}, 0.02f, kYellow, 8);
    b.beam({0.2f, 0.66f, 0.3f}, {1.1f, 0.66f, 0.3f}, 0.022f, kSteel);
    b.dish({1.02f, kPadTop, 1.05f}, 0.26f, 0.7f, 0.75f);
    for (float x : {-0.1f, 0.35f}) { b.box({x, kPadTop, 1.18f}, {0.3f, 0.05f, 0.18f}, kConcrete, 0.01f); b.ball({x - 0.06f, 0.13f, 1.18f}, 0.075f, {84, 110, 58, Cloth}, 8, 0.8f); b.ball({x + 0.07f, 0.12f, 1.18f}, 0.06f, {96, 120, 62, Cloth}, 8, 0.9f); }
    b.lamp({0.62f, kPadTop, 1.28f}, 0.45f);
}

// ---------------------------------------------------------------- repair centre, 3 x 3

void repair(Builder& b) {
    pad(b, 3, 3, dye(kPad, 156, 150, 138));
    // Open bay with a travelling crane
    for (float x : {-1.2f, -0.4f, 0.4f}) for (float z : {-1.15f, 0.1f}) { b.box({x, kPadTop, z}, {0.13f, 0.03f, 0.13f}, kConcrete, 0.004f); b.box({x, 0.08f, z}, {0.06f, 0.74f, 0.08f}, kSteelDark, 0.006f); }
    for (float x : {-1.2f, -0.4f, 0.4f}) b.truss({x, 0.96f, -1.18f}, {x, 0.96f, 0.13f}, 0.12f, 8, 0.02f, kSteelDark);
    for (int i = 0; i < 2; ++i) {
        const float z0 = i ? -0.52f : -1.25f, z1 = i ? 0.22f : -0.52f, y0 = i ? 1.08f : 0.97f, y1 = i ? 0.97f : 1.08f;
        b.face({{-1.3f, y0, z0}, {0.5f, y0, z0}, {0.5f, y1, z1}, {-1.3f, y1, z1}}, {0, 0.5f, -0.52f}, own(kSheet));
        b.face({{-1.3f, y0 - 0.02f, z0}, {0.5f, y0 - 0.02f, z0}, {0.5f, y1 - 0.02f, z1}, {-1.3f, y1 - 0.02f, z1}}, {0, 3, -0.52f}, own(kSheet));
        b.box({-0.4f, 0.93f, i ? 0.22f : -1.25f}, {1.82f, 0.07f, 0.04f}, kTeam, 0.004f);
    }
    b.box({-0.4f, kPadTop, -1.2f}, {1.7f, 0.5f, 0.05f}, own(kSheetTan), 0.004f);
    b.box({-0.4f, 0.74f, -0.9f}, {1.7f, 0.04f, 0.05f}, kYellow, 0.004f);
    b.box({-0.4f, 0.74f, -0.15f}, {1.7f, 0.04f, 0.05f}, kYellow, 0.004f);
    b.box({-0.75f, 0.77f, -0.52f}, {0.1f, 0.07f, 0.85f}, kYellow, 0.006f);
    b.box({-0.75f, 0.7f, -0.55f}, {0.13f, 0.08f, 0.13f}, kRed, 0.008f);
    b.beam({-0.75f, 0.45f, -0.55f}, {-0.75f, 0.7f, -0.55f}, 0.006f, kBlack);
    // Hull on stands, engine on the hook, inspection pit
    b.enter({0, 0, -0.55f});
    b.hull({{-1.1f, 0.2f}, {-0.45f, 0.2f}, {-0.32f, 0.3f}, {-0.48f, 0.37f}, {-1.12f, 0.37f}}, 0.19f, kTan);
    for (float x : {-1.0f, -0.55f}) for (float z : {-0.12f, 0.12f}) b.beam({x, kPadTop, z}, {x, 0.21f, z}, 0.035f, kYellow);
    b.leave();
    b.box({-0.75f, 0.38f, -0.55f}, {0.17f, 0.1f, 0.12f}, kSteelDark, 0.012f);
    b.box({0.08f, kPadTop - 0.012f, -0.5f}, {0.24f, 0.014f, 0.9f}, kBlack, 0);
    for (float s : {-1.0f, 1.0f}) line(b, 0.08f + s * 0.15f, -0.5f, 0.025f, 0.95f, kYellow);
    // Workshop building
    b.walls({1.0f, kPadTop, -0.6f}, {0.72f, 0.52f, 1.35f}, Corrugated, own(kSheetTan), 1, 0.3f, own(kRoof), 0.04f);
    b.box({1.0f, 0.5f, -0.6f}, {0.76f, 0.05f, 1.39f}, kTeam, 0.006f);
    gate(b, 1.0f, 0.085f, 0.42f, 0.34f, {166, 172, 172, Louver});
    roofClutter(b, 0.8f, 1.2f, -1.1f, -0.2f, 0.58f, 41, 5);
    b.tube({1.22f, 0.58f, -0.3f}, {1.22f, 0.86f, -0.3f}, 0.03f, 0.03f, kSteel, 10);
    // Open yard: tyres, tracks, drums, tool containers, washing ramp
    for (int k = 0; k < 4; ++k) for (int i = 0; i < 4 - k % 2; ++i) b.tube({0.75f + 0.16f * static_cast<float>(i) + 0.08f * static_cast<float>(k % 2), kPadTop + 0.045f * static_cast<float>(k), 0.55f}, {0.75f + 0.16f * static_cast<float>(i) + 0.08f * static_cast<float>(k % 2), kPadTop + 0.043f + 0.045f * static_cast<float>(k), 0.55f}, 0.075f, 0.075f, kRubber, 14);
    b.container({1.0f, kPadTop, 1.1f}, 0, {168, 66, 48});
    b.container({0.98f, kPadTop + 0.217f, 1.1f}, 0.04f, {60, 92, 120});
    for (float z : {0.65f, 1.0f}) { b.enter({0, 0, z}); b.hull({{-1.25f, kPadTop}, {0.15f, kPadTop}, {-0.1f, 0.17f}, {-1.0f, 0.17f}}, 0.08f, kConcrete); b.leave(); }
    for (int i = 0; i < 5; ++i) b.barrel({0.36f + 0.09f * static_cast<float>(i % 3), kPadTop, 0.95f + 0.1f * static_cast<float>(i / 3)}, i % 2 ? kRed : Paint{70, 96, 120, Painted});
    b.lamp({0.32f, kPadTop, 1.3f}, 0.5f);
}

// ---------------------------------------------------------------- defence turret, 2 x 2

void turret(Builder& b) {
    b.slab({0, -0.7f, 0}, {1.75f, 0.73f, 1.75f}, kConcreteDark, dye(kPad, 168, 158, 136), 0.03f);
    const auto ring = [](float r) { std::vector<Vector2> p; for (int i = 0; i < 8; ++i) { const float a = PI / 8 + PI / 4 * static_cast<float>(i); p.push_back({std::cos(a) * r, std::sin(a) * r}); } return p; };
    b.loft(ring(0.72f), ring(0.60f), 0.02f, 0.34f, kConcrete, kConcrete);
    b.loft(ring(0.56f), ring(0.52f), 0.34f, 0.47f, kConcreteDark, kConcrete);
    b.loft(ring(0.575f), ring(0.565f), 0.35f, 0.40f, kTeam, kTeam);
    b.tube({0, 0.46f, 0}, {0, 0.55f, 0}, 0.36f, 0.34f, kSteelDark, 24);
    for (int i = 0; i < 24; ++i) { const float a = PI / 12 * static_cast<float>(i); b.tube({std::cos(a) * 0.33f, 0.55f, std::sin(a) * 0.33f}, {std::cos(a) * 0.33f, 0.562f, std::sin(a) * 0.33f}, 0.011f, 0.011f, kSteel, 6); }
    // Entrance, ammunition, sandbags
    b.box({0, 0.02f, 0.66f}, {0.26f, 0.26f, 0.2f}, kConcrete, 0.012f);
    door(b, 0, 0.03f, 0.765f, 0.11f, 0.17f);
    for (int s : {-1, 1}) {
        const float k = static_cast<float>(s);
        b.sandbags({k * 0.82f, 0.02f, -0.45f}, {k * 0.82f, 0.02f, 0.45f}, 3);
        b.sandbags({-0.4f, 0.02f, -0.82f}, {0.4f, 0.02f, -0.82f}, 3);
        for (int i = 0; i < 2; ++i) b.box({k * (0.42f + 0.14f * static_cast<float>(i)), 0.03f, 0.74f}, {0.12f, 0.08f + 0.05f * static_cast<float>(i), 0.09f}, {100, 108, 72, Painted}, 0.006f);
    }
    antenna(b, {-0.4f, 0.34f, 0.38f}, 0.5f);
}

void turretHead(Builder& b) {
    b.loft({{-0.34f, -0.26f}, {0.2f, -0.28f}, {0.36f, -0.15f}, {0.36f, 0.15f}, {0.2f, 0.28f}, {-0.34f, 0.26f}}, {{-0.30f, -0.19f}, {0.1f, -0.2f}, {0.2f, -0.11f}, {0.2f, 0.11f}, {0.1f, 0.2f}, {-0.30f, 0.19f}}, 0.01f, 0.27f, kTan, kTan);
    b.box({-0.06f, 0.10f, 0.245f}, {0.32f, 0.07f, 0.02f}, kTeam, 0.004f);
    b.box({-0.06f, 0.10f, -0.245f}, {0.32f, 0.07f, 0.02f}, kTeam, 0.004f);
    b.box({0.33f, 0.07f, 0}, {0.12f, 0.15f, 0.2f}, kTanDark, 0.02f);
    b.tube({0.36f, 0.145f, 0}, {1.02f, 0.155f, 0}, 0.034f, 0.028f, kGun, 16);
    b.tube({0.66f, 0.15f, 0}, {0.80f, 0.152f, 0}, 0.045f, 0.045f, kGun, 16);
    b.tube({0.98f, 0.155f, 0}, {1.08f, 0.156f, 0}, 0.044f, 0.04f, kGun, 14);
    b.tube({0.36f, 0.1f, 0.075f}, {0.55f, 0.1f, 0.075f}, 0.012f, 0.012f, kGun, 8);
    b.tube({-0.1f, 0.27f, 0.09f}, {-0.1f, 0.3f, 0.09f}, 0.075f, 0.07f, kTanDark, 16);
    b.box({0.06f, 0.27f, -0.1f}, {0.1f, 0.08f, 0.09f}, kTanDark, 0.01f);
    b.box({0.112f, 0.295f, -0.1f}, {0.006f, 0.04f, 0.06f}, {50, 70, 84, Glass}, 0);
    for (float s : {-1.0f, 1.0f}) for (int i = 0; i < 3; ++i) { const float a = 0.25f * static_cast<float>(i); b.tube({0.12f - 0.05f * static_cast<float>(i), 0.2f, s * 0.24f}, {0.12f - 0.05f * static_cast<float>(i) + 0.06f * std::cos(a), 0.245f, s * (0.24f + 0.06f)}, 0.016f, 0.016f, kGun, 8); }
    b.box({-0.39f, 0.05f, 0}, {0.12f, 0.16f, 0.36f}, kTanDark, 0.012f);
}

// ---------------------------------------------------------------- oil pumping station, 2 x 2

void oilPump(Builder& b) {
    b.slab({0, -0.7f, 0}, {1.84f, 0.72f, 1.84f}, dye(kPad, 172, 158, 128), {186, 166, 126, Sand}, 0.02f);
    b.box({-0.12f, 0, -0.18f}, {1.36f, 0.1f, 0.44f}, kConcrete, 0.012f);
    b.enter({0, 0, -0.18f});
    // Skid and Samson post
    for (float s : {-1.0f, 1.0f}) { b.box({-0.15f, 0.1f, s * 0.13f}, {1.2f, 0.045f, 0.04f}, kTeam, 0.005f); b.beam({0.18f, 0.12f, s * 0.15f}, {0, 0.93f, s * 0.045f}, 0.038f, kTeam); b.beam({-0.2f, 0.12f, s * 0.15f}, {0, 0.93f, s * 0.045f}, 0.038f, kTeam); }
    for (float y : {0.38f, 0.64f}) { const float k = (y - 0.12f) / 0.81f, z = 0.15f - 0.105f * k; b.beam({0.18f * (1 - k), y, -z}, {0.18f * (1 - k), y, z}, 0.022f, kTeam); b.beam({0.18f * (1 - k), y, z}, {-0.2f * (1 - k), y, z}, 0.02f, kTeam); b.beam({0.18f * (1 - k), y, -z}, {-0.2f * (1 - k), y, -z}, 0.02f, kTeam); }
    b.ladder({-0.14f, 0.14f, 0.13f}, 0.72f, 0, kYellow);
    b.tube({0, 0.95f, -0.08f}, {0, 0.95f, 0.08f}, 0.035f, 0.035f, kSteelDark, 12);
    // Walking beam and horsehead, rocking about the post
    const float rate = 1.9f, swing = 0.21f;
    b.motion(0, 0.95f, rate, swing);
    b.box({0.0f, 0.925f, 0}, {1.22f, 0.1f, 0.05f}, kTeam, 0.006f);
    for (float y : {0.918f, 1.018f}) b.box({0.0f, y, 0}, {1.22f, 0.016f, 0.1f}, kTeam, 0.003f);
    b.hull({{0.56f, 0.8f}, {0.66f, 0.68f}, {0.72f, 0.76f}, {0.75f, 0.9f}, {0.745f, 1.05f}, {0.69f, 1.16f}, {0.56f, 1.06f}}, 0.055f, {222, 170, 40, Painted});
    for (float z : {-0.022f, 0.022f}) b.beam({0.735f, 0.78f, z}, {0.735f, 0.4f, z}, 0.007f, kBlack);
    b.box({0.735f, 0.38f, 0}, {0.05f, 0.022f, 0.1f}, kSteelDark, 0.003f);
    b.box({-0.58f, 0.9f, 0}, {0.07f, 0.05f, 0.3f}, kSteelDark, 0.006f);
    for (float s : {-1.0f, 1.0f}) b.beam({-0.58f, 0.92f, s * 0.14f}, {-0.52f, 0.36f, s * 0.14f}, 0.024f, kTeam);
    b.still();
    b.tube({0.735f, 0.1f, 0}, {0.735f, 0.42f, 0}, 0.009f, 0.009f, kSteel, 8);  // polished rod
    // Gearbox, cranks with counterweights, motor
    b.box({-0.52f, 0.14f, 0}, {0.24f, 0.24f, 0.18f}, {90, 100, 104, Steel}, 0.014f);
    b.motion(-0.52f, 0.31f, rate);
    for (float s : {-1.0f, 1.0f}) {
        b.enter({-0.52f, 0.31f, s * 0.115f});
        b.box({0, -0.27f, 0}, {0.075f, 0.36f, 0.028f}, kSteelDark, 0.006f);
        b.hull({{-0.12f, -0.29f}, {0.12f, -0.29f}, {0.14f, -0.17f}, {0.05f, -0.1f}, {-0.05f, -0.1f}, {-0.14f, -0.17f}}, 0.024f, kRed);
        b.leave();
    }
    b.still();
    b.box({-0.92f, 0.1f, 0}, {0.2f, 0.05f, 0.2f}, kSteelDark, 0.006f);
    b.tube({-1.01f, 0.225f, 0}, {-0.83f, 0.225f, 0}, 0.075f, 0.075f, {70, 110, 146, Louver}, 16);
    b.tube({-0.84f, 0.225f, 0.0f}, {-0.8f, 0.225f, 0}, 0.05f, 0.05f, kSteelDark, 12);
    b.box({-0.72f, 0.18f, 0.02f}, {0.22f, 0.12f, 0.045f}, kYellow, 0.01f);
    b.leave();
    // Wellhead: valves stacked over the casing, flow line to the tank
    const Paint valve{190, 52, 38, Painted};
    b.enter({0.735f, 0, -0.18f});
    b.tube({0, 0, 0}, {0, 0.05f, 0}, 0.13f, 0.13f, kConcreteDark, 16);
    b.tube({0, 0.04f, 0}, {0, 0.26f, 0}, 0.032f, 0.028f, kSteelDark, 12);
    for (float y : {0.08f, 0.16f, 0.23f}) b.tube({0, y, 0}, {0, y + 0.018f, 0}, 0.058f, 0.058f, kSteel, 12);
    for (float s : {-1.0f, 1.0f}) { b.tube({0, 0.125f, 0}, {0, 0.125f, s * 0.13f}, 0.02f, 0.02f, kSteelDark, 8); b.tube({0, 0.125f, s * 0.13f}, {0, 0.125f, s * 0.145f}, 0.036f, 0.036f, valve, 12); }
    b.leave();
    b.pipe({{0.735f, 0.125f, -0.04f}, {0.735f, 0.06f, 0.1f}, {0.735f, 0.06f, 0.45f}, {0.5f, 0.06f, 0.45f}}, 0.022f, kRustPipe, 8);
    // Storage tank with the team band, loading arm for tankers, separator, control cabinet
    b.storageTank({0.22f, 0.01f, 0.52f}, 0.3f, 0.52f, {214, 208, 192, Steel}, kTeam);
    b.tube({-0.72f, 0.17f, 0.42f}, {-0.3f, 0.17f, 0.42f}, 0.085f, 0.085f, kWhite, 16);
    for (float x : {-0.72f, -0.3f}) b.ball({x, 0.17f, 0.42f}, 0.085f, kWhite, 12);
    for (float x : {-0.64f, -0.38f}) b.box({x, 0, 0.42f}, {0.035f, 0.11f, 0.13f}, kConcreteDark, 0.004f);
    b.pipe({{-0.2f, 0.17f, 0.42f}, {-0.12f, 0.17f, 0.42f}, {-0.12f, 0.1f, 0.42f}, {-0.06f, 0.1f, 0.45f}}, 0.018f, kRustPipe, 8);
    b.pipe({{-0.51f, 0.25f, 0.42f}, {-0.51f, 0.33f, 0.42f}, {-0.51f, 0.33f, 0.1f}}, 0.014f, kRustPipe, 8);
    b.pipe({{-0.12f, 0.06f, 0.72f}, {-0.3f, 0.06f, 0.78f}, {-0.3f, 0.36f, 0.78f}, {-0.3f, 0.36f, 0.9f}, {-0.3f, 0.26f, 0.92f}}, 0.02f, kYellow, 8);
    b.box({-0.78f, 0, 0.74f}, {0.16f, 0.24f, 0.12f}, {196, 198, 190, Louver}, 0.008f);
    b.ball({-0.78f, 0.27f, 0.74f}, 0.016f, kBeacon, 8);
    b.lamp({0.8f, 0, 0.8f}, 0.5f);
    // Oil stains and a chain-link fence behind
    for (const Vector3 p : {Vector3{0.6f, 0.16f, 0.12f}, Vector3{0.75f, 0.12f, 0.3f}, Vector3{-0.3f, 0.13f, 0.86f}}) b.tube({p.x, 0, p.z}, {p.x, 0.022f, p.z}, p.y, p.y, {44, 36, 30, Painted}, 14);
    b.fence({{-0.88f, 0, 0.6f}, {-0.88f, 0, -0.88f}, {0.88f, 0, -0.88f}, {0.88f, 0, 0.6f}}, 0.2f);
}

// ---------------------------------------------------------------- refinery, 4 x 3

void column(Builder& b, float x, float z, float r, float h, Paint c) {
    b.tube({x, kPadTop, z}, {x, 0.16f, z}, r * 1.25f, r * 1.15f, kConcreteDark, 20);
    b.tube({x, 0.16f, z}, {x, h, z}, r, r, c, 20, false);
    b.ball({x, h, z}, r, c, 20, 0.6f, true);
    const int decks = static_cast<int>(h / 0.42f);
    for (int i = 1; i <= decks; ++i) {
        const float y = h * static_cast<float>(i) / (static_cast<float>(decks) + 0.25f);
        b.tube({x, y, z}, {x, y + 0.014f, z}, r + 0.085f, r + 0.085f, kSteelDark, 16);
        for (int k = 0; k < 10; ++k) {
            const float a = 0.63f * static_cast<float>(k), a2 = 0.63f * static_cast<float>(k + 1), q = r + 0.08f;
            b.beam({x + std::cos(a) * q, y, z + std::sin(a) * q}, {x + std::cos(a) * q, y + 0.085f, z + std::sin(a) * q}, 0.006f, kYellow);
            b.beam({x + std::cos(a) * q, y + 0.085f, z + std::sin(a) * q}, {x + std::cos(a2) * q, y + 0.085f, z + std::sin(a2) * q}, 0.006f, kYellow);
        }
        b.tube({x, y - 0.1f, z}, {x, y - 0.085f, z}, r * 1.05f, r * 1.05f, kSteelDark, 20, false);
    }
    b.ladder({x + r + 0.03f, 0.16f, z}, h - 0.2f, 0, kYellow);
    b.pipe({{x, h + r * 0.55f, z}, {x, h + r * 0.55f + 0.07f, z}, {x - r - 0.05f, h + r * 0.55f + 0.07f, z}, {x - r - 0.05f, 0.4f, z}}, 0.024f, kSteel, 8);
}

void refinery(Builder& b) {
    pad(b, 4, 3);
    column(b, -1.5f, -0.95f, 0.15f, 1.85f, kSteel);
    column(b, -0.98f, -1.0f, 0.115f, 1.5f, {206, 204, 196, Steel});
    column(b, -0.55f, -0.95f, 0.17f, 1.2f, kSteel);
    b.tube({-1.5f, 1.55f, -0.95f}, {-1.5f, 1.68f, -0.95f}, 0.155f, 0.155f, kTeam, 20, false);
    b.tube({-0.55f, 0.95f, -0.95f}, {-0.55f, 1.07f, -0.95f}, 0.175f, 0.175f, kTeam, 20, false);
    // Furnace with its stack
    b.box({0.05f, 0.16f, -0.95f}, {0.55f, 0.36f, 0.42f}, {164, 158, 148, Armour}, 0.012f);
    for (float x : {-0.17f, 0.27f}) for (float z : {-1.1f, -0.8f}) b.beam({x, kPadTop, z}, {x, 0.17f, z}, 0.035f, kSteelDark);
    b.loft({{-0.2f, -1.12f}, {0.3f, -1.12f}, {0.3f, -0.78f}, {-0.2f, -0.78f}}, {{-0.03f, -1.02f}, {0.13f, -1.02f}, {0.13f, -0.88f}, {-0.03f, -0.88f}}, 0.52f, 0.72f, kSteelDark, kSteelDark);
    b.tube({0.05f, 0.7f, -0.95f}, {0.05f, 1.42f, -0.95f}, 0.068f, 0.058f, kSteel, 16);
    for (float y : {1.18f, 1.32f}) b.tube({0.05f, y, -0.95f}, {0.05f, y + 0.07f, -0.95f}, 0.064f, 0.063f, kRed, 16, false);
    // Pipe rack across the plant
    for (int i = 0; i < 7; ++i) {
        const float x = -1.7f + 0.36f * static_cast<float>(i);
        for (float z : {-0.58f, -0.34f}) b.beam({x, kPadTop, z}, {x, 0.52f, z}, 0.026f, kSteelDark);
        for (float y : {0.36f, 0.51f}) b.beam({x, y, -0.6f}, {x, y, -0.32f}, 0.024f, kSteelDark);
    }
    const Paint pipes[] = {kSteel, kRustPipe, kYellow, kSteel, {96, 132, 96, Painted}};
    for (int i = 0; i < 5; ++i) {
        const float z = -0.565f + 0.052f * static_cast<float>(i);
        b.tube({-1.78f, 0.542f, z}, {0.55f, 0.542f, z}, 0.02f, 0.02f, pipes[i], 8);
        if (i % 2 == 0) b.tube({-1.78f, 0.392f, z}, {0.55f, 0.392f, z}, 0.022f, 0.022f, pipes[(i + 1) % 5], 8);
    }
    b.pipe({{-1.5f, 0.42f, -0.8f}, {-1.5f, 0.42f, -0.62f}, {-1.5f, 0.52f, -0.56f}}, 0.022f, kSteel, 8);
    b.pipe({{-0.98f, 0.35f, -0.88f}, {-0.98f, 0.35f, -0.66f}, {-0.98f, 0.52f, -0.5f}}, 0.02f, kRustPipe, 8);
    b.pipe({{-0.55f, 0.42f, -0.78f}, {-0.55f, 0.42f, -0.62f}, {-0.55f, 0.52f, -0.46f}}, 0.022f, kSteel, 8);
    b.pipe({{0.05f, 0.35f, -0.74f}, {0.05f, 0.35f, -0.62f}, {0.05f, 0.52f, -0.4f}}, 0.022f, kYellow, 8);
    // Heat exchangers under the rack
    for (int i = 0; i < 3; ++i) {
        const float x = -1.42f + 0.52f * static_cast<float>(i);
        for (float y : {0.15f, 0.27f}) { b.tube({x - 0.17f, y, -0.18f}, {x + 0.17f, y, -0.18f}, 0.05f, 0.05f, kWhite, 14); b.tube({x + 0.14f, y, -0.18f}, {x + 0.17f, y, -0.18f}, 0.062f, 0.062f, kSteelDark, 14); }
        for (float s : {-0.1f, 0.1f}) b.box({x + s, kPadTop, -0.18f}, {0.03f, 0.26f, 0.11f}, kConcreteDark, 0.003f);
    }
    // Product tanks behind a bund wall, sphere for gas
    b.storageTank({0.98f, kPadTop, -0.92f}, 0.34f, 0.58f, {218, 214, 202, Steel}, kTeam);
    b.storageTank({1.62f, kPadTop, -0.42f}, 0.27f, 0.48f, {218, 214, 202, Steel}, kTeam);
    b.ball({0.95f, 0.38f, -0.12f}, 0.25f, {232, 230, 222, Painted}, 22);
    for (int i = 0; i < 6; ++i) { const float a = PI / 3 * static_cast<float>(i); b.beam({0.95f + std::cos(a) * 0.24f, kPadTop, -0.12f + std::sin(a) * 0.24f}, {0.95f + std::cos(a) * 0.23f, 0.38f, -0.12f + std::sin(a) * 0.23f}, 0.024f, kSteelDark); }
    b.box({1.88f, kPadTop, -0.62f}, {0.03f, 0.1f, 1.5f}, kConcrete, 0.004f);
    b.box({1.24f, kPadTop, -1.38f}, {1.3f, 0.1f, 0.03f}, kConcrete, 0.004f);
    // Flare stack
    b.lattice({1.72f, kPadTop, -1.2f}, 1.75f, 0.2f, 0.07f, 9, 0.014f, {190, 60, 44, Painted});
    b.tube({1.72f, kPadTop, -1.2f}, {1.72f, 1.92f, -1.2f}, 0.022f, 0.022f, kSteelDark, 10);
    b.tube({1.72f, 1.88f, -1.2f}, {1.72f, 1.95f, -1.2f}, 0.036f, 0.042f, kSteelDark, 12);
    b.pipe({{1.72f, 0.14f, -1.18f}, {1.72f, 0.14f, -0.9f}, {1.4f, 0.14f, -0.72f}}, 0.022f, kRustPipe, 8);
    // Control building
    b.walls({1.35f, kPadTop, 0.55f}, {0.85f, 0.42f, 0.5f}, Office, kWallPale, 2, 0.15f, own(kRoofPale), 0.05f);
    b.box({1.35f, 0.425f, 0.55f}, {0.89f, 0.045f, 0.54f}, kTeam, 0.005f);
    door(b, 1.35f, kPadTop, 0.805f, 0.12f, 0.2f);
    roofClutter(b, 1.05f, 1.65f, 0.42f, 0.7f, 0.5f, 51, 4);
    // Loading bay for tankers on the +Z side
    for (float x : {-1.5f, -0.65f, 0.2f}) for (float z : {0.42f, 1.0f}) { b.box({x, kPadTop, z}, {0.09f, 0.06f, 0.09f}, kConcrete, 0.006f); b.beam({x, 0.1f, z}, {x, 0.72f, z}, 0.034f, kSteelDark); }
    b.box({-0.65f, 0.71f, 0.71f}, {1.95f, 0.05f, 0.82f}, own(kSheet), 0.006f);
    b.box({-0.65f, 0.69f, 1.125f}, {1.97f, 0.09f, 0.03f}, kTeam, 0.004f);
    for (float x : {-1.08f, -0.22f}) {
        b.box({x, kPadTop, 0.56f}, {0.1f, 0.24f, 0.1f}, kWhite, 0.008f);
        b.box({x, 0.24f, 0.612f}, {0.07f, 0.04f, 0.006f}, {40, 60, 70, Glass}, 0);
        b.pipe({{x, 0.3f, 0.56f}, {x, 0.52f, 0.56f}, {x, 0.52f, 0.8f}, {x, 0.4f, 0.85f}}, 0.018f, kRed, 8);
        for (float s : {-0.3f, 0.3f}) line(b, x + s, 0.95f, 0.018f, 0.75f, kYellow);
    }
    b.pipe({{0.2f, 0.62f, 0.45f}, {0.2f, 0.62f, -0.3f}, {0.2f, 0.52f, -0.36f}}, 0.022f, kRustPipe, 8);
    for (float x : {0.55f, -1.78f}) b.lamp({x, kPadTop, 1.25f}, 0.55f);
    for (int i = 0; i < 4; ++i) b.barrel({0.52f + 0.09f * static_cast<float>(i % 2), kPadTop, 0.5f + 0.1f * static_cast<float>(i / 2)}, i % 2 ? kRed : Paint{70, 96, 120, Painted});
}

}  // namespace

const std::vector<ModelPlan>& structurePlans() {
    static const std::vector<ModelPlan> plans = {
        {hq, nullptr, 0, 0, 3.0f, {}},
        {power, nullptr, 0, 0, 1.2f, {{{-0.47f, 1.12f, -0.47f}, Vent::Steam}, {{-0.47f, 1.05f, 0.45f}, Vent::Steam}}},
        {barracks, nullptr, 0, 0, 1.1f, {}},
        {factory, nullptr, 0, 0, 1.75f, {{{1.45f, 1.78f, -0.05f}, Vent::Smoke}}},
        {logistics, nullptr, 0, 0, 1.2f, {}},
        {radar, radarHead, 0, 1.15f, 1.9f, {}},
        {research, nullptr, 0, 0, 1.25f, {}},
        {repair, nullptr, 0, 0, 1.1f, {}},
        {turret, turretHead, 0, 0.55f, 1.0f, {}, {1.1f, 0.705f}},
        {oilPump, nullptr, 0, 0, 1.2f, {}},
        {refinery, nullptr, 0, 0, 2.0f, {{{1.72f, 1.97f, -1.2f}, Vent::Flame}, {{0.05f, 1.44f, -0.95f}, Vent::Steam}}},
        airbasePlan(), samPlan(),
        {shipyard, nullptr, 0, 0, 2.0f, {{{-1.55f, 1.0f, -1.55f}, Vent::Smoke}}},
    };
    return plans;
}
