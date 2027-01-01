// Soldiers and vehicles, all generic designs. Forward is +X; wheels, tracks and legs move with the distance travelled.
#include "Models.h"

namespace {

constexpr Paint kSkin{186, 140, 104, Plaster}, kUniform{232, 212, 168, Cloth, 128}, kVest{168, 150, 108, Cloth}, kBoot{120, 96, 70, Painted}, kOlive{104, 108, 76, Painted}, kDarkGlass{44, 62, 74, Glass};

struct Stance { float aim = 0; bool kneel = false; int weapon = 0; };  // weapon: 0 rifle, 1 machine gun, 2 launcher, 3 spare tube

// One soldier about 0.31 high, standing at the origin and facing +X.
void soldier(Builder& b, float x, float z, float yaw, Stance s) {
    b.enter({x, 0, z}, yaw);
    const float hip = 0.135f, stride = 17.0f;
    for (int i = 0; i < 2; ++i) {
        const float side = i ? 0.021f : -0.021f;
        b.motion(x, hip, (i ? 1.0f : -1.0f) * stride, 0.55f);
        b.tube({0, hip + 0.008f, side}, {0.012f, 0.072f, side * 1.15f}, 0.0205f, 0.0165f, kUniform, 9);
        b.tube({0.012f, 0.076f, side * 1.15f}, {-0.004f, 0.02f, side * 1.2f}, 0.0165f, 0.013f, kUniform, 9);
        b.ball({0.017f, 0.076f, side * 1.15f}, 0.0155f, kVest, 8, 0.9f);
        b.box({0.009f, 0, side * 1.2f}, {0.048f, 0.026f, 0.023f}, kBoot, 0.006f);
    }
    b.still();
    // Hips, torso with vest and pouches, pack
    b.hull({{-0.024f, 0.125f}, {0.024f, 0.125f}, {0.029f, 0.165f}, {-0.027f, 0.165f}}, 0.036f, kUniform);
    b.hull({{-0.026f, 0.155f}, {0.028f, 0.155f}, {0.036f, 0.205f}, {0.028f, 0.24f}, {-0.022f, 0.243f}, {-0.031f, 0.2f}}, 0.043f, kVest, 0.225f, 0.008f);
    for (float k : {-0.024f, 0.0f, 0.024f}) b.box({0.035f, 0.163f, k}, {0.016f, 0.03f, 0.019f}, kCanvas, 0.003f);
    b.box({-0.043f, 0.158f, 0}, {0.032f, 0.078f, 0.066f}, {196, 176, 128, Cloth}, 0.008f);
    b.box({-0.058f, 0.172f, 0}, {0.006f, 0.05f, 0.05f}, kTeam, 0.002f);
    b.tube({-0.043f, 0.245f, -0.032f}, {-0.043f, 0.245f, 0.032f}, 0.012f, 0.012f, kCanvas, 8);
    b.box({-0.002f, 0.21f, 0.048f}, {0.03f, 0.022f, 0.008f}, kTeam, 0.002f);
    b.box({-0.002f, 0.21f, -0.048f}, {0.03f, 0.022f, 0.008f}, kTeam, 0.002f);
    // Head: neck, face, helmet with cover, goggles
    b.tube({0, 0.235f, 0}, {0.002f, 0.262f, 0}, 0.013f, 0.013f, kSkin, 8);
    b.ball({0.004f, 0.276f, 0}, 0.0225f, kSkin, 12, 1.15f);
    b.ball({0.0f, 0.28f, 0}, 0.0305f, kUniform, 14, 0.95f, true);
    b.tube({0, 0.277f, 0}, {0, 0.284f, 0}, 0.0325f, 0.031f, kTeam, 14);
    b.box({0.026f, 0.285f, 0}, {0.012f, 0.012f, 0.036f}, kBlack, 0.004f);
    // Arms and weapon
    const float gy = s.weapon == 2 ? 0.262f : 0.212f;
    const Vector3 grip{0.05f, gy - 0.012f, 0.014f}, fore{0.098f, gy - 0.006f, 0.0f};
    for (int i = 0; i < 2; ++i) {
        const float side = i ? 0.05f : -0.05f;
        const Vector3 shoulder{0, 0.228f, side}, hand = i ? grip : fore, elbow{0.026f, 0.178f, side * 1.25f};
        b.ball(shoulder, 0.0175f, kUniform, 8);
        b.tube(shoulder, elbow, 0.0155f, 0.0135f, kUniform, 8);
        b.ball(elbow, 0.0138f, kUniform, 8);
        b.tube(elbow, hand, 0.0132f, 0.0105f, kUniform, 8);
        b.ball(hand, 0.0118f, kBlack, 8);
    }
    if (s.weapon <= 1) {
        const float l = s.weapon ? 0.05f : 0;
        b.box({0.065f, gy - 0.009f, 0.008f}, {0.075f, 0.021f, 0.012f}, kBlack, 0.002f);
        b.box({0.012f, gy - 0.016f, 0.01f}, {0.042f, 0.026f, 0.011f}, kBlack, 0.003f);
        b.tube({0.1f, gy + 0.003f, 0.006f}, {0.168f + l, gy + 0.004f, 0.002f}, 0.0048f, 0.0042f, kGun, 7);
        b.tube({0.1f, gy + 0.003f, 0.006f}, {0.135f + l, gy + 0.003f, 0.004f}, 0.0088f, 0.0085f, kBlack, 8);
        b.box({0.07f, gy - 0.038f, 0.008f}, {s.weapon ? 0.035f : 0.014f, 0.032f, s.weapon ? 0.03f : 0.009f}, s.weapon ? kOlive : kBlack, 0.002f);
        b.box({0.066f, gy + 0.012f, 0.008f}, {0.032f, 0.013f, 0.011f}, kGun, 0.002f);
    } else {
        b.tube({-0.12f, gy + 0.004f, 0.034f}, {0.19f, gy + 0.012f, 0.028f}, 0.0205f, 0.0205f, kOlive, 14);
        b.tube({-0.145f, gy + 0.003f, 0.0345f}, {-0.12f, gy + 0.004f, 0.034f}, 0.029f, 0.021f, kOlive, 14);
        b.tube({0.17f, gy + 0.011f, 0.0285f}, {0.198f, gy + 0.012f, 0.028f}, 0.025f, 0.025f, kBlack, 14);
        b.box({0.05f, gy - 0.004f, -0.004f}, {0.055f, 0.042f, 0.032f}, kBlack, 0.005f);
        b.box({0.079f, gy + 0.012f, -0.004f}, {0.004f, 0.018f, 0.018f}, kDarkGlass, 0);
    }
    b.leave();
}

void rifle(Builder& b) {
    soldier(b, 0.16f, 0, 0.05f, {});
    soldier(b, 0.0f, -0.17f, -0.2f, {});
    soldier(b, -0.03f, 0.17f, 0.25f, {0, false, 1});
    soldier(b, -0.2f, -0.02f, 0, {});
}

void antitank(Builder& b) {
    soldier(b, 0.12f, -0.1f, 0, {0, false, 2});
    soldier(b, 0.02f, 0.15f, 0.12f, {0, false, 2});
    soldier(b, -0.18f, 0.0f, -0.1f, {});
}

void dischargers(Builder& b, float x, float y, float z, float side) {
    for (int i = 0; i < 4; ++i) {
        const float a = 0.2f + 0.3f * static_cast<float>(i);
        b.tube({x - 0.028f * static_cast<float>(i), y, z}, {x - 0.028f * static_cast<float>(i) + 0.045f * std::cos(a), y + 0.028f, z + side * 0.045f * std::sin(a)}, 0.0115f, 0.0115f, kGun, 8);
    }
}

void jerrycans(Builder& b, float x, float y, float z, int n) {
    for (int i = 0; i < n; ++i) b.box({x + 0.036f * static_cast<float>(i), y, z}, {0.03f, 0.066f, 0.05f}, i % 2 ? kOlive : kTanDark, 0.005f);
}

void bundle(Builder& b, Vector3 a, Vector3 c, float r, Paint p) {  // rolled tarpaulin with straps
    b.tube(a, c, r, r, p, 10);
    for (float k : {0.25f, 0.75f}) { const Vector3 m = Vector3Lerp(a, c, k), d = Vector3Scale(Vector3Normalize(Vector3Subtract(c, a)), 0.005f); b.tube(Vector3Subtract(m, d), Vector3Add(m, d), r * 1.08f, r * 1.08f, kBlack, 10, false); }
}

// ---------------------------------------------------------------- reconnaissance vehicle, 4 x 4

void recon(Builder& b) {
    for (float x : {-0.27f, 0.27f}) for (float s : {-1.0f, 1.0f}) {
        b.wheel(x, s * 0.205f, 0.105f, 0.085f, s, true);
        b.beam({x, 0.12f, s * 0.05f}, {x, 0.105f, s * 0.17f}, 0.03f, kSteelDark);
        for (int i = 0; i < 6; ++i) {  // round wheel arches
            const float a = PI * static_cast<float>(i) / 6, c = PI * static_cast<float>(i + 1) / 6;
            b.sheet({x + std::cos(a) * 0.135f, 0.115f + std::sin(a) * 0.125f, s * 0.145f}, {x + std::cos(c) * 0.135f, 0.115f + std::sin(c) * 0.125f, s * 0.145f}, {x + std::cos(c) * 0.135f, 0.115f + std::sin(c) * 0.125f, s * 0.25f}, {x + std::cos(a) * 0.135f, 0.115f + std::sin(a) * 0.125f, s * 0.25f}, kTanDark);
        }
    }
    // Armoured body with a V-shaped belly
    b.hull({{-0.42f, 0.13f}, {0.4f, 0.13f}, {0.45f, 0.2f}, {0.44f, 0.27f}, {0.2f, 0.305f}, {-0.46f, 0.29f}, {-0.47f, 0.2f}}, 0.15f, kTan);
    b.box({0, 0.235f, 0}, {0.28f, 0.055f, 0.44f}, kTan, 0.01f);
    b.hull({{-0.24f, 0.285f}, {0.22f, 0.285f}, {0.1f, 0.44f}, {-0.2f, 0.44f}}, 0.19f, kTan, 0.35f, 0.035f);
    b.hull({{-0.46f, 0.28f}, {-0.24f, 0.28f}, {-0.24f, 0.37f}, {-0.46f, 0.35f}}, 0.165f, kTan);
    // Glass
    for (float s : {-1.0f, 1.0f}) {
        b.sheet({0.195f, 0.316f, s * 0.012f}, {0.195f, 0.316f, s * 0.15f}, {0.123f, 0.417f, s * 0.135f}, {0.123f, 0.417f, s * 0.012f}, kDarkGlass);
        for (float x : {-0.115f, 0.035f}) b.sheet({x - 0.055f, 0.325f, s * 0.186f}, {x + 0.055f, 0.325f, s * 0.186f}, {x + 0.045f, 0.405f, s * 0.168f}, {x - 0.055f, 0.405f, s * 0.168f}, kDarkGlass);
        b.box({-0.04f, 0.14f, s * 0.212f}, {0.24f, 0.014f, 0.05f}, kSteelDark, 0.003f);
        b.box({0.17f, 0.33f, s * 0.215f}, {0.016f, 0.05f, 0.032f}, kBlack, 0.004f);
        b.beam({0.17f, 0.34f, s * 0.17f}, {0.17f, 0.34f, s * 0.21f}, 0.007f, kBlack);
        b.ball({0.447f, 0.235f, s * 0.105f}, 0.021f, kLamp, 8);
        b.box({-0.35f, 0.27f, s * 0.17f}, {0.13f, 0.05f, 0.012f}, kTeam, 0.002f);
        b.box({0.32f, 0.293f, s * 0.1f}, {0.17f, 0.012f, 0.05f}, kTeam, 0.002f);
    }
    b.beam({0.16f, 0.33f, 0}, {0.112f, 0.43f, 0}, 0.018f, kTan);
    b.box({0.33f, 0.296f, 0}, {0.11f, 0.012f, 0.1f}, kVent, 0.002f);
    b.box({0.452f, 0.14f, 0}, {0.035f, 0.055f, 0.34f}, kSteelDark, 0.008f);
    b.box({0.455f, 0.21f, 0}, {0.012f, 0.045f, 0.13f}, kVent, 0.002f);
    b.tube({0.46f, 0.165f, -0.05f}, {0.46f, 0.165f, 0.05f}, 0.022f, 0.022f, kSteel, 10);
    // Kit: spare wheel, cans, tarpaulin, aerials
    b.tube({-0.475f, 0.27f, 0}, {-0.53f, 0.27f, 0}, 0.095f, 0.095f, kRubber, 16);
    b.tube({-0.53f, 0.27f, 0}, {-0.538f, 0.27f, 0}, 0.05f, 0.045f, kTanDark, 12);
    jerrycans(b, -0.42f, 0.352f, -0.12f, 3);
    bundle(b, {-0.29f, 0.385f, -0.15f}, {-0.29f, 0.385f, 0.15f}, 0.028f, kCanvas);
    b.tube({-0.44f, 0.35f, 0.14f}, {-0.5f, 0.82f, 0.15f}, 0.005f, 0.002f, kBlack, 6);
    b.box({-0.38f, 0.35f, 0.08f}, {0.12f, 0.045f, 0.08f}, kOlive, 0.006f);
}

void reconHead(Builder& b) {
    b.tube({0, 0, 0}, {0, 0.02f, 0}, 0.085f, 0.08f, kTanDark, 18);
    for (float s : {-1.0f, 1.0f}) { b.enter({0, 0, s * 0.07f}); b.hull({{-0.05f, 0.015f}, {0.06f, 0.015f}, {0.075f, 0.11f}, {0.04f, 0.125f}, {-0.04f, 0.1f}}, 0.008f, kTan); b.leave(); }
    b.box({0.02f, 0.06f, 0}, {0.17f, 0.045f, 0.038f}, kGun, 0.004f);
    b.tube({0.1f, 0.087f, 0}, {0.31f, 0.09f, 0}, 0.0085f, 0.0075f, kGun, 8);
    b.tube({0.1f, 0.087f, 0}, {0.18f, 0.088f, 0}, 0.0145f, 0.0145f, kGun, 10);
    b.box({0.01f, 0.045f, 0.045f}, {0.08f, 0.05f, 0.04f}, kOlive, 0.004f);
    b.box({0.03f, 0.108f, -0.005f}, {0.06f, 0.04f, 0.05f}, kBlack, 0.006f);
    b.box({0.062f, 0.115f, -0.005f}, {0.003f, 0.022f, 0.032f}, kDarkGlass, 0);
}

// ---------------------------------------------------------------- tracked running gear

void running(Builder& b, float half, float r, float z, float width, int wheels, float wr) {
    for (float s : {-1.0f, 1.0f}) {
        b.track(half, r, s * z, width);
        const float gap = (2 * half - 2.6f * r) / static_cast<float>(wheels - 1), out = s * (z + width * 0.36f);
        for (int i = 0; i < wheels; ++i) {
            const float x = -half + 1.3f * r + gap * static_cast<float>(i), y = wr + 0.024f;
            b.motion(x, y, 1 / (wr + 0.02f));
            b.tube({x, y, s * (z - width * 0.3f)}, {x, y, out}, wr, wr, kRubber, 16);
            b.tube({x, y, out}, {x, y, out + s * 0.006f}, wr * 0.8f, wr * 0.76f, kTanDark, 14);
            b.tube({x, y, out + s * 0.006f}, {x, y, out + s * 0.02f}, wr * 0.32f, wr * 0.26f, kTan, 10);
            for (int k = 0; k < 5; ++k) { const float a = 1.2566f * static_cast<float>(k); b.box({x + std::cos(a) * wr * 0.55f, y - wr * 0.06f + std::sin(a) * wr * 0.55f, out + s * 0.008f}, {wr * 0.13f, wr * 0.13f, 0.006f}, kBlack, 0); }
        }
        for (float e : {-1.0f, 1.0f}) {  // idler and drive sprocket
            const float x = e * (half - r), y = r;
            b.motion(x, y, 1 / r);
            b.tube({x, y, s * (z - width * 0.28f)}, {x, y, out}, r * 0.72f, r * 0.72f, kSteelDark, 14);
            for (int k = 0; k < 8; ++k) { const float a = 0.7854f * static_cast<float>(k); b.box({x + std::cos(a) * r * 0.78f, y - 0.008f + std::sin(a) * r * 0.78f, s * z}, {0.018f, 0.018f, width * 0.62f}, kSteelDark, 0); }
        }
        b.still();
    }
}

// ---------------------------------------------------------------- infantry fighting vehicle

void ifv(Builder& b) {
    running(b, 0.5f, 0.098f, 0.225f, 0.11f, 6, 0.062f);
    b.hull({{-0.48f, 0.1f}, {0.36f, 0.1f}, {0.5f, 0.2f}, {0.47f, 0.235f}, {0.15f, 0.345f}, {-0.5f, 0.345f}, {-0.52f, 0.2f}}, 0.165f, kTan);
    b.hull({{-0.51f, 0.205f}, {0.42f, 0.205f}, {0.46f, 0.235f}, {0.15f, 0.34f}, {-0.5f, 0.34f}}, 0.285f, kTan, 0.3f, 0.03f);
    for (float s : {-1.0f, 1.0f}) {
        for (int i = 0; i < 5; ++i) b.box({-0.38f + 0.178f * static_cast<float>(i), 0.13f, s * 0.29f}, {0.17f, 0.105f, 0.014f}, i == 1 ? kTeamArmour : kTan, 0.004f);
        b.box({-0.24f, 0.345f, s * 0.2f}, {0.4f, 0.04f, 0.09f}, kTanDark, 0.008f);
        b.ball({0.45f, 0.25f, s * 0.2f}, 0.018f, kLamp, 8);
        b.box({0.36f, 0.265f, s * 0.245f}, {0.07f, 0.03f, 0.05f}, kTanDark, 0.005f);
        b.box({-0.53f, 0.24f, s * 0.2f}, {0.02f, 0.03f, 0.05f}, kRed, 0.003f);
        b.box({-0.48f, 0.35f, s * 0.12f}, {0.03f, 0.012f, 0.1f}, kTeam, 0.002f);
    }
    // Rear ramp, driver's hatch, engine deck, tools
    b.box({-0.525f, 0.13f, 0}, {0.02f, 0.18f, 0.24f}, kTanDark, 0.006f);
    b.box({-0.538f, 0.17f, 0.02f}, {0.008f, 0.1f, 0.09f}, kTan, 0.003f);
    b.enter({0.2f, 0.322f, -0.12f});
    b.tube({0, 0, 0}, {0, 0.022f, 0}, 0.058f, 0.055f, kTanDark, 14);
    for (float z : {-0.03f, 0.0f, 0.03f}) b.box({0.05f, 0.016f, z}, {0.012f, 0.014f, 0.022f}, kDarkGlass, 0);
    b.leave();
    b.box({0.24f, 0.295f, 0.12f}, {0.2f, 0.03f, 0.17f}, kVent, 0.004f);
    b.beam({0.05f, 0.355f, 0.25f}, {-0.35f, 0.392f, 0.25f}, 0.01f, {120, 92, 62, Painted});
    bundle(b, {-0.44f, 0.4f, -0.12f}, {-0.44f, 0.4f, 0.12f}, 0.03f, kCanvas);
    b.tube({-0.45f, 0.345f, 0.22f}, {-0.52f, 0.86f, 0.23f}, 0.005f, 0.002f, kBlack, 6);
}

void ifvHead(Builder& b) {
    b.tube({0, -0.02f, 0}, {0, 0.015f, 0}, 0.18f, 0.18f, kTanDark, 20);
    b.loft({{-0.2f, -0.14f}, {-0.14f, -0.17f}, {0.1f, -0.16f}, {0.2f, -0.08f}, {0.2f, 0.08f}, {0.1f, 0.16f}, {-0.14f, 0.17f}, {-0.2f, 0.14f}}, {{-0.17f, -0.11f}, {-0.12f, -0.13f}, {0.05f, -0.12f}, {0.11f, -0.06f}, {0.11f, 0.06f}, {0.05f, 0.12f}, {-0.12f, 0.13f}, {-0.17f, 0.11f}}, 0.01f, 0.15f, kTan, kTan);
    b.box({0.17f, 0.045f, 0}, {0.08f, 0.07f, 0.09f}, kTanDark, 0.01f);
    b.tube({0.2f, 0.082f, 0}, {0.57f, 0.088f, 0}, 0.0165f, 0.0125f, kGun, 12);
    b.tube({0.2f, 0.082f, 0}, {0.32f, 0.084f, 0}, 0.024f, 0.022f, kGun, 12);
    b.tube({0.55f, 0.088f, 0}, {0.605f, 0.089f, 0}, 0.02f, 0.02f, kGun, 10);
    b.tube({0.2f, 0.08f, 0.04f}, {0.3f, 0.081f, 0.04f}, 0.007f, 0.007f, kGun, 7);
    // Twin missile box, sights, hatch
    b.box({-0.02f, 0.05f, 0.205f}, {0.26f, 0.09f, 0.07f}, kTanDark, 0.006f);
    for (float y : {0.073f, 0.115f}) b.tube({0.11f, y, 0.205f}, {0.116f, y, 0.205f}, 0.017f, 0.017f, kBlack, 10);
    b.box({0.03f, 0.15f, -0.06f}, {0.07f, 0.05f, 0.06f}, kTanDark, 0.006f);
    b.box({0.067f, 0.162f, -0.06f}, {0.004f, 0.028f, 0.042f}, kDarkGlass, 0);
    b.tube({-0.07f, 0.15f, 0.04f}, {-0.07f, 0.168f, 0.04f}, 0.05f, 0.046f, kTanDark, 14);
    b.box({-0.225f, 0.03f, 0}, {0.07f, 0.08f, 0.24f}, kTanDark, 0.006f);
    b.box({-0.08f, 0.06f, -0.168f}, {0.14f, 0.05f, 0.008f}, kTeam, 0.002f);
    b.box({-0.08f, 0.152f, -0.05f}, {0.05f, 0.008f, 0.1f}, kTeam, 0.001f);
    for (float s : {-1.0f, 1.0f}) dischargers(b, 0.1f, 0.1f, s * 0.13f, s);
}

// ---------------------------------------------------------------- main battle tank

void mbt(Builder& b) {
    running(b, 0.6f, 0.105f, 0.265f, 0.13f, 7, 0.066f);
    b.hull({{-0.58f, 0.1f}, {0.48f, 0.1f}, {0.63f, 0.185f}, {0.6f, 0.215f}, {0.3f, 0.29f}, {-0.6f, 0.29f}, {-0.61f, 0.2f}}, 0.195f, kTan);
    b.hull({{-0.6f, 0.215f}, {0.5f, 0.215f}, {0.56f, 0.225f}, {0.3f, 0.288f}, {-0.6f, 0.288f}}, 0.335f, kTan);
    for (float s : {-1.0f, 1.0f}) {
        // Side skirts in plates, front fender, stowage bins, lamps
        for (int i = 0; i < 6; ++i) b.box({-0.46f + 0.178f * static_cast<float>(i), i > 3 ? 0.095f : 0.12f, s * 0.342f}, {0.17f, i > 3 ? 0.155f : 0.125f, i > 3 ? 0.03f : 0.014f}, i == 1 || i == 2 ? kTeamArmour : kTan, 0.005f);
        
        b.enter({0, 0, s * 0.265f});
        b.hull({{0.5f, 0.21f}, {0.63f, 0.165f}, {0.64f, 0.178f}, {0.51f, 0.235f}}, 0.065f, kTan);
        b.leave();
        b.box({-0.1f, 0.288f, s * 0.29f}, {0.36f, 0.045f, 0.08f}, kTanDark, 0.007f);
        b.box({-0.42f, 0.288f, s * 0.28f}, {0.22f, 0.04f, 0.09f}, kTanDark, 0.007f);
        b.ball({0.56f, 0.232f, s * 0.24f}, 0.019f, kLamp, 8);
        b.box({-0.615f, 0.22f, s * 0.27f}, {0.02f, 0.03f, 0.06f}, kRed, 0.003f);
        for (int i = 0; i < 2; ++i) b.tube({0.45f, 0.248f, s * (0.08f + 0.07f * static_cast<float>(i))}, {0.47f, 0.262f, s * (0.08f + 0.07f * static_cast<float>(i))}, 0.014f, 0.01f, kSteelDark, 8);
        b.beam({0.6f, 0.15f, s * 0.12f}, {0.64f, 0.14f, s * 0.12f}, 0.03f, kSteelDark);
    }
    // Reactive blocks on the glacis, driver, engine deck with grilles, exhaust, tow cable
    for (int i = 0; i < 5; ++i) b.box({0.39f, 0.262f, -0.17f + 0.085f * static_cast<float>(i)}, {0.09f, 0.022f, 0.078f}, i % 2 ? kTanDark : kTan, 0.004f);
    b.tube({0.27f, 0.288f, 0}, {0.27f, 0.304f, 0}, 0.06f, 0.056f, kTanDark, 14);
    for (float z : {-0.03f, 0.0f, 0.03f}) b.box({0.325f, 0.292f, z}, {0.012f, 0.014f, 0.022f}, kDarkGlass, 0);
    for (float z : {-0.11f, 0.11f}) b.box({-0.44f, 0.288f, z}, {0.24f, 0.018f, 0.18f}, kVent, 0.004f);
    b.box({-0.612f, 0.2f, 0}, {0.02f, 0.07f, 0.34f}, kVent, 0.004f);
    b.tube({-0.6f, 0.3f, -0.15f}, {-0.6f, 0.3f, 0.15f}, 0.036f, 0.036f, kCanvas, 10);
    b.pipe({{-0.55f, 0.312f, 0.2f}, {-0.3f, 0.312f, 0.215f}, {-0.28f, 0.312f, 0.18f}}, 0.008f, kSteelDark, 6);
}

void mbtHead(Builder& b) {
    b.tube({0, -0.015f, 0}, {0, 0.012f, 0}, 0.235f, 0.235f, kTanDark, 24);
    // Welded turret: arrow-shaped front modules and a long bustle
    b.loft({{-0.38f, -0.19f}, {-0.05f, -0.25f}, {0.19f, -0.235f}, {0.36f, -0.075f}, {0.36f, 0.075f}, {0.19f, 0.235f}, {-0.05f, 0.25f}, {-0.38f, 0.19f}}, {{-0.36f, -0.165f}, {-0.06f, -0.205f}, {0.13f, -0.18f}, {0.22f, -0.07f}, {0.22f, 0.07f}, {0.13f, 0.18f}, {-0.06f, 0.205f}, {-0.36f, 0.165f}}, 0.01f, 0.175f, kTan, kTan);
    b.hull({{0.3f, 0.045f}, {0.4f, 0.06f}, {0.41f, 0.12f}, {0.3f, 0.145f}}, 0.06f, kTanDark);
    // 120 mm class gun: thermal sleeve, bore evacuator, muzzle reference
    b.tube({0.4f, 0.092f, 0}, {1.0f, 0.1f, 0}, 0.027f, 0.0215f, kTanDark, 16);
    b.tube({0.66f, 0.0955f, 0}, {0.79f, 0.0972f, 0}, 0.0385f, 0.0385f, kTanDark, 16);
    for (float x : {0.52f, 0.62f, 0.86f, 0.94f}) b.tube({x, 0.094f + (x - 0.4f) * 0.0133f, 0}, {x + 0.012f, 0.094f + (x - 0.4f) * 0.0133f, 0}, 0.029f, 0.029f, kGun, 14);
    b.tube({1.0f, 0.1f, 0}, {1.035f, 0.1005f, 0}, 0.0245f, 0.0245f, kGun, 14);
    b.box({1.0f, 0.12f, 0}, {0.025f, 0.014f, 0.016f}, kGun, 0.002f);
    b.tube({0.4f, 0.095f, 0.045f}, {0.46f, 0.096f, 0.045f}, 0.0085f, 0.0085f, kGun, 8);
    for (float s : {-1.0f, 1.0f}) {
        b.box({-0.2f, 0.05f, s * 0.228f}, {0.26f, 0.09f, 0.02f}, kTeam, 0.004f);
        dischargers(b, 0.1f, 0.12f, s * 0.225f, s);
        b.box({0.0f, 0.176f, s * 0.12f}, {0.08f, 0.006f, 0.1f}, kTeam, 0.001f);
    }
    // Commander's cupola with machine gun, loader's hatch, panoramic sight, gunner's sight
    b.tube({-0.08f, 0.172f, 0.1f}, {-0.08f, 0.2f, 0.1f}, 0.066f, 0.062f, kTanDark, 18);
    for (int i = 0; i < 8; ++i) { const float a = 0.785f * static_cast<float>(i); b.box({-0.08f + std::cos(a) * 0.052f, 0.197f, 0.1f + std::sin(a) * 0.052f}, {0.018f, 0.014f, 0.018f}, kDarkGlass, 0); }
    b.box({-0.03f, 0.218f, 0.1f}, {0.11f, 0.028f, 0.022f}, kGun, 0.003f);
    b.tube({0.02f, 0.234f, 0.1f}, {0.17f, 0.238f, 0.1f}, 0.0065f, 0.0055f, kGun, 7);
    b.box({-0.03f, 0.21f, 0.132f}, {0.05f, 0.035f, 0.026f}, kOlive, 0.003f);
    b.tube({-0.08f, 0.172f, -0.09f}, {-0.08f, 0.187f, -0.09f}, 0.056f, 0.053f, kTanDark, 16);
    b.tube({0.05f, 0.172f, -0.1f}, {0.05f, 0.215f, -0.1f}, 0.024f, 0.024f, kTanDark, 12);
    b.box({0.052f, 0.215f, -0.1f}, {0.06f, 0.055f, 0.055f}, kTanDark, 0.01f);
    b.box({0.083f, 0.226f, -0.1f}, {0.004f, 0.032f, 0.036f}, kDarkGlass, 0);
    b.box({0.13f, 0.17f, 0.08f}, {0.09f, 0.04f, 0.06f}, kTanDark, 0.008f);
    b.box({0.176f, 0.176f, 0.08f}, {0.004f, 0.024f, 0.042f}, kDarkGlass, 0);
    // Bustle rack full of kit, wind sensor, aerials
    b.railing({{-0.38f, 0.02f, -0.18f}, {-0.47f, 0.02f, -0.17f}, {-0.47f, 0.02f, 0.17f}, {-0.38f, 0.02f, 0.18f}}, 0.11f, kSteelDark);
    b.box({-0.425f, 0.022f, 0}, {0.08f, 0.07f, 0.3f}, kCanvas, 0.02f);
    jerrycans(b, -0.42f, 0.09f, 0.1f, 1);
    bundle(b, {-0.425f, 0.115f, -0.13f}, {-0.425f, 0.115f, 0.05f}, 0.026f, kUniform);
    b.tube({-0.3f, 0.172f, 0}, {-0.3f, 0.24f, 0}, 0.006f, 0.005f, kSteel, 6);
    for (float s : {-1.0f, 1.0f}) b.tube({-0.33f, 0.172f, s * 0.13f}, {-0.41f, 0.66f, s * 0.15f}, 0.005f, 0.002f, kBlack, 6);
}

// ---------------------------------------------------------------- self-propelled howitzer

void artillery(Builder& b) {
    running(b, 0.58f, 0.1f, 0.255f, 0.115f, 7, 0.06f);
    b.hull({{-0.58f, 0.1f}, {0.46f, 0.1f}, {0.6f, 0.19f}, {0.56f, 0.24f}, {0.28f, 0.3f}, {-0.6f, 0.3f}}, 0.19f, kTan);
    b.hull({{-0.6f, 0.21f}, {0.5f, 0.21f}, {0.54f, 0.24f}, {0.28f, 0.298f}, {-0.6f, 0.298f}}, 0.315f, kTan);
    // Large closed turret set to the rear
    b.loft({{-0.6f, -0.27f}, {0.05f, -0.29f}, {0.16f, -0.2f}, {0.16f, 0.2f}, {0.05f, 0.29f}, {-0.6f, 0.27f}}, {{-0.57f, -0.22f}, {-0.02f, -0.235f}, {0.05f, -0.15f}, {0.05f, 0.15f}, {-0.02f, 0.235f}, {-0.57f, 0.22f}}, 0.3f, 0.585f, kTan, kTan);
    b.box({0.13f, 0.38f, 0}, {0.09f, 0.14f, 0.17f}, kTanDark, 0.014f);
    // Long barrel, raised, with a double-baffle muzzle brake and a travel lock
    const Vector3 g0{0.15f, 0.455f, 0}, g1{1.12f, 0.72f, 0};
    const auto on = [&](float k) { return Vector3Lerp(g0, g1, k); };
    b.tube(on(0), on(0.42f), 0.042f, 0.037f, kTanDark, 16);
    b.tube(on(0.4f), on(1), 0.031f, 0.026f, kTanDark, 16);
    b.tube(on(0.5f), on(0.62f), 0.044f, 0.044f, kTanDark, 16);
    for (float k : {0.93f, 0.975f}) b.tube(on(k), on(k + 0.03f), 0.048f, 0.043f, kGun, 14);
    b.tube({0.12f, 0.53f, 0}, {0.42f, 0.615f, 0}, 0.018f, 0.018f, kSteel, 10);
    for (float s : {-1.0f, 1.0f}) {
        b.beam({0.4f, 0.27f, s * 0.05f}, {0.5f, 0.42f, s * 0.02f}, 0.016f, kSteelDark);
        for (int i = 0; i < 6; ++i) b.box({-0.45f + 0.17f * static_cast<float>(i), 0.13f, s * 0.32f}, {0.162f, 0.09f, 0.012f}, kTan, 0.004f);
        b.box({-0.32f, 0.37f, s * 0.277f}, {0.3f, 0.1f, 0.018f}, kTeam, 0.004f);
        b.box({-0.32f, 0.585f, s * 0.13f}, {0.12f, 0.008f, 0.14f}, kTeam, 0.001f);
        b.box({-0.02f, 0.34f, s * 0.285f}, {0.13f, 0.1f, 0.04f}, kTanDark, 0.006f);
        b.box({-0.6f, 0.12f, s * 0.15f}, {0.06f, 0.16f, 0.08f}, kSteelDark, 0.006f);  // recoil spade
        b.ball({0.55f, 0.25f, s * 0.21f}, 0.018f, kLamp, 8);
        dischargers(b, 0.02f, 0.5f, s * 0.255f, s);
    }
    b.tube({-0.12f, 0.585f, 0.1f}, {-0.12f, 0.615f, 0.1f}, 0.062f, 0.058f, kTanDark, 16);
    b.box({-0.06f, 0.63f, 0.1f}, {0.11f, 0.026f, 0.022f}, kGun, 0.003f);
    b.tube({-0.02f, 0.645f, 0.1f}, {0.13f, 0.65f, 0.1f}, 0.0065f, 0.0055f, kGun, 7);
    b.box({-0.62f, 0.33f, 0}, {0.03f, 0.18f, 0.22f}, kTanDark, 0.006f);
    b.box({0.35f, 0.288f, 0.12f}, {0.2f, 0.018f, 0.16f}, kVent, 0.003f);
    b.tube({0.3f, 0.292f, -0.13f}, {0.3f, 0.308f, -0.13f}, 0.055f, 0.052f, kTanDark, 14);
    bundle(b, {-0.5f, 0.61f, -0.18f}, {-0.5f, 0.61f, 0.02f}, 0.03f, kCanvas);
    for (float s : {-1.0f, 1.0f}) b.tube({-0.55f, 0.58f, s * 0.18f}, {-0.62f, 1.05f, s * 0.2f}, 0.005f, 0.002f, kBlack, 6);
}

// ---------------------------------------------------------------- oil tanker lorry

void tanker(Builder& b) {
    for (float s : {-1.0f, 1.0f}) {
        for (float x : {0.42f, -0.2f, -0.41f}) b.wheel(x, s * 0.165f, 0.09f, x > 0 ? 0.06f : 0.09f, s);
        b.box({0.1f, 0.115f, s * 0.05f}, {1.18f, 0.045f, 0.03f}, kSteelDark, 0.004f);
        b.tube({0.0f, 0.13f, s * 0.15f}, {0.2f, 0.13f, s * 0.15f}, 0.045f, 0.045f, kSteel, 14);  // fuel tanks
        for (float x : {-0.2f, -0.41f}) b.box({x, 0.193f, s * 0.165f}, {0.19f, 0.01f, 0.095f}, kBlack, 0.003f);
        b.box({-0.57f, 0.13f, s * 0.13f}, {0.012f, 0.028f, 0.05f}, kRed, 0.002f);
    }
    // Cab
    b.hull({{0.3f, 0.12f}, {0.58f, 0.12f}, {0.6f, 0.2f}, {0.585f, 0.29f}, {0.53f, 0.445f}, {0.3f, 0.455f}}, 0.17f, kTeam, 0.3f, 0.012f);
    b.sheet({0.592f, 0.292f, -0.145f}, {0.592f, 0.292f, 0.145f}, {0.543f, 0.425f, 0.138f}, {0.543f, 0.425f, -0.138f}, kDarkGlass);
    for (float s : {-1.0f, 1.0f}) {
        b.sheet({0.36f, 0.3f, s * 0.174f}, {0.53f, 0.3f, s * 0.174f}, {0.49f, 0.415f, s * 0.162f}, {0.36f, 0.415f, s * 0.162f}, kDarkGlass);
        b.box({0.56f, 0.32f, s * 0.2f}, {0.018f, 0.075f, 0.03f}, kBlack, 0.004f);
        b.beam({0.54f, 0.38f, s * 0.165f}, {0.56f, 0.38f, s * 0.2f}, 0.007f, kBlack);
        b.box({0.602f, 0.155f, s * 0.125f}, {0.012f, 0.03f, 0.055f}, kLamp, 0.003f);
        b.box({0.43f, 0.115f, s * 0.178f}, {0.1f, 0.012f, 0.025f}, kSteel, 0.002f);
        b.tube({0.275f, 0.2f, s * 0.13f}, {0.275f, 0.56f, s * 0.13f}, 0.015f, 0.015f, kSteel, 10);
    }
    b.box({0.603f, 0.1f, 0}, {0.03f, 0.05f, 0.34f}, kSteel, 0.008f);
    b.box({0.601f, 0.19f, 0}, {0.012f, 0.085f, 0.22f}, kVent, 0.003f);
    b.box({0.42f, 0.455f, 0}, {0.16f, 0.05f, 0.24f}, kTeam, 0.014f);
    for (float z : {-0.09f, 0.0f, 0.09f}) b.box({0.5f, 0.458f, z}, {0.018f, 0.014f, 0.03f}, {255, 170, 60, Painted, 64}, 0.002f);
    // Elliptical polished tank with rings, manholes, walkway, warning diamonds and hoses
    const Paint steel{222, 222, 218, Steel};
    const int n = 26;
    const auto ring = [&](float x, float k) { std::vector<Vector3> p; for (int i = 0; i < n; ++i) { const float a = 2 * PI * static_cast<float>(i) / n; p.push_back({x, 0.345f + std::sin(a) * 0.148f * k, std::cos(a) * 0.19f * k}); } return p; };
    const float xs[] = {-0.6f, -0.585f, -0.55f, 0.2f, 0.232f, 0.246f}, ks[] = {0.55f, 0.86f, 1, 1, 0.86f, 0.55f};
    for (int j = 0; j < 5; ++j) {
        const auto p = ring(xs[j], ks[j]), q = ring(xs[j + 1], ks[j + 1]);
        for (size_t i = 0; i < static_cast<size_t>(n); ++i) b.face({p[i], p[(i + 1) % n], q[(i + 1) % n], q[i]}, {-0.17f, 0.345f, 0}, steel);
    }
    b.face(ring(xs[0], ks[0]), {0, 0.345f, 0}, steel);
    b.face(ring(xs[5], ks[5]), {-0.5f, 0.345f, 0}, steel);
    for (float x : {-0.55f, -0.3f, -0.05f, 0.2f}) { const auto p = ring(x - 0.006f, 1.025f), q = ring(x + 0.006f, 1.025f); for (size_t i = 0; i < static_cast<size_t>(n); ++i) b.face({p[i], p[(i + 1) % n], q[(i + 1) % n], q[i]}, {x, 0.345f, 0}, kSteelDark); }
    {   // team band along the middle
        const auto p = ring(-0.27f, 1.012f), q = ring(-0.08f, 1.012f);
        for (size_t i = 0; i < static_cast<size_t>(n); ++i) b.face({p[i], p[(i + 1) % n], q[(i + 1) % n], q[i]}, {-0.17f, 0.345f, 0}, kTeam);
    }
    b.box({-0.18f, 0.488f, 0}, {0.74f, 0.012f, 0.11f}, kSteelDark, 0.002f);
    for (float x : {-0.42f, -0.17f, 0.08f}) { b.tube({x, 0.495f, 0}, {x, 0.525f, 0}, 0.038f, 0.036f, kSteel, 14); b.box({x, 0.523f, 0}, {0.05f, 0.008f, 0.012f}, kSteelDark, 0); }
    b.railing({{-0.54f, 0.495f, 0.055f}, {0.18f, 0.495f, 0.055f}}, 0.05f, kYellow);
    b.ladder({-0.61f, 0.14f, 0.06f}, 0.38f, 0, kSteel);
    b.box({-0.52f, 0.13f, 0.0f}, {0.1f, 0.07f, 0.3f}, kSteelDark, 0.006f);
    for (float s : {-1.0f, 1.0f}) { b.tube({-0.35f, 0.225f, s * 0.2f}, {0.12f, 0.225f, s * 0.2f}, 0.017f, 0.017f, kRustPipe, 8); b.box({-0.42f, 0.33f, s * 0.192f}, {0.055f, 0.055f, 0.006f}, {240, 130, 40, Painted}, 0); }
    b.beam({0.56f, 0.46f, 0.12f}, {0.5f, 0.8f, 0.13f}, 0.004f, kBlack);
}

// ---------------------------------------------------------------- oil extractor: a pumping unit and a tank on an 8 x 8 lorry
// The rear faces the well. The rocking part is the head: it rises when the machine sets to work.

constexpr float kPumpX = -0.5f, kPumpY = 0.8f, kPumpSize = 0.62f;  // top of the post, and the size against that of a pumping station

void extractor(Builder& b) {
    for (float s : {-1.0f, 1.0f}) {
        for (float x : {0.56f, 0.33f, -0.32f, -0.54f}) b.wheel(x, s * 0.18f, 0.1f, x > 0 ? 0.075f : 0.1f, s, true);
        b.box({0.0f, 0.13f, s * 0.055f}, {1.42f, 0.055f, 0.035f}, kSteelDark, 0.004f);
        b.box({0.0f, 0.13f, s * 0.165f}, {0.3f, 0.1f, 0.075f}, kTeam, 0.008f);                                // lockers between the axles
        for (float x : {-0.08f, 0.08f}) b.box({x, 0.165f, s * 0.2035f}, {0.13f, 0.055f, 0.004f}, kSteelDark, 0);
        for (float x : {-0.32f, -0.54f}) b.box({x, 0.212f, s * 0.18f}, {0.22f, 0.011f, 0.115f}, kBlack, 0.003f);
        b.box({-0.715f, 0.14f, s * 0.15f}, {0.012f, 0.03f, 0.055f}, kRed, 0.002f);
    }
    // Cab with roof lamps, bull bar and exhaust stacks
    b.hull({{0.43f, 0.14f}, {0.72f, 0.14f}, {0.745f, 0.23f}, {0.735f, 0.32f}, {0.69f, 0.5f}, {0.43f, 0.51f}}, 0.185f, kTeam, 0.33f, 0.012f);
    b.sheet({0.742f, 0.33f, -0.16f}, {0.742f, 0.33f, 0.16f}, {0.7f, 0.475f, 0.15f}, {0.7f, 0.475f, -0.15f}, kDarkGlass);
    for (float s : {-1.0f, 1.0f}) {
        b.sheet({0.5f, 0.335f, s * 0.189f}, {0.68f, 0.335f, s * 0.189f}, {0.645f, 0.465f, s * 0.177f}, {0.5f, 0.465f, s * 0.177f}, kDarkGlass);
        b.box({0.715f, 0.36f, s * 0.217f}, {0.02f, 0.085f, 0.032f}, kBlack, 0.004f);
        b.beam({0.69f, 0.425f, s * 0.18f}, {0.715f, 0.425f, s * 0.217f}, 0.008f, kBlack);
        b.box({0.752f, 0.19f, s * 0.135f}, {0.014f, 0.036f, 0.06f}, kLamp, 0.003f);
        b.beam({0.79f, 0.12f, s * 0.12f}, {0.785f, 0.3f, s * 0.12f}, 0.018f, kSteelDark);
        b.tube({0.4f, 0.22f, s * 0.15f}, {0.4f, 0.63f, s * 0.15f}, 0.018f, 0.018f, kSteel, 10);
        b.tube({0.4f, 0.3f, s * 0.15f}, {0.4f, 0.5f, s * 0.15f}, 0.026f, 0.026f, {150, 152, 150, Louver}, 10);
    }
    b.beam({0.787f, 0.21f, -0.15f}, {0.787f, 0.21f, 0.15f}, 0.018f, kSteelDark);
    b.beam({0.787f, 0.28f, -0.13f}, {0.787f, 0.28f, 0.13f}, 0.014f, kSteelDark);
    b.box({0.755f, 0.105f, 0}, {0.05f, 0.055f, 0.38f}, kSteelDark, 0.008f);
    b.box({0.749f, 0.2f, 0}, {0.012f, 0.095f, 0.18f}, kVent, 0.003f);
    b.box({0.56f, 0.508f, 0}, {0.03f, 0.022f, 0.3f}, kBlack, 0.004f);
    for (float z : {-0.11f, -0.04f, 0.04f, 0.11f}) b.box({0.578f, 0.512f, z}, {0.014f, 0.024f, 0.045f}, kLamp, 0.002f);
    b.ball({0.47f, 0.515f, 0}, 0.018f, kBeacon, 8);
    // Tank: polished, with rings, a team band, two manholes, walkway and hazard signs
    const Paint steel{222, 222, 218, Steel};
    b.tube({-0.16f, 0.37f, 0}, {0.36f, 0.37f, 0}, 0.172f, 0.172f, steel, 26);
    for (float x : {-0.16f, 0.36f}) b.ball({x, 0.37f, 0}, 0.171f, steel, 20, 1);
    for (float x : {-0.15f, 0.02f, 0.18f, 0.35f}) b.tube({x - 0.007f, 0.37f, 0}, {x + 0.007f, 0.37f, 0}, 0.178f, 0.178f, kSteelDark, 26, false);
    b.tube({0.045f, 0.37f, 0}, {0.155f, 0.37f, 0}, 0.1745f, 0.1745f, kTeam, 26, false);
    for (float x : {-0.08f, 0.27f}) { b.tube({x, 0.535f, 0}, {x, 0.565f, 0}, 0.042f, 0.04f, kSteel, 14); b.box({x, 0.563f, 0}, {0.055f, 0.008f, 0.013f}, kSteelDark, 0); }
    b.box({0.1f, 0.538f, 0}, {0.4f, 0.01f, 0.1f}, kSteelDark, 0.002f);
    b.railing({{-0.1f, 0.545f, 0.052f}, {0.3f, 0.545f, 0.052f}}, 0.05f, kYellow);
    for (float s : {-1.0f, 1.0f}) { b.box({0.27f, 0.345f, s * 0.176f}, {0.055f, 0.055f, 0.006f}, {240, 130, 40, Painted}, 0); for (float x : {-0.08f, 0.27f}) b.box({x, 0.18f, s * 0.09f}, {0.05f, 0.06f, 0.08f}, kSteelDark, 0.004f); }
    // Working deck behind the tank: engine house, gearbox, hoses, tool rack
    b.box({-0.46f, 0.188f, 0}, {0.52f, 0.024f, 0.42f}, {120, 122, 124, Steel}, 0.004f);
    b.box({-0.285f, 0.21f, -0.12f}, {0.13f, 0.12f, 0.13f}, kYellow, 0.012f);
    b.box({-0.285f, 0.235f, -0.187f}, {0.09f, 0.07f, 0.006f}, kVent, 0.002f);
    b.tube({-0.3f, 0.33f, -0.12f}, {-0.3f, 0.44f, -0.12f}, 0.012f, 0.012f, kSteelDark, 8);
    b.pipe({{-0.62f, 0.215f, 0.14f}, {-0.5f, 0.245f, 0.16f}, {-0.3f, 0.245f, 0.15f}, {-0.2f, 0.3f, 0.1f}}, 0.022f, kRustPipe, 8);
    b.tube({-0.66f, 0.225f, 0.14f}, {-0.6f, 0.225f, 0.14f}, 0.034f, 0.034f, kRed, 12);
    for (int i = 0; i < 3; ++i) b.tube({-0.7f, 0.22f + 0.028f * static_cast<float>(i), -0.19f}, {-0.38f, 0.22f + 0.028f * static_cast<float>(i), -0.19f}, 0.011f, 0.011f, kSteel, 8);  // spare rods
    b.box({-0.7f, 0.2f, 0}, {0.02f, 0.03f, 0.4f}, kYellow, 0.003f);
    b.beam({0.68f, 0.51f, 0.13f}, {0.6f, 0.9f, 0.14f}, 0.004f, kBlack);
}

void extractorHead(Builder& b) {
    const float k = kPumpSize, rate = 1.9f, swing = 0.21f;
    const auto x = [&](float u) { return -u * k; };          // the horsehead points to the rear
    const auto y = [&](float v) { return (v - 0.95f) * k; };
    // Post
    for (float s : {-1.0f, 1.0f}) {
        b.beam({x(0.2f), y(-0.02f), s * 0.105f}, {0, y(0.93f), s * 0.03f}, 0.03f, kYellow);
        b.beam({x(-0.22f), y(-0.02f), s * 0.105f}, {0, y(0.93f), s * 0.03f}, 0.03f, kYellow);
    }
    for (float v : {0.3f, 0.6f}) { const float t = (v + 0.02f) / 0.95f, z = 0.105f - 0.075f * t; for (float s : {-1.0f, 1.0f}) b.beam({x(0.2f * (1 - t)), y(v), s * z}, {x(-0.22f * (1 - t)), y(v), s * z}, 0.016f, kYellow); b.beam({x(0.2f * (1 - t)), y(v), -z}, {x(0.2f * (1 - t)), y(v), z}, 0.016f, kYellow); }
    b.tube({0, 0, -0.055f}, {0, 0, 0.055f}, 0.025f, 0.025f, kSteelDark, 12);
    // Walking beam and horsehead
    b.motion(0, 0, rate, swing);
    b.box({x(0.02f), -0.016f, 0}, {1.2f * k, 0.066f, 0.036f}, kTeam, 0.005f);
    for (float v : {-0.02f, 0.044f}) b.box({x(0.02f), v, 0}, {1.2f * k, 0.011f, 0.066f}, kTeam, 0.002f);
    b.hull({{x(0.56f), y(0.8f)}, {x(0.66f), y(0.66f)}, {x(0.73f), y(0.75f)}, {x(0.765f), y(0.9f)}, {x(0.76f), y(1.06f)}, {x(0.7f), y(1.18f)}, {x(0.56f), y(1.07f)}}, 0.04f, {232, 170, 36, Painted});
    for (float z : {-0.018f, 0.018f}) b.beam({x(0.735f), y(0.78f), z}, {x(0.735f), y(0.42f), z}, 0.008f, kBlack);
    b.box({x(0.735f), y(0.4f), 0}, {0.04f, 0.018f, 0.075f}, kSteelDark, 0.003f);
    b.box({x(-0.58f), y(0.9f), 0}, {0.045f, 0.035f, 0.2f}, kSteelDark, 0.004f);
    for (float s : {-1.0f, 1.0f}) b.beam({x(-0.58f), y(0.92f), s * 0.092f}, {x(-0.52f), y(0.36f), s * 0.092f}, 0.018f, kSteelDark);
    b.still();
    // Gearbox and turning cranks with red counterweights
    b.box({x(-0.5f), y(0.08f), 0}, {0.15f, 0.17f, 0.11f}, {90, 100, 104, Steel}, 0.01f);
    b.motion(x(-0.52f), y(0.31f), rate);
    for (float s : {-1.0f, 1.0f}) {
        const float cx = x(-0.52f), cy = y(0.31f);
        b.enter({0, 0, s * 0.075f});
        b.box({cx, cy - 0.17f, 0}, {0.048f, 0.22f, 0.02f}, kSteelDark, 0.004f);
        b.hull({{cx - 0.075f, cy - 0.18f}, {cx + 0.075f, cy - 0.18f}, {cx + 0.088f, cy - 0.105f}, {cx + 0.03f, cy - 0.06f}, {cx - 0.03f, cy - 0.06f}, {cx - 0.088f, cy - 0.105f}}, 0.018f, kRed);
        b.leave();
    }
    b.still();
}

// ---------------------------------------------------------------- air defence vehicle: missiles and radar on a tracked hull

void antiair(Builder& b) {
    running(b, 0.5f, 0.095f, 0.23f, 0.11f, 6, 0.06f);
    b.hull({{-0.48f, 0.1f}, {0.36f, 0.1f}, {0.5f, 0.19f}, {0.47f, 0.225f}, {0.2f, 0.3f}, {-0.5f, 0.3f}, {-0.52f, 0.2f}}, 0.17f, kTan);
    b.hull({{-0.51f, 0.2f}, {0.42f, 0.2f}, {0.46f, 0.225f}, {0.2f, 0.296f}, {-0.5f, 0.296f}}, 0.285f, kTan);
    for (float s : {-1.0f, 1.0f}) {
        for (int i = 0; i < 5; ++i) b.box({-0.38f + 0.178f * static_cast<float>(i), 0.125f, s * 0.288f}, {0.17f, 0.085f, 0.012f}, i == 3 ? kTeamArmour : kTan, 0.004f);
        b.box({-0.36f, 0.296f, s * 0.21f}, {0.24f, 0.045f, 0.09f}, kTanDark, 0.007f);
        b.ball({0.45f, 0.24f, s * 0.2f}, 0.017f, kLamp, 8);
        b.box({-0.53f, 0.23f, s * 0.2f}, {0.02f, 0.03f, 0.05f}, kRed, 0.003f);
    }
    b.tube({0.28f, 0.28f, -0.1f}, {0.28f, 0.302f, -0.1f}, 0.056f, 0.052f, kTanDark, 14);
    for (float z : {-0.13f, -0.1f, -0.07f}) b.box({0.332f, 0.283f, z}, {0.012f, 0.014f, 0.022f}, kDarkGlass, 0);
    b.box({0.3f, 0.275f, 0.12f}, {0.17f, 0.025f, 0.15f}, kVent, 0.004f);
    b.box({-0.525f, 0.13f, 0}, {0.02f, 0.14f, 0.3f}, kVent, 0.004f);
    b.tube({-0.05f, 0.29f, 0}, {-0.05f, 0.312f, 0}, 0.2f, 0.2f, kTanDark, 22);
}

void antiairHead(Builder& b) {
    b.loft({{-0.2f, -0.12f}, {0.1f, -0.13f}, {0.19f, -0.07f}, {0.19f, 0.07f}, {0.1f, 0.13f}, {-0.2f, 0.12f}}, {{-0.18f, -0.1f}, {0.06f, -0.1f}, {0.12f, -0.05f}, {0.12f, 0.05f}, {0.06f, 0.1f}, {-0.18f, 0.1f}}, 0.0f, 0.2f, kTan, kTan);
    b.box({-0.08f, 0.06f, 0.119f}, {0.12f, 0.07f, 0.008f}, kTeam, 0.002f);
    b.box({-0.08f, 0.06f, -0.119f}, {0.12f, 0.07f, 0.008f}, kTeam, 0.002f);
    const Vector3 f = Vector3Normalize({0.95f, 0.31f, 0}), n{-f.y, f.x, 0};
    for (float s : {-1.0f, 1.0f}) {
        // Four missile tubes a side, twin cannon below them
        b.beam({0, 0.12f, s * 0.1f}, {0, 0.14f, s * 0.2f}, 0.05f, kTanDark);
        for (int i = 0; i < 4; ++i) {
            const Vector3 a = Vector3Add({-0.19f, 0.105f, s * (0.175f + 0.062f * static_cast<float>(i % 2))}, Vector3Scale(n, 0.062f * static_cast<float>(i / 2)));
            b.tube(a, Vector3Add(a, Vector3Scale(f, 0.46f)), 0.0275f, 0.0275f, kOlive, 12);
            b.tube(Vector3Add(a, Vector3Scale(f, 0.455f)), Vector3Add(a, Vector3Scale(f, 0.468f)), 0.0235f, 0.02f, {206, 196, 170, Painted}, 12);
            b.tube(Vector3Add(a, Vector3Scale(f, 0.1f)), Vector3Add(a, Vector3Scale(f, 0.115f)), 0.0305f, 0.0305f, kTanDark, 12);
            b.tube(Vector3Add(a, Vector3Scale(f, 0.34f)), Vector3Add(a, Vector3Scale(f, 0.355f)), 0.0305f, 0.0305f, kTanDark, 12);
        }
        b.box({0.12f, 0.045f, s * 0.155f}, {0.13f, 0.05f, 0.04f}, kTanDark, 0.005f);
        b.tube({0.18f, 0.075f, s * 0.155f}, {0.48f, 0.12f, s * 0.155f}, 0.0095f, 0.0075f, kGun, 9);
        b.tube({0.45f, 0.1155f, s * 0.155f}, {0.495f, 0.122f, s * 0.155f}, 0.0125f, 0.0125f, kGun, 9);
    }
    // Tracking radar in front, search radar on a post behind
    b.tube({0.13f, 0.13f, 0}, {0.185f, 0.14f, 0}, 0.052f, 0.058f, kWhite, 18);
    b.tube({0.185f, 0.14f, 0}, {0.192f, 0.141f, 0}, 0.05f, 0.05f, {196, 200, 198, Painted}, 18);
    b.beam({-0.15f, 0.19f, 0}, {-0.15f, 0.31f, 0}, 0.035f, kTanDark);
    b.crate({-0.13f, 0.37f, 0}, {-0.165f, 0.37f, 0}, 0.34f, 0.125f, kTanDark);
    b.crate({-0.122f, 0.37f, 0}, {-0.13f, 0.37f, 0}, 0.32f, 0.105f, {186, 190, 184, Louver});
    b.box({0.03f, 0.2f, 0.045f}, {0.06f, 0.045f, 0.05f}, kTanDark, 0.006f);
    b.box({0.061f, 0.21f, 0.045f}, {0.004f, 0.025f, 0.034f}, kDarkGlass, 0);
    b.tube({-0.04f, 0.2f, -0.04f}, {-0.04f, 0.216f, -0.04f}, 0.045f, 0.042f, kTanDark, 14);
    b.tube({-0.18f, 0.2f, 0.09f}, {-0.23f, 0.62f, 0.1f}, 0.004f, 0.002f, kBlack, 6);
}

void pathfinders(Builder& b) {
    soldier(b, 0.16f, 0, 0.05f, {});
    soldier(b, -0.03f, 0.17f, 0.25f, {0, true});
    b.tube({0.11f, 0.2f, 0}, {0.09f, 0.42f, 0}, 0.006f, 0.003f, kBlack, 6);
}
void sentinel(Builder& b) {
    rifle(b);
    for (Vector2 p : {Vector2{0.16f, 0}, {0, -0.17f}, {-0.03f, 0.17f}, {-0.2f, -0.02f}}) {
        b.box({p.x - 0.03f, 0.21f, p.y}, {0.07f, 0.11f, 0.125f}, kSteelDark, 0.015f);
        b.box({p.x + 0.03f, 0.28f, p.y}, {0.025f, 0.022f, 0.064f}, kLamp, 0.005f);
    }
}
void siege(Builder& b) {
    mbt(b);
    for (float s : {-1.f, 1.f}) b.box({0, 0.21f, s * 0.38f}, {1.08f, 0.2f, 0.07f}, kSteelDark, 0.025f);
}
void walker(Builder& b) {
    for (float x : {-0.28f, 0.28f}) for (float s : {-1.f, 1.f}) {
        b.motion(x, 0.56f, 18 * s * (x > 0 ? 1 : -1), 0.5f);
        b.tube({x, 0.56f, s * 0.2f}, {x, 0.29f, s * 0.38f}, 0.12f, 0.085f, kOlive, 8);
        b.tube({x, 0.29f, s * 0.38f}, {1.3f * x, 0.08f, s * 0.38f}, 0.065f, 0.09f, kSteel, 8);
        b.box({1.3f * x, 0.05f, s * 0.38f}, {0.28f, 0.1f, 0.18f}, kSteelDark, 0.02f);
        b.still();
    }
    b.box({0, 0.54f, 0}, {0.84f, 0.32f, 0.52f}, kUniform, 0.065f);
    b.box({0.42f, 0.56f, 0}, {0.03f, 0.065f, 0.3f}, kLamp, 0.01f);
}
void battery(Builder& b) {
    recon(b);
    for (int i = -2; i <= 2; ++i)
        b.tube({-0.44f, 0.46f, 0.09f * i}, {0.24f, 0.75f, 0.09f * i}, 0.05f, 0.05f, kSteelDark, 8);
}
void lance(Builder& b) {
    recon(b);
    b.tube({-0.53f, 0.42f, 0}, {0.35f, 0.83f, 0}, 0.14f, 0.14f, kOlive, 12);
    b.tube({0.35f, 0.83f, 0}, {0.62f, 0.96f, 0}, 0.14f, 0.005f, kYellow, 12);
}
void quad(Builder& b) {
    b.box({0, 0, 0}, {0.44f, 0.17f, 0.26f}, kUniform, 0.045f);
    b.ball({0.16f, -0.09f, 0}, 0.085f, kDarkGlass, 10);
    for (float x : {-0.28f, 0.28f}) for (float z : {-0.29f, 0.29f}) {
        b.tube({0, 0, 0}, {x, 0.065f, z}, 0.035f, 0.025f, kSteel, 8);
        b.tube({x, 0.06f, z}, {x, 0.09f, z}, 0.17f, 0.17f, kSteelDark, 12);
    }
}
void strikeDrone(Builder& b) {
    b.tube({-0.55f, 0, 0}, {0.6f, 0, 0}, 0.06f, 0.115f, kUniform, 10);
    for (float s : {-1.f, 1.f}) {
        b.sheet({0.42f, 0, 0}, {-0.29f, 0, s * 0.7f}, {-0.38f, 0, s * 0.7f}, {-0.3f, 0.04f, 0}, kOlive);
        b.tube({-0.29f, -0.045f, s * 0.26f}, {0.18f, -0.045f, s * 0.26f}, 0.05f, 0.018f, kSteel, 8);
    }
}
void lift(Builder& b) {
    helicopterPlan().body(b);
    b.box({0, 0.12f, 0}, {0.8f, 0.32f, 0.43f}, kOlive, 0.05f);
    for (float s : {-1.f, 1.f}) b.box({0, 0.15f, s * 0.215f}, {0.38f, 0.22f, 0.02f}, kSteelDark, 0.008f);
}
void watch(Builder& b) {
    bomberPlan().body(b);
    b.tube({0, 0.14f, 0}, {0, 0.36f, 0}, 0.06f, 0.045f, kSteel, 8);
    b.tube({0, 0.36f, 0}, {0, 0.415f, 0}, 0.36f, 0.31f, kDarkGlass, 16);
}

}  // namespace

// Coaxial survey helicopter. The main rotor uses the existing independent heading.
static void scoutDrone(Builder& b) {
    b.tube({-0.21f, 0.19f, 0}, {0.12f, 0.19f, 0}, 0.04f, 0.108f, own(kWhite), 12);
    b.ball({0.12f, 0.19f, 0}, 0.107f, own(kWhite), 12, 0.91f);
    b.tube({0, 0.23f, 0}, {0, 0.34f, 0}, 0.042f, 0.022f, kSteelDark);
    b.tube({-0.17f, 0.2f, 0}, {-0.38f, 0.245f, 0}, 0.035f, 0.014f, kSteel);
    b.box({-0.35f, 0.185f, 0}, {0.065f, 0.12f, 0.018f}, own(kWhite), 0.005f);
    b.ball({0.146f, 0.092f, 0}, 0.057f, kSteelDark);
    b.tube({0.18f, 0.09f, 0}, {0.214f, 0.08f, 0}, 0.031f, 0.026f, kDarkGlass);
    for (float s : {-1.f, 1.f}) {
        b.tube({-0.165f, 0.015f, s*0.102f}, {0.17f, 0.015f, s*0.102f}, 0.009f, 0.009f, kSteelDark);
        for (float x : {-0.08f, 0.08f})
            b.tube({x, 0.16f, s*0.04f}, {x, 0.016f, s*0.102f}, 0.012f, 0.008f, kSteel);
        b.ball({0.09f, 0.19f, s*0.104f}, 0.014f, s > 0 ? Paint{255,52,28,Glass,64} : Paint{40,255,144,Glass,64});
    }
}

static void scoutRotor(Builder& b) {
    b.ball({0,0,0}, 0.035f, kSteelDark);
    for (float s : {-1.f, 1.f}) {
        b.box({s*0.208f, 0, 0}, {0.41f, 0.009f, 0.038f}, kSteelDark, 0.003f);
        b.box({s*0.406f, 0.001f, 0}, {0.034f, 0.01f, 0.039f}, kYellow, 0.002f);
    }
}

// Twin wave-piercing hulls, sensor mast and a low, unmanned instrument deck.
static void seaDrone(Builder& b) {
    for (float s : {-1.f, 1.f}) {
        const float z = s*0.126f;
        b.tube({-0.32f,0.014f,z}, {0.19f,0.014f,z}, 0.062f, 0.068f, own(kWhite), 10);
        b.tube({0.19f,0.014f,z}, {0.39f,0.05f,z}, 0.068f, 0.009f, own(kWhite), 10);
        b.tube({-0.32f,0,z}, {-0.36f,0,z}, 0.039f, 0.029f, kSteelDark);
        b.box({-0.04f,0.074f,z}, {0.37f,0.014f,0.026f}, kYellow,0.003f);
    }
    b.box({-0.035f,0.045f,0}, {0.41f,0.057f,0.257f}, own(kSteel),0.016f);
    b.box({0,0.102f,0}, {0.206f,0.065f,0.146f}, kWhite,0.018f);
    b.tube({-0.05f,0.155f,0}, {-0.05f,0.28f,0}, 0.024f,0.011f,kSteelDark);
    b.ball({-0.05f,0.28f,0},0.041f,kWhite,12,0.72f);
    b.ball({0.092f,0.158f,0},0.033f,kDarkGlass);
    b.ball({-0.05f,0.316f,0},0.012f,{255,170,60,Glass,64});
}

const std::vector<ModelPlan>& vehiclePlans() {
    static const std::vector<ModelPlan> plans = [] {
        std::vector<ModelPlan> p = {
        {rifle, nullptr, 0, 0, 0.33f, {}, {0.32f, 0.215f}},
        {antitank, nullptr, 0, 0, 0.33f, {}, {0.32f, 0.275f}},
        {recon, reconHead, -0.05f, 0.44f, 0.6f, {}, {0.28f, 0.53f}},
        {ifv, ifvHead, 0.0f, 0.36f, 0.6f, {}, {0.62f, 0.45f}},
        {mbt, mbtHead, 0.02f, 0.305f, 0.6f, {}, {1.06f, 0.405f}},
        {artillery, nullptr, 0, 0, 0.75f, {}, {1.14f, 0.72f}},
        {tanker, nullptr, 0, 0, 0.55f, {}},
        {antiair, antiairHead, -0.05f, 0.312f, 0.75f, {}, {0.3f, 0.55f}},
        helicopterPlan(), fighterPlan(), bomberPlan(),
        };
        p.insert(p.end(), shipPlans().begin(), shipPlans().end());
        p.push_back({extractor, extractorHead, kPumpX, kPumpY, 1.0f, {{{-0.3f, 0.46f, -0.12f}, Vent::Smoke}}});
        p.push_back({pathfinders, nullptr, 0, 0, 0.4f, {}});
        p.push_back({ifv, mbtHead, 0, 0.36f, 0.64f, {}, {1.06f, 0.46f}});
        p.push_back({siege, mbtHead, 0.02f, 0.305f, 0.6f, {}, {1.06f, 0.405f}});
        p.push_back({battery, nullptr, 0, 0, 0.8f, {}, {0.24f, 0.75f}});
        p.push_back({quad, nullptr, 0, 0, 0.2f, {}});
        p.push_back({strikeDrone, nullptr, 0, 0, 0.2f, {}});
        p.push_back({sentinel, nullptr, 0, 0, 0.35f, {}});
        p.push_back({walker, mbtHead, 0, 0.7f, 1.f, {}, {1.06f, 0.8f}});
        p.push_back({lance, nullptr, 0, 0, 0.98f, {}, {0.62f, 0.96f}});
        p.push_back(helicopterPlan());
        p.back().body = lift;
        p.push_back(bomberPlan());
        p.back().body = watch;
        p.push_back({scoutDrone, scoutRotor, 0, 0.34f, 0.4f, {}});
        p.push_back({seaDrone, nullptr, 0, 0, 0.33f, {}});
        return p;
    }();
    return plans;
}

// Lowered when the extractor sets to work: four jacks, and the hose from the wellhead to its deck. Same origin as the lorry.
void outriggers(Builder& b) {
    for (float x : {-0.68f, 0.2f}) for (float s : {-1.0f, 1.0f}) {
        b.box({x, 0.13f, s * 0.225f}, {0.05f, 0.045f, 0.13f}, kYellow, 0.004f);
        b.tube({x, 0.02f, s * 0.285f}, {x, 0.2f, s * 0.285f}, 0.016f, 0.016f, kSteel, 10);
        b.tube({x, 0.11f, s * 0.285f}, {x, 0.24f, s * 0.285f}, 0.026f, 0.026f, kYellow, 10);
        b.box({x, 0, s * 0.285f}, {0.11f, 0.022f, 0.11f}, kSteelDark, 0.004f);
    }
    b.pipe({{-0.95f, 0.16f, 0.13f}, {-0.94f, 0.1f, 0.2f}, {-0.82f, 0.05f, 0.24f}, {-0.76f, 0.14f, 0.18f}, {-0.66f, 0.225f, 0.14f}}, 0.022f, kBlack, 8);
}

void shell(Builder& b) {
    b.tube({-0.07f, 0, 0}, {0.04f, 0, 0}, 0.022f, 0.022f, kSteelDark, 10);
    b.tube({0.04f, 0, 0}, {0.1f, 0, 0}, 0.022f, 0.002f, kSteel, 10);
}

void missile(Builder& b) {
    b.tube({-0.1f, 0, 0}, {0.08f, 0, 0}, 0.017f, 0.017f, kOlive, 10);
    b.tube({0.08f, 0, 0}, {0.13f, 0, 0}, 0.017f, 0.003f, kBlack, 10);
    for (int i = 0; i < 4; ++i) {
        const float a = 0.785f + 1.571f * static_cast<float>(i), c = std::cos(a), s = std::sin(a);
        b.sheet({-0.1f, c * 0.015f, s * 0.015f}, {-0.05f, c * 0.015f, s * 0.015f}, {-0.085f, c * 0.05f, s * 0.05f}, {-0.11f, c * 0.05f, s * 0.05f}, kSteel);
    }
}
