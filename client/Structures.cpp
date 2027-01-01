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

void jack(Builder& b) {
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
}

void oilPump(Builder& b) {
    b.slab({0, -0.7f, 0}, {1.84f, 0.72f, 1.84f}, dye(kPad, 172, 158, 128), {186, 166, 126, Sand}, 0.02f);
    jack(b);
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

// Complete structures for the command, infantry, research and industry rows.
// All levels share the sidewalk, +Z entrance and the original lot dimensions.
namespace campus {
constexpr Paint frame{52,62,77,Steel}, stone{213,207,192,Concrete}, alloy{214,224,229,Armour};
constexpr Paint blue{58,121,161,Glass}, ice{70,200,248,Glass,64}, gold{220,161,70,Painted};
constexpr Paint dark{32,42,54,Louver}, sapphire{36,92,151,Glass};

void block(Builder& b, float x, float z, float w, float d, float top, int level, float y=.06f) {
    b.enter({x,y,z});
    const float h=top-y, a=w/2, c=d/2;
    const Paint trim=level>=5?alloy:stone;
    b.slab({0,0,0},{w,.10f,d},frame,kConcreteDark,.015f);
    b.walls({0,.09f,0},{w-.05f,h-.17f,d-.05f},level>=3?Office:Facade,
            level>=4?blue:kWallPale,h>.96f?3:h>.6f?2:1,.22f,frame,0);
    for (float s : {-1.f,1.f}) for (float t : {-1.f,1.f})
        b.box({s*(a-.055f),.04f,t*(c-.055f)},{.116f,h-.07f,.116f},trim,.014f);
    b.slab({0,h-.08f,0},{w+.03f,.08f,d+.03f},trim,frame,.012f);
    b.box({0,h-.019f,0},{w-.14f,.025f,d-.14f},level>=5?kSteelDark:kRoof,.005f);
    b.box({0,h-.135f,c-.016f},{w-.16f,.046f,.036f},level>=6?ice:kTeam,0);
    if (!b.coarse) {
        for (float s : {-1.f,1.f}) {
            b.box({0,h,s*(c-.025f)},{w,.032f,.045f},trim,0);
            b.box({s*(a-.025f),h,0},{.045f,.032f,d-.064f},trim,0);
            b.box({s*(a-.015f),h-.123f,0},{.03f,.031f,d-.14f},kTeam,0);
        }
        for (float i=.32f;i<d-.13f;i+=.32f) for (float s : {-1.f,1.f})
            b.box({s*(a-.02f),.08f,i-c},{.048f,h-.14f,.035f},frame,0);
    }
    b.leave();
}

void shed(Builder& b, float w, float depth, float h, float z, bool cloth) {
    b.enter({0,.06f,z});
    const float x=w/2, f=depth/2;
    b.hull({{-x,0},{x,0},{x,h},{0,h+.22f},{-x,h}},f,cloth?kCanvas:kSheetTan);
    for (float s : {-1.f,1.f}) {
        const Vector3 a{0,h+.23f,-f-.04f}, c{s*(x+.05f),h,-f-.04f};
        b.sheet(a,c,{c.x,c.y,f+.04f},{0,a.y,f+.04f},cloth?Paint{194,176,132,Cloth}:kSheet);
        for (int i=0;i<=4;i++) {
            const float at=-f+i*depth/4;
            b.beam({0,a.y+.01f,at},{c.x,c.y+.01f,at},.029f,cloth?stone:frame);
            b.beam({s*x,h,at},{s*(x+(cloth?.14f:0)),0,at},.021f,frame);
        }
        b.box({s*x,h*.52f,0},{.02f,.125f,depth*.66f},dark,0);
    }
    b.box({0,0,f+.012f},{w*.45f,h*.84f,.031f},dark,0);
    b.box({0,h*.89f,f+.024f},{.33f,.048f,.026f},kTeam,0);
    b.leave();
}

void stores(Builder& b,float x,float z) {
    for (int i=0;i<3;i++) {
        const float dx=x+(i==1?.13f:-.13f), y=i==2?.225f:.06f;
        b.box({dx,y,z},{.245f,.165f,.24f},kCanvas,.009f);
        if (!b.coarse) for (float s : {-.07f,.07f})
            b.box({dx+s,y,z},{.02f,.17f,.246f},kTanDark,0);
    }
}

// A faceted observation dome with a raised network of meridians.
void globe(Builder& b,Vector3 centre,float r,bool full,Paint glass) {
    b.enter(centre);
    b.ball({0,0,0},r,glass,24,1,!full);
    const int n=b.coarse?8:12;
    const auto point=[&](int i,int j) {
        const float u=2*PI*i/n,v=PI*j/12, q=r*1.027f;
        return Vector3{q*std::cos(u)*std::cos(v),q*std::sin(v),q*std::sin(u)*std::cos(v)};
    };
    for (int i=0;i<n;i++) for (int j=full?-6:0;j<6;j+=2) {
        const Paint c=full?ice:alloy;
        b.beam(point(i,j),point(i,j+2),.018f,c);
        if (j>-6) b.beam(point(i,j),point(i+1,j),.019f,c);
        if (!b.coarse && !full && j<4) b.beam(point(i,j),point(i+1,j+2),.012f,alloy);
    }
    b.leave();
}

void rib(Builder& b,float x,float z,float h,float lean) {
    const float side=x<0?-1.f:1.f;
    const Vector3 foot{x,.07f,z}, elbow{x-lean*side,h*.78f,z-.12f};
    b.beam(foot,elbow,.155f,alloy);
    b.box({elbow.x,elbow.y-.09f,elbow.z},{.19f,.18f,.19f},alloy,.022f);
    b.box({elbow.x-side*.13f,h-.12f,z-.43f},{.17f,.16f,.18f},frame,.018f);
    b.beam(elbow,{elbow.x-side*.13f,h,z-.43f},.15f,alloy);
    b.beam({x,.14f,z+.081f},{elbow.x,elbow.y,z-.04f},.039f,ice);
    b.box({x,.06f,z},{.23f,.19f,.26f},frame,.03f);
    b.box({x,.23f,z},{.237f,.036f,.265f},gold,0);
}

void watch(Builder& b,float x,float z,float h) {
    b.enter({x,0,z});
    b.tube({0,.06f,0},{0,h-.24f,0},.225f,.153f,stone,8);
    b.tube({0,h-.26f,0},{0,h-.17f,0},.19f,.285f,frame,8);
    b.tube({0,h-.17f,0},{0,h,0},.244f,.255f,blue,8);
    b.tube({0,h,0},{0,h+.065f,0},.286f,.25f,alloy,8);
    b.tube({0,h-.19f,0},{0,h-.16f,0},.265f,.265f,kTeam,8);
    antenna(b,{0,h+.06f,0},.29f);
    b.leave();
}

void command(Builder& b,int l) {
    pad(b,4,4);
    line(b,0,1.08f,.84f,1.64f,kConcreteDark);
    if (l==1) {
        block(b,0,-.29f,2.47f,1.82f,.89f,l);
        gate(b,0,.62f,.65f,.5f,kSteelDark);
        mast(b,{-.72f,.89f,-.76f},.95f,.19f);
        b.dish({.62f,.89f,.06f},.35f,1.05f,.68f);
        stores(b,-1.35f,1.12f);
        b.sandbags({.64f,.06f,1.48f},{1.63f,.06f,1.48f},3);
        return;
    }
    const float top[]={0,0,1.21f,1.4f,1.67f,1.92f,2.13f,2.18f};
    const float h=top[l];
    if (l<=3) {
        block(b,0,-.25f,3,1.88f,.87f,l);
        block(b,l==2?0:.42f,-.39f,l==2?1.57f:1.75f,1.24f,h,l,.87f);
        if (l==3) {
            block(b,-.83f,.44f,1.03f,1.04f,1.05f,l);
            globe(b,{-.89f,1.05f,.36f},.35f,false,kSteel);
        } else waterTank(b,{-1.19f,.87f,-.64f},1.3f);
        gate(b,.25f,.7f,.54f,.4f,frame);
        b.sandbags({.75f,.06f,1.54f},{1.63f,.06f,1.54f},3);
    } else {
        const float front=l==7?.23f:.73f;
        block(b,0,front-1,1.46f,2,h,l);
        b.box({0,.08f,front},{.93f,h-.24f,.09f},sapphire,.02f);
        for (int i=1;i<5;i++) b.box({0,.12f+i*(h-.31f)/5,front+.052f},{.92f,.025f,.035f},frame,0);
        for (float s : {-1.f,1.f}) {
            const float wh=l==4?.92f:l==5?1.20f:1.39f;
            block(b,s*1.09f,-.49f,.83f,1.76f,wh,l);
            b.cooler({s*1.13f,wh,-.86f},1.54f);
            if (l>=5) watch(b,s*1.53f,.96f,l==7?1.86f:1.5f);
            else antenna(b,{s*1.18f,wh,-.03f},.54f);
            if (l>=6) rib(b,s*.89f,front+.23f,h+.11f,.26f);
            else b.box({s*.57f,.06f,front+.06f},{.145f,h,.18f},stone,.03f);
            b.box({s*1.09f,wh*.35f,.408f},{.21f,.49f,.034f},kTeam,0);
            if (l==5) for (int i=0;i<3;i++)
                b.beam({0,h-.3f-i*.075f,front+.12f},{s*(.59f-i*.1f),h-.11f-i*.11f,front+.12f},.061f,gold);
        }
        door(b,0,.06f,front+.07f,.42f,.43f);
        b.box({0,.54f,front+.15f},{.75f,.07f,.35f},l==7?ice:gold,.015f);
        if (l==7) {
            // Frame the central spire and the two observation towers.
            for (float s : {-1.f,1.f}) {
                b.beam({s*1.5f,1.06f,.95f},{s*1.18f,1.1f,.24f},.14f,frame);
                b.beam({s*.78f,1.74f,-.32f},{s*.44f,h+.31f,-.56f},.14f,alloy);
                b.beam({s*.69f,1.95f,-.17f},{s*.36f,h+.34f,-.56f},.034f,ice);
                b.box({s*.4f,.14f,front+.06f},{.026f,1.76f,.032f},gold,0);
                b.box({s*1.1f,.18f,.41f},{.35f,.06f,.06f},gold,0);
            }
            b.tube({0,h,-.53f},{0,h+.074f,-.53f},.47f,.39f,frame,16);
            b.tube({0,h+.073f,-.53f},{0,h+.106f,-.53f},.37f,.37f,gold,16);
            b.tube({0,.065f,1.12f},{0,.135f,1.12f},.65f,.61f,frame,28);
            b.tube({0,.135f,1.12f},{0,.15f,1.12f},.49f,.49f,ice,28);
            b.tube({0,.15f,1.12f},{0,.16f,1.12f},.44f,.44f,sapphire,28);
            b.tube({0,.155f,1.12f},{0,.39f,1.12f},.071f,.015f,ice,12);
            b.tube({0,h,-.53f},{0,h+.94f,-.53f},.29f,.014f,ice,6);
            for (float s : {-1.f,1.f})
                b.tube({s*.33f,h,-.53f},{s*.23f,h+.69f,-.53f},.125f,.01f,alloy,5);
        }
    }
    if (l<7) flagpole(b,.14f,h,-.47f,.64f);
    for (float s : {-1.f,1.f}) {
        line(b,s*.59f,1.38f,.04f,.86f,kWhite);
        b.lamp({s*.99f,.06f,1.6f},.47f);
        if (l>=4) {
            b.box({s*1.42f,.065f,1.57f},{.58f,.1f,.32f},stone,.012f);
            b.box({s*1.42f,.155f,1.57f},{.51f,.13f,.26f},{83,113,69,Cloth},.045f);
        }
    }
}

void infantry(Builder& b,int l) {
    pad(b,3,2);
    if (l==1) {
        shed(b,1.36f,1.19f,.43f,-.12f,true);
        for (float s : {-1.f,1.f}) stores(b,s*1.08f,.41f);
        flagpole(b,-1.14f,.06f,-.61f,.78f);
        return;
    }
    const float top[]={0,0,.73f,.91f,1.18f,1.34f,1.02f,1.14f};
    const float h=top[l], low=l<4?.53f:l==4?.78f:.87f;
    block(b,-.36f,-.16f,1.67f,1.13f,low,l);
    block(b,.83f,-.33f,.74f,.94f,h,l);
    door(b,-.26f,.06f,.41f,.29f,.31f);
    if (l==2) {
        b.box({.84f,.4f,.26f},{.64f,.05f,.4f},kSheetTan,.009f);
        waterTank(b,{-.93f,low,-.39f},1);
    }
    if (l==3 || l==4) {
        block(b,.83f,-.3f,.59f,.75f,h+.31f,l,h);
        antenna(b,{-.74f,low,-.36f},.49f);
        if (l==4) for(int i=0;i<6;i++) {
            line(b,.47f+i*.13f,.5f,.048f,.41f,kWhite);
            b.tube({.47f+i*.13f,.06f,.68f},{.47f+i*.13f,.14f,.68f},.024f,.02f,kYellow,6);
        }
    }
    if (l>=5) {
        block(b,-.96f,.34f,.53f,.65f,1.01f,l);
        for (float x : {-.96f,.81f})
            b.box({x,.35f,x<0?.68f:.16f},{.16f,.51f,.029f},kTeam,0);
        if (l==5) block(b,.83f,-.31f,.82f,.88f,h+.32f,l,h);
        if (l==6) {
            b.dish({-.28f,low,-.1f},.34f,1.1f,.82f);
            for (float x : {.69f,.91f}) b.tube({x,h,-.26f},{x,h+.63f,-.26f},.069f,.01f,alloy,6);
        }
        if (l==7) for (float x : {-.26f,.02f,.3f})
            b.tube({x,low,-.28f},{x,low+(x==.02f?.97f:.72f),-.28f},.15f,.017f,alloy,5);
        if (l>=6) for(float s : {-1.f,1.f}) {
            rib(b,s*1.24f,.57f,1.21f,.17f);
            rib(b,s*.51f,.59f,1.02f,.08f);
        }
    }
    b.cooler({-.97f,low,-.24f},1.13f);
    if(l>=3) b.box({-.26f,.43f,.48f},{.57f,.054f,.19f},l>=6?alloy:stone,.01f);
    if(l<=5) flagpole(b,1.26f,.06f,.29f,.74f);
}

void laboratory(Builder& b,int l) {
    pad(b,3,3);
    if(l==1) {
        shed(b,1.47f,1.78f,.53f,-.14f,false);
        b.dish({0,.8f,-.52f},.26f,.96f,.77f);
        for(float s : {-1.f,1.f}) stores(b,s*1.06f,.71f);
        return;
    }
    const float h=l<4?.69f:l==4?.92f:1.01f;
    const float x=l<=3?-.37f:l==4?.31f:0;
    block(b,x,-.06f,1.68f,1.71f,h,l);
    gate(b,x,.8f,.39f,.39f,frame);
    if(l>=4) {
        for (float s : {-1.f,1.f}) {
            b.box({x+s*.48f,.13f,.798f},{.29f,h-.28f,.045f},sapphire,.018f);
            b.box({x+s*.48f,.49f,.829f},{.29f,.029f,.02f},alloy,0);
            b.box({x+s*.33f,.06f,.85f},{.067f,h-.08f,.1f},stone,.011f);
            b.box({s*.77f,.06f,1.18f},{.38f,.097f,.25f},kConcrete,.01f);
            b.box({s*.77f,.156f,1.18f},{.34f,.08f,.212f},{84,115,69,Cloth},.019f);
        }
        b.box({x,.56f,.92f},{.72f,.064f,.35f},frame,.01f);
        b.box({x,.57f,1.10f},{.68f,.025f,.02f},l==4?kLamp:ice,0);
    }
    if (l<=4) {
        const float q=l==4?-.92f:.89f;
        block(b,q,-.38f,.73f,1.46f,h+.37f,l);
        antenna(b,{q,h+.37f,-.51f},.38f);
    } else {
        for(float s : {-1.f,1.f}) {
            block(b,s*1.02f,-.45f,.54f,1.55f,l==6?1.34f:1.11f,l);
            if(l>=6) rib(b,s*1.24f,.79f,l==6?1.55f:1.98f,.19f);
            antenna(b,{s*1.01f,l==6?1.34f:1.11f,-.67f},.47f);
        }
    }
    b.tube({x,h,-.11f},{x,h+.12f,-.11f},.66f,.59f,frame,20);
    if (l==2) b.ball({x,h+.12f,-.11f},.42f,kSteel,20,1,true);
    if (l==3 || l==6) {
        b.dish({x,h+.12f,-.11f},l==3?.54f:.66f,1.09f,.73f);
        if (l==6) for(int i=0;i<24;i++) {
            const auto at=[&](int j) {
                float a=j*PI/12;
                return Vector3{.75f*std::cos(a),h+.79f+.47f*std::sin(a),-.11f+.56f*std::sin(a)};
            };
            b.beam(at(i),at(i+1),.044f,ice);
        }
    }
    if (l==4 || l==5) globe(b,{x,h+.12f,-.11f},l==4?.54f:.64f,false,l==4?kGlass:sapphire);
    if (l==7) {
        b.tube({x,h+.12f,-.11f},{x,h+.21f,-.11f},.51f,.34f,ice,24);
        globe(b,{x,h+.76f,-.11f},.59f,true,sapphire);
    }
    for (float s : {-1.f,1.f}) b.lamp({s*1.16f,.06f,1.1f},.44f);
}

void armourPlant(Builder& b,int l) {
    pad(b,4,3);
    const float h=l<=3?.96f:l<=5?1.21f:1.36f;
    if (l==1) {
        shed(b,2.16f,1.76f,.78f,-.28f,false);
        stores(b,-1.48f,.58f);
    } else {
        block(b,-.37f,-.36f,2.49f,1.65f,h,l);
        for(float x : {-.94f,.22f}) {
            gate(b,x,.49f,.82f,.56f,dark);
            for (float s : {-1.f,1.f}) {
                line(b,x+s*.44f,1.01f,.033f,.74f,kYellow);
                b.box({x+s*.31f,.063f,1.f},{.089f,.025f,.74f},frame,0);
            }
        }
        if(l>=3 && l<7) {
            block(b,-.78f,-.46f,1.23f,.94f,h+(l==4?.48f:.33f),l,h);
            b.cooler({-.84f,h+(l==4?.48f:.33f),-.46f},1.53f);
        }
        if (l>=4) {
            block(b,1.26f,-.82f,.77f,.84f,1.17f,l);
            b.box({-.34f,.72f,.56f},{2.27f,.12f,.28f},frame,.022f);
            for (float x : {-1.43f,.74f}) {
                b.box({x,.06f,.97f},{.11f,.85f,.12f},gold);
                b.motion(x,.91f,1.7f,.31f);
                const float dx=x<0?.25f:-.25f;
                b.beam({x,.91f,.97f},{x+dx,1.07f,.97f},.086f,kYellow);
                b.beam({x+dx,1.07f,.97f},{x+1.4f*dx,.87f,.97f},.065f,frame);
                b.still();
            }
        }
        if (l==5 || l==6) {
            block(b,.39f,-.31f,.81f,1.22f,h+(l==6?.66f:.51f),l,h);
            if(l==6) {
                b.truss({-1.54f,1.27f,.79f},{.82f,1.27f,.79f},.16f,9,.023f,gold);
                for(float x : {-1.54f,.82f}) {
                    b.box({x,.06f,.79f},{.077f,1.21f,.083f},frame,.009f);
                    b.beam({x,1.04f,.79f},{x,1.32f,.43f},.055f,gold);
                }
            }
        }
        if(l==7) {
            for (int i=0;i<8;++i) {
                const float a=i*PI/4;
                b.box({.15f+.326f*std::cos(a),h+.27f,-.31f+.326f*std::sin(a)},{.045f,.74f,.045f},frame,0);
            }
            b.tube({.15f,h,-.31f},{.15f,h+.28f,-.31f},.66f,.59f,frame,20);
            b.tube({.15f,h+.27f,-.31f},{.15f,h+.99f,-.31f},.32f,.32f,ice,20);
            for (float dy : {.34f,.91f,1.f})
                b.tube({.15f,h+dy,-.31f},{.15f,h+dy+.054f,-.31f},.39f,.39f,alloy,20);
            for (float x : {-1.62f,.99f}) rib(b,x,.63f,1.72f,.19f);
        }
    }
    for(int i=0;i<(l==7?1:2);++i) {
        float z=-.05f-.38f*i;
        b.tube({1.45f,.06f,z},{1.45f,1.78f,z},.14f,.089f,frame,16);
        for (float y : {1.41f,1.63f}) b.tube({1.45f,y,z},{1.45f,y+.078f,z},.11f,.105f,l>4?ice:gold,16);
    }
    if(l>=2) for(float z : {.51f,1.04f}) {
        if (!b.coarse) b.storageTank({1.38f,.06f,z},.237f,l==2?.59f:.79f,kSteel,kTeam);
        else {
            const float cap=l==2?.65f:.85f;
            b.tube({1.38f,.06f,z},{1.38f,cap,z},.237f,.237f,kSteel,10);
            b.tube({1.38f,cap-.19f,z},{1.38f,cap-.11f,z},.24f,.24f,kTeam,10,false);
        }
    }
    for(float x : {-1.72f,1.75f}) b.lamp({x,.06f,1.17f},.55f);
}
} // namespace campus

}  // namespace

// Scale the motion pivots with the frame so each crank stays on its own axle.
void animateJack(Builder& b, float z, float scale) {
    const size_t first=b.v.size();
    jack(b);
    for (size_t i=first;i<b.v.size();++i) {
        auto& v=b.v[i];
        v.p={v.p.x*scale,.06f+v.p.y*scale,z+(v.p.z+.18f)*scale};
        v.motion.x*=scale;
        v.motion.y=.06f+v.motion.y*scale;
        if (v.c.mask==255) v.c=v.motion.z!=0 ? kYellow:kSteelDark;
    }
}

void parkedTruck(Builder& b, float x, float z) {
    lorry(b,x,z,PI/2,kSheet);
}

void buildCampus(Builder& b,gc::BuildingType t,int level) {
    using T=gc::BuildingType;
    switch (t) {
    case T::Hq: campus::command(b,level); break;
    case T::Research: campus::laboratory(b,level); break;
    case T::Barracks: campus::infantry(b,level); break;
    case T::Factory: campus::armourPlant(b,level); break;
    default: facilityBody(b,t,level); break;
    }
}

const std::vector<ModelPlan>& structurePlans() {
    static const std::vector<ModelPlan> plans = {
        {[](Builder& b) { campus::command(b,1); }, nullptr, 0, 0, 1.89f, {}},
        {power, nullptr, 0, 0, 1.2f, {{{-0.47f, 1.12f, -0.47f}, Vent::Steam}, {{-0.47f, 1.05f, 0.45f}, Vent::Steam}}},
        {[](Builder& b) { campus::infantry(b,1); }, nullptr, 0, 0, .86f, {}},
        {[](Builder& b) { campus::armourPlant(b,1); }, nullptr, 0, 0, 1.78f, {{{1.45f, 1.78f, -0.05f}, Vent::Smoke}}},
        {logistics, nullptr, 0, 0, 1.2f, {}},
        {radar, radarHead, 0, 1.15f, 1.9f, {}},
        {[](Builder& b) { campus::laboratory(b,1); }, nullptr, 0, 0, 1.3f, {}},
        {repair, nullptr, 0, 0, 1.1f, {}},
        {turret, turretHead, 0, 0.55f, 1.0f, {}, {1.1f, 0.705f}},
        {oilPump, nullptr, 0, 0, 1.2f, {}},
        {refinery, nullptr, 0, 0, 2.0f, {{{1.72f, 1.97f, -1.2f}, Vent::Flame}, {{0.05f, 1.44f, -0.95f}, Vent::Steam}}},
        airbasePlan(), samPlan(),
        {shipyard, nullptr, 0, 0, 2.0f, {{{-1.55f, 1.0f, -1.55f}, Vent::Smoke}}},
    };
    return plans;
}
