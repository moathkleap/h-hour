// Helicopter, jets and the buildings that belong to them. All generic designs.
// The origin of an aircraft is on the ground between its wheels; the landing gear of the jets is the
// part that the renderer leaves out in the air, the rotor of the helicopter the part it turns.
#include "Models.h"

namespace {

constexpr float kPadTop = 0.06f;
constexpr Paint kSky{158, 166, 172, Armour, 128}, kSkyDark{112, 120, 128, Armour, 128}, kSlate{92, 98, 104, Armour, 128}, kSlateDark{66, 71, 77, Armour, 128}, kDrab{120, 118, 88, Armour, 128}, kDrabDark{88, 88, 66, Armour, 128};
constexpr Paint kCanopy{54, 74, 88, Glass}, kSoot{40, 40, 42, Steel}, kNozzle{92, 88, 84, Steel}, kGreen{80, 255, 120, Painted, 64}, kLineWhite{232, 230, 222, Painted}, kLineYellow{226, 176, 44, Painted}, kTar{74, 73, 74, Concrete}, kTarPale{116, 114, 110, Concrete};

void gearLeg(Builder& b, float x, float z, float top, float r, float width, bool twin) {
    b.tube({x, r, z}, {x + 0.012f, top, z * 0.86f}, 0.0095f, 0.012f, kSteel, 8);
    b.beam({x + 0.07f, top, z * 0.86f}, {x, r + 0.03f, z}, 0.008f, kSteelDark);
    for (float s : {-1.0f, 1.0f}) {
        if (!twin && s < 0) continue;
        const float c = twin ? z + s * 0.017f : z;
        b.tube({x, r, c - width / 2}, {x, r, c + width / 2}, r, r, kRubber, 14);
        b.tube({x, r, c - width / 2 - 0.002f}, {x, r, c + width / 2 + 0.002f}, r * 0.5f, r * 0.5f, kSteel, 10);
    }
}

void hungMissile(Builder& b, float x, float y, float z, float len, float r) {
    b.tube({x - len / 2, y, z}, {x + len * 0.38f, y, z}, r, r, kWhite, 9);
    b.tube({x + len * 0.38f, y, z}, {x + len / 2, y, z}, r, 0.002f, kSoot, 9);
    for (float x0 : {x - len * 0.48f, x + len * 0.18f})
        for (float s : {-1.0f, 1.0f}) {
            b.sheet({x0, y, z + s * r}, {x0 + 0.035f, y, z + s * r}, {x0 + 0.008f, y, z + s * r * 3.2f}, {x0 - 0.008f, y, z + s * r * 3.2f}, kSteel);
            b.sheet({x0, y + s * r, z}, {x0 + 0.035f, y + s * r, z}, {x0 + 0.008f, y + s * r * 3.2f, z}, {x0 - 0.008f, y + s * r * 3.2f, z}, kSteel);
        }
}

// ---------------------------------------------------------------- fighter: twin engines, twin fins

void fighter(Builder& b) {
    const float y = 0.185f;
    b.body({{0.64f, y, 0.002f, 0.002f}, {0.6f, y, 0.013f, 0.013f}, {0.54f, y + 0.002f, 0.024f, 0.025f}, {0.46f, y + 0.004f, 0.034f, 0.037f}}, kSkyDark, 18);  // radome
    b.body({{0.46f, y + 0.004f, 0.034f, 0.037f}, {0.36f, y + 0.006f, 0.043f, 0.049f, 2.2f}, {0.24f, y + 0.006f, 0.052f, 0.053f, 2.4f}, {0.1f, y + 0.004f, 0.075f, 0.052f, 2.8f}, {-0.06f, y, 0.098f, 0.05f, 3}, {-0.3f, y, 0.104f, 0.046f, 3}, {-0.47f, y, 0.094f, 0.04f, 3}}, kSky, 24);
    b.tube({0.63f, y, 0}, {0.7f, y, 0}, 0.003f, 0.0015f, kSoot, 6);
    // Cockpit: glass over a dark sill, spine behind it
    b.body({{0.42f, y + 0.036f, 0.005f, 0.004f}, {0.37f, y + 0.046f, 0.024f, 0.022f}, {0.3f, y + 0.052f, 0.031f, 0.036f}, {0.22f, y + 0.05f, 0.03f, 0.034f}, {0.13f, y + 0.046f, 0.022f, 0.016f}}, kCanopy, 18);
    b.beam({0.315f, y + 0.05f, 0.032f}, {0.315f, y + 0.089f, 0}, 0.005f, kSkyDark);
    b.beam({0.315f, y + 0.05f, -0.032f}, {0.315f, y + 0.089f, 0}, 0.005f, kSkyDark);
    b.body({{0.15f, y + 0.046f, 0.022f, 0.012f}, {0.02f, y + 0.046f, 0.026f, 0.018f}, {-0.3f, y + 0.04f, 0.022f, 0.012f}}, kSky, 12);
    for (float s : {-1.0f, 1.0f}) {
        // Raked intake with a dark mouth
        b.enter({0, 0, s * 0.088f});
        b.hull({{0.2f, y + 0.034f}, {0.13f, y - 0.05f}, {-0.2f, y - 0.05f}, {-0.2f, y + 0.034f}}, 0.03f, kSky);
        b.leave();
        b.face({{0.2025f, y + 0.028f, s * 0.063f}, {0.2025f, y + 0.028f, s * 0.113f}, {0.1335f, y - 0.044f, s * 0.113f}, {0.1335f, y - 0.044f, s * 0.063f}}, {0, y, s * 0.088f}, kSoot);
        // Engine and nozzle
        b.tube({-0.36f, y, s * 0.05f}, {-0.52f, y, s * 0.05f}, 0.047f, 0.044f, kSky, 18, false);
        b.tube({-0.52f, y, s * 0.05f}, {-0.6f, y, s * 0.05f}, 0.044f, 0.034f, kNozzle, 18, false);
        b.tube({-0.53f, y, s * 0.05f}, {-0.602f, y, s * 0.05f}, 0.031f, 0.031f, kSoot, 14);
        // Wing with flaps, strake, tailplane, fin
        b.wing({0.11f, -0.36f, 0.03f, {0, y + 0.018f, s * 0.098f}}, {-0.16f, -0.31f, 0.012f, {0, y + 0.012f, s * 0.46f}}, kSky);
        b.wing({0.3f, 0.02f, 0.014f, {0, y + 0.026f, s * 0.045f}}, {0.08f, 0.02f, 0.008f, {0, y + 0.02f, s * 0.125f}}, kSky);
        b.box({-0.305f, y + 0.024f, s * 0.25f}, {0.007f, 0.004f, 0.27f}, kSkyDark, 0);
        b.wing({-0.41f, -0.58f, 0.018f, {0, y, s * 0.09f}}, {-0.54f, -0.62f, 0.008f, {0, y - 0.004f, s * 0.265f}}, kSkyDark);
        b.wing({-0.25f, -0.5f, 0.02f, {0, y + 0.036f, s * 0.082f}}, {-0.44f, -0.545f, 0.009f, {0, y + 0.235f, s * 0.122f}}, kTeam, {0, 0, 1});
        b.box({-0.49f, y + 0.24f, s * 0.123f}, {0.1f, 0.012f, 0.009f}, kSkyDark, 0.002f);
        // Team flash and national-style bar on the wing, wing-tip rails, stores
        b.face({{-0.13f, y + 0.0295f, s * 0.31f}, {-0.31f, y + 0.0215f, s * 0.31f}, {-0.312f, y + 0.0195f, s * 0.39f}, {-0.162f, y + 0.0245f, s * 0.39f}}, {0, -1, 0}, kTeam);
        b.tube({-0.33f, y + 0.012f, s * 0.463f}, {-0.14f, y + 0.012f, s * 0.463f}, 0.006f, 0.006f, kSkyDark, 8);
        hungMissile(b, -0.2f, y + 0.012f, s * 0.482f, 0.2f, 0.0095f);
        b.beam({-0.13f, y + 0.01f, s * 0.3f}, {-0.15f, y - 0.03f, s * 0.3f}, 0.014f, kSkyDark);
        hungMissile(b, -0.13f, y - 0.038f, s * 0.3f, 0.23f, 0.011f);
        b.ball({-0.15f, y + 0.012f, s * 0.472f}, 0.007f, s < 0 ? kBeacon : kGreen, 6);
    }
    b.tube({-0.02f, y - 0.066f, 0}, {-0.27f, y - 0.066f, 0}, 0.026f, 0.021f, kSkyDark, 14);  // belly tank
    b.ball({-0.02f, y - 0.066f, 0}, 0.026f, kSkyDark, 12);
    b.box({0.2f, y + 0.0f, 0.052f}, {0.055f, 0.009f, 0.004f}, kSoot, 0);  // gun port
}

void fighterGear(Builder& b) {
    gearLeg(b, 0.36f, 0, 0.15f, 0.028f, 0.018f, false);
    for (float s : {-1.0f, 1.0f}) {
        gearLeg(b, -0.12f, s * 0.115f, 0.15f, 0.036f, 0.024f, false);
        b.sheet({-0.19f, 0.145f, s * 0.13f}, {-0.05f, 0.145f, s * 0.13f}, {-0.05f, 0.09f, s * 0.145f}, {-0.19f, 0.09f, s * 0.145f}, kSky);
    }
    b.sheet({0.37f, 0.145f, 0.022f}, {0.46f, 0.145f, 0.022f}, {0.46f, 0.1f, 0.034f}, {0.37f, 0.1f, 0.034f}, kSky);
}

// ---------------------------------------------------------------- strike aircraft: broad cranked delta, bombs under the wing

void bomber(Builder& b) {
    const float y = 0.2f;
    b.body({{0.68f, y - 0.004f, 0.002f, 0.002f}, {0.63f, y - 0.003f, 0.02f, 0.014f, 2.2f}, {0.55f, y, 0.036f, 0.028f, 2.4f}, {0.42f, y + 0.004f, 0.052f, 0.044f, 2.4f}, {0.26f, y + 0.004f, 0.066f, 0.054f, 2.5f}, {0.06f, y, 0.105f, 0.056f, 2.8f}, {-0.2f, y, 0.13f, 0.054f, 3}, {-0.44f, y, 0.115f, 0.044f, 3}, {-0.54f, y, 0.1f, 0.036f, 3}}, kSlate, 24);
    // Two crew under one long canopy
    b.body({{0.5f, y + 0.026f, 0.006f, 0.004f}, {0.44f, y + 0.038f, 0.028f, 0.024f}, {0.36f, y + 0.046f, 0.036f, 0.036f}, {0.25f, y + 0.046f, 0.036f, 0.036f}, {0.12f, y + 0.042f, 0.026f, 0.018f}}, kCanopy, 18);
    for (float x : {0.37f, 0.27f}) for (float s : {-1.0f, 1.0f}) b.beam({x, y + 0.044f, s * 0.037f}, {x, y + 0.083f, 0}, 0.006f, kSlateDark);
    b.body({{0.15f, y + 0.042f, 0.028f, 0.014f}, {-0.05f, y + 0.046f, 0.036f, 0.024f}, {-0.44f, y + 0.032f, 0.024f, 0.012f}}, kSlateDark, 12);
    for (float s : {-1.0f, 1.0f}) {
        b.enter({0, 0, s * 0.112f});
        b.hull({{0.18f, y + 0.04f}, {0.1f, y - 0.052f}, {-0.3f, y - 0.05f}, {-0.3f, y + 0.036f}}, 0.036f, kSlate);
        b.leave();
        b.face({{0.1825f, y + 0.034f, s * 0.081f}, {0.1825f, y + 0.034f, s * 0.143f}, {0.1035f, y - 0.046f, s * 0.143f}, {0.1035f, y - 0.046f, s * 0.081f}}, {0, y, s * 0.112f}, kSoot);
        b.tube({-0.46f, y, s * 0.056f}, {-0.6f, y, s * 0.056f}, 0.05f, 0.042f, kNozzle, 18, false);
        b.tube({-0.5f, y, s * 0.056f}, {-0.602f, y, s * 0.056f}, 0.038f, 0.038f, kSoot, 14);
        // Cranked delta: steep inner part, flatter outer panel
        b.wing({0.3f, -0.45f, 0.036f, {0, y + 0.004f, s * 0.1f}}, {-0.02f, -0.45f, 0.026f, {0, y + 0.004f, s * 0.27f}}, kSlate);
        b.wing({-0.02f, -0.45f, 0.026f, {0, y + 0.004f, s * 0.27f}}, {-0.27f, -0.41f, 0.01f, {0, y - 0.004f, s * 0.52f}}, kSlateDark);
        b.box({-0.4f, y + 0.012f, s * 0.31f}, {0.008f, 0.005f, 0.36f}, kSoot, 0);
        b.wing({-0.26f, -0.53f, 0.022f, {0, y + 0.036f, s * 0.108f}}, {-0.45f, -0.57f, 0.01f, {0, y + 0.2f, s * 0.172f}}, kTeam, {0, 0, 1});
        b.face({{-0.12f, y + 0.0175f, s * 0.32f}, {-0.37f, y + 0.0135f, s * 0.32f}, {-0.37f, y + 0.012f, s * 0.41f}, {-0.2f, y + 0.015f, s * 0.41f}}, {0, -1, 0}, kTeam);
        // Bombs on their racks
        for (float z : {0.21f, 0.34f}) {
            const float x = z < 0.3f ? -0.1f : -0.2f;
            b.beam({x, y, s * z}, {x, y - 0.05f, s * z}, 0.018f, kSlateDark);
            b.body({{x + 0.13f, y - 0.07f, 0.003f, 0.003f, 2, s * z}, {x + 0.1f, y - 0.07f, 0.016f, 0.016f, 2, s * z}, {x + 0.02f, y - 0.07f, 0.024f, 0.024f, 2, s * z}, {x - 0.07f, y - 0.07f, 0.017f, 0.017f, 2, s * z}, {x - 0.12f, y - 0.07f, 0.009f, 0.009f, 2, s * z}}, kDrab, 12);
            for (float k : {-1.0f, 1.0f}) {
                b.sheet({x - 0.12f, y - 0.07f, s * z}, {x - 0.07f, y - 0.07f, s * z}, {x - 0.1f, y - 0.07f + k * 0.03f, s * z + 0.03f}, {x - 0.13f, y - 0.07f + k * 0.03f, s * z + 0.03f}, kDrabDark);
                b.sheet({x - 0.12f, y - 0.07f, s * z}, {x - 0.07f, y - 0.07f, s * z}, {x - 0.1f, y - 0.07f + k * 0.03f, s * z - 0.03f}, {x - 0.13f, y - 0.07f + k * 0.03f, s * z - 0.03f}, kDrabDark);
            }
        }
        b.ball({-0.29f, y - 0.002f, s * 0.522f}, 0.008f, s < 0 ? kBeacon : kGreen, 6);
    }
    b.box({0.52f, y - 0.046f, 0}, {0.05f, 0.028f, 0.036f}, kSoot, 0.008f);  // sight under the nose
    b.tube({0.67f, y - 0.004f, 0}, {0.74f, y - 0.004f, 0}, 0.003f, 0.0015f, kSoot, 6);
}

void bomberGear(Builder& b) {
    gearLeg(b, 0.4f, 0, 0.17f, 0.03f, 0.016f, true);
    for (float s : {-1.0f, 1.0f}) {
        gearLeg(b, -0.16f, s * 0.15f, 0.165f, 0.042f, 0.022f, true);
        b.sheet({-0.24f, 0.16f, s * 0.165f}, {-0.08f, 0.16f, s * 0.165f}, {-0.08f, 0.1f, s * 0.18f}, {-0.24f, 0.1f, s * 0.18f}, kSlate);
    }
}

// ---------------------------------------------------------------- attack helicopter: two seats in steps, stub wings

void helicopter(Builder& b) {
    // Slim armoured body, engine cowlings, boom
    b.body({{0.53f, 0.16f, 0.012f, 0.012f}, {0.5f, 0.162f, 0.036f, 0.034f, 2.4f}, {0.42f, 0.17f, 0.05f, 0.052f, 2.8f}, {0.26f, 0.19f, 0.06f, 0.072f, 3}, {0.05f, 0.21f, 0.068f, 0.09f, 3}, {-0.14f, 0.225f, 0.062f, 0.08f, 2.8f}, {-0.27f, 0.255f, 0.036f, 0.046f, 2.4f}, {-0.6f, 0.28f, 0.019f, 0.026f}, {-0.7f, 0.29f, 0.015f, 0.024f}}, kDrab, 22);
    b.body({{0.42f, 0.215f, 0.006f, 0.004f}, {0.37f, 0.228f, 0.03f, 0.026f, 2.6f}, {0.29f, 0.24f, 0.037f, 0.038f, 2.8f}, {0.22f, 0.248f, 0.037f, 0.034f, 2.6f}}, kCanopy, 14);   // gunner
    b.body({{0.27f, 0.265f, 0.02f, 0.012f}, {0.22f, 0.283f, 0.036f, 0.036f, 2.8f}, {0.13f, 0.292f, 0.04f, 0.044f, 2.8f}, {0.05f, 0.29f, 0.036f, 0.034f, 2.6f}}, kCanopy, 14);  // pilot
    for (float s : {-1.0f, 1.0f}) {
        b.beam({0.33f, 0.232f, s * 0.037f}, {0.33f, 0.266f, s * 0.018f}, 0.007f, kDrabDark);
        b.beam({0.18f, 0.285f, s * 0.041f}, {0.18f, 0.326f, s * 0.022f}, 0.007f, kDrabDark);
        b.body({{0.1f, 0.3f, 0.02f, 0.022f, 2.6f, s * 0.072f}, {0.06f, 0.302f, 0.032f, 0.036f, 2.8f, s * 0.076f}, {-0.1f, 0.302f, 0.034f, 0.036f, 2.8f, s * 0.074f}, {-0.2f, 0.298f, 0.024f, 0.026f, 2.4f, s * 0.068f}}, kDrabDark, 14);
        b.tube({0.1f, 0.3f, s * 0.072f}, {0.103f, 0.3f, s * 0.072f}, 0.019f, 0.019f, kSoot, 12);
        b.tube({-0.18f, 0.302f, s * 0.078f}, {-0.23f, 0.31f, s * 0.108f}, 0.021f, 0.023f, kNozzle, 12);
        b.tube({-0.226f, 0.309f, s * 0.106f}, {-0.232f, 0.31f, s * 0.11f}, 0.018f, 0.018f, kSoot, 12);
        // Stub wing: rocket pod outside, missiles inside
        b.wing({0.05f, -0.09f, 0.026f, {0, 0.2f, s * 0.06f}}, {0.02f, -0.08f, 0.014f, {0, 0.192f, s * 0.25f}}, kDrab);
        b.box({-0.03f, 0.2f, s * 0.225f}, {0.07f, 0.008f, 0.04f}, kTeam, 0.001f);
        b.tube({-0.1f, 0.152f, s * 0.226f}, {0.07f, 0.152f, s * 0.226f}, 0.029f, 0.029f, kDrabDark, 14);
        for (int i = 0; i < 7; ++i) { const float a = 1.047f * static_cast<float>(i), r = i == 6 ? 0 : 0.018f; b.tube({0.07f, 0.152f + std::sin(a) * r, s * 0.226f + std::cos(a) * r}, {0.0725f, 0.152f + std::sin(a) * r, s * 0.226f + std::cos(a) * r}, 0.0062f, 0.0062f, kSoot, 6); }
        b.beam({-0.02f, 0.19f, s * 0.145f}, {-0.02f, 0.165f, s * 0.145f}, 0.014f, kSteelDark);
        for (float dy : {0.135f, 0.163f}) for (float dz : {0.13f, 0.16f}) {
            b.tube({-0.1f, dy, s * dz}, {0.055f, dy, s * dz}, 0.0095f, 0.0095f, kBlack, 8);
            b.ball({0.055f, dy, s * dz}, 0.0092f, kGun, 8);
        }
        // Fixed main wheels on trailing arms
        b.beam({0.14f, 0.15f, s * 0.06f}, {0.1f, 0.045f, s * 0.115f}, 0.02f, kDrabDark);
        b.beam({0.08f, 0.17f, s * 0.066f}, {0.1f, 0.05f, s * 0.115f}, 0.012f, kSteel);
        b.tube({0.1f, 0.04f, s * 0.1f}, {0.1f, 0.04f, s * 0.13f}, 0.04f, 0.04f, kRubber, 14);
        b.tube({0.1f, 0.04f, s * 0.098f}, {0.1f, 0.04f, s * 0.132f}, 0.02f, 0.02f, kSteelDark, 10);
        b.wing({-0.64f, -0.72f, 0.012f, {0, 0.3f, 0}}, {-0.66f, -0.72f, 0.007f, {0, 0.3f, s * 0.12f}}, kDrabDark);
        b.ball({-0.03f, 0.196f, s * 0.255f}, 0.007f, s < 0 ? kBeacon : kGreen, 6);
    }
    // Rotor mast and gearbox, sensor turret, chin gun
    b.body({{0.1f, 0.34f, 0.02f, 0.01f}, {0.04f, 0.345f, 0.034f, 0.03f, 2.4f}, {-0.1f, 0.342f, 0.034f, 0.028f, 2.4f}, {-0.22f, 0.32f, 0.018f, 0.014f}}, kDrabDark, 14);
    b.tube({0, 0.35f, 0}, {0, 0.44f, 0}, 0.017f, 0.012f, kSteelDark, 10);
    b.ball({0.525f, 0.162f, 0}, 0.03f, kSkyDark, 14);
    b.box({0.55f, 0.156f, 0}, {0.008f, 0.02f, 0.026f}, kCanopy, 0);
    b.tube({0.33f, 0.118f, 0}, {0.33f, 0.09f, 0}, 0.022f, 0.026f, kDrabDark, 12);
    b.box({0.32f, 0.078f, 0}, {0.09f, 0.022f, 0.02f}, kGun, 0.004f);
    b.tube({0.36f, 0.088f, 0}, {0.5f, 0.086f, 0}, 0.006f, 0.005f, kGun, 8);
    // Fin with team colour, tail wheel, tail rotor turning on its left side
    b.wing({-0.61f, -0.77f, 0.024f, {0, 0.28f, 0}}, {-0.74f, -0.84f, 0.012f, {0, 0.47f, 0}}, kTeam, {0, 0, 1});
    b.wing({-0.63f, -0.74f, 0.018f, {0, 0.285f, 0}}, {-0.7f, -0.75f, 0.01f, {0, 0.19f, 0}}, kDrabDark, {0, 0, 1});
    b.beam({-0.6f, 0.265f, 0}, {-0.66f, 0.05f, 0}, 0.012f, kSteel);
    b.tube({-0.67f, 0.028f, -0.008f}, {-0.67f, 0.028f, 0.008f}, 0.028f, 0.028f, kRubber, 12);
    const float hx = -0.765f, hy = 0.42f;
    b.tube({hx, hy, 0}, {hx, hy, -0.045f}, 0.013f, 0.01f, kSteelDark, 10);
    b.motion(hx, hy, 46);
    for (int i = 0; i < 4; ++i) {
        const float a = 0.4f + 1.5708f * static_cast<float>(i), c = std::cos(a), s = std::sin(a);
        b.sheet({hx + c * 0.012f - s * 0.012f, hy + s * 0.012f + c * 0.012f, -0.042f}, {hx + c * 0.012f + s * 0.012f, hy + s * 0.012f - c * 0.012f, -0.036f}, {hx + c * 0.125f + s * 0.011f, hy + s * 0.125f - c * 0.011f, -0.038f}, {hx + c * 0.125f - s * 0.011f, hy + s * 0.125f + c * 0.011f, -0.042f}, kBlack);
    }
    b.still();
    b.box({0.02f, 0.13f, 0.071f}, {0.13f, 0.045f, 0.004f}, kTeam, 0.001f);
    b.box({0.02f, 0.13f, -0.071f}, {0.13f, 0.045f, 0.004f}, kTeam, 0.001f);
    b.beam({-0.42f, 0.295f, 0}, {-0.44f, 0.36f, 0}, 0.004f, kBlack);
}

void rotor(Builder& b) {
    b.tube({0, -0.012f, 0}, {0, 0.022f, 0}, 0.03f, 0.022f, kSteelDark, 12);
    b.ball({0, 0.03f, 0}, 0.022f, kSkyDark, 10, 0.7f);
    for (int i = 0; i < 4; ++i) {
        b.enter({0, 0, 0}, 1.5708f * static_cast<float>(i));
        b.box({0.06f, -0.004f, 0}, {0.09f, 0.012f, 0.018f}, kSteel, 0.002f);
        // Blades droop slightly, their tips are yellow
        b.sheet({0.1f, 0.003f, -0.019f}, {0.1f, 0.008f, 0.019f}, {0.5f, -0.012f, 0.019f}, {0.5f, -0.017f, -0.019f}, kBlack);
        b.sheet({0.5f, -0.017f, -0.019f}, {0.5f, -0.012f, 0.019f}, {0.545f, -0.016f, 0.014f}, {0.545f, -0.021f, -0.019f}, kLineYellow);
        b.leave();
    }
}

// ---------------------------------------------------------------- air base, 6 x 4: runway north, stands in the middle, hangars south

void paint(Builder& b, float x, float z, float w, float h, Paint c, float y = 0) { b.box({x, kPadTop - 0.008f + y, z}, {w, 0.012f, h}, c, 0); }

void hangar(Builder& b, float x, float z, float w, float depth) {
    const int n = 14;
    const float r = w / 2, h = 0.5f, y0 = kPadTop, back = z + depth / 2, front = z - depth / 2;
    const auto arch = [&](int i, float k) { const float a = PI * static_cast<float>(i) / n; return Vector3{x - std::cos(a) * r * k, y0 + 0.12f + std::pow(std::sin(a), 0.75f) * (h - 0.12f) * k, 0}; };
    for (float s : {-1.0f, 1.0f}) b.box({x + s * r, y0, z}, {0.05f, 0.14f, depth}, kConcreteDark, 0.006f);
    for (int i = 0; i < n; ++i) {
        Vector3 p = arch(i, 1), q = arch(i + 1, 1);
        b.sheet({p.x, p.y, front}, {q.x, q.y, front}, {q.x, q.y, back}, {p.x, p.y, back}, i == 6 || i == 7 ? kTeamSheet : own(kSheetTan));
        for (float fz : {front, back}) {  // ribs at both ends
            const Vector3 u = arch(i, 1.045f), v = arch(i + 1, 1.045f);
            b.sheet({p.x, p.y, fz}, {q.x, q.y, fz}, {v.x, v.y, fz}, {u.x, u.y, fz}, kSteelDark);
        }
        b.sheet({p.x, p.y, back - 0.01f}, {q.x, q.y, back - 0.01f}, {q.x, y0, back - 0.01f}, {p.x, y0, back - 0.01f}, own(kSheet));
    }
    // Doors slid open to both sides, floor, lamps, tool benches inside
    for (float s : {-1.0f, 1.0f}) for (int i = 0; i < 2; ++i) b.box({x + s * (r - 0.09f - 0.06f * static_cast<float>(i)), y0, front - 0.02f - 0.018f * static_cast<float>(i)}, {0.16f, 0.3f, 0.014f}, {150, 152, 148, Corrugated}, 0.002f);
    b.beam({x - r, y0 + 0.31f, front - 0.03f}, {x + r, y0 + 0.31f, front - 0.03f}, 0.02f, kSteelDark);
    paint(b, x, z, w - 0.1f, depth, {150, 148, 142, Concrete});
    for (float s : {-0.25f, 0.25f}) b.box({x + s * w, y0 + 0.36f, front + 0.12f}, {0.08f, 0.015f, 0.05f}, kLamp, 0);
    b.box({x - w * 0.3f, y0, back - 0.1f}, {0.2f, 0.1f, 0.08f}, kRed, 0.004f);
    b.box({x + w * 0.25f, y0, back - 0.1f}, {0.24f, 0.07f, 0.1f}, kSteelDark, 0.004f);
}

void fuelTruck(Builder& b, float x, float z, float yaw) {
    b.enter({x, kPadTop, z}, yaw);
    b.box({-0.04f, 0.07f, 0}, {0.5f, 0.025f, 0.13f}, kSteelDark, 0.003f);
    b.hull({{0.13f, 0.08f}, {0.27f, 0.08f}, {0.27f, 0.16f}, {0.24f, 0.24f}, {0.13f, 0.25f}}, 0.075f, kYellow, 0.17f, 0.008f);
    b.box({0.258f, 0.165f, 0}, {0.02f, 0.05f, 0.12f}, kCanopy, 0);
    b.body({{0.1f, 0.175f, 0.05f, 0.05f}, {0.09f, 0.175f, 0.078f, 0.07f, 2.4f}, {-0.27f, 0.175f, 0.078f, 0.07f, 2.4f}, {-0.28f, 0.175f, 0.05f, 0.05f}}, kWhite, 16);
    for (float wx : {-0.21f, -0.12f, 0.19f}) for (float s : {-1.0f, 1.0f}) b.wheel(wx, s * 0.062f, 0.045f, 0.035f, s);
    b.leave();
}

void airbase(Builder& b) {
    b.slab({0, -0.7f, 0}, {5.94f, 0.7f + kPadTop, 3.94f}, kConcreteDark, kPad, 0.02f);
    // Runway with threshold bars, numbers' worth of touch-down marks, centre line and edge lights
    const float run = -1.4f, taxi = -0.6f, stand = 0.45f;
    paint(b, 0, run, 5.82f, 0.62f, kTar);
    for (float s : {-1.0f, 1.0f}) {
        paint(b, 0, run + s * 0.285f, 5.7f, 0.016f, kLineWhite, 0.002f);
        for (int i = 0; i < 6; ++i) paint(b, s * 2.72f, run - 0.2f + 0.08f * static_cast<float>(i), 0.22f, 0.04f, kLineWhite, 0.002f);
        for (float z : {-0.12f, 0.12f}) paint(b, s * 1.95f, run + z, 0.26f, 0.05f, kLineWhite, 0.002f);
        // Dark rubber where the wheels touch down
        paint(b, s * 1.6f, run, 0.9f, 0.15f, {52, 51, 52, Concrete}, 0.001f);
        paint(b, s * 2.65f, (run + taxi) / 2, 0.34f, 0.6f, kTarPale, 0.0005f);
        paint(b, s * 2.65f, (run + taxi) / 2, 0.018f, 0.8f, kLineYellow, 0.003f);
        for (int i = 0; i < 9; ++i) { b.box({-2.8f + 0.7f * static_cast<float>(i), kPadTop, run + s * 0.335f}, {0.03f, 0.022f, 0.03f}, kLamp, 0); }
        for (int i = 0; i < 5; ++i) b.box({s * 2.9f, kPadTop, run - 0.2f + 0.1f * static_cast<float>(i)}, {0.03f, 0.024f, 0.03f}, s > 0 ? kBeacon : kGreen, 0);
    }
    for (int i = -4; i <= 4; ++i) paint(b, 0.36f * static_cast<float>(i), run, 0.2f, 0.022f, kLineWhite, 0.002f);
    // Taxiway and four stands
    paint(b, 0, taxi, 5.62f, 0.32f, kTarPale);
    paint(b, 0, taxi, 5.32f, 0.018f, kLineYellow, 0.003f);
    for (int i = 0; i < 4; ++i) {
        const float x = (static_cast<float>(i) - 1.5f) * 1.2f;
        paint(b, x, stand + 0.02f, 1.04f, 1.22f, {158, 153, 142, Concrete});
        paint(b, x, (taxi + stand) / 2 + 0.05f, 0.018f, stand - taxi + 0.1f, kLineYellow, 0.003f);
        paint(b, x, stand + 0.12f, 0.24f, 0.018f, kLineYellow, 0.003f);
        for (float s : {-1.0f, 1.0f}) {
            paint(b, x + s * 0.52f, stand + 0.02f, 0.014f, 1.22f, kLineWhite, 0.003f);
            paint(b, x + s * 0.13f, stand + 0.2f, 0.02f, 0.02f, kSoot, 0.004f);
        }
    }
    for (float x : {-1.2f, 0.0f, 1.2f}) {  // equipment between the stands
        b.box({x + 0.02f, kPadTop, 0.98f}, {0.13f, 0.09f, 0.08f}, kYellow, 0.008f);
        b.box({x + 0.02f, 0.14f, 0.98f}, {0.09f, 0.02f, 0.05f}, kVent, 0.002f);
        b.box({x, kPadTop, 0.84f}, {0.05f, 0.06f, 0.05f}, kRed, 0.006f);
    }
    // Hangars, tower, offices, fuel
    for (float x : {-1.35f, -0.1f}) hangar(b, x, 1.55f, 1.05f, 0.72f);
    const float tx = 2.35f, tz = 1.35f;
    b.walls({1.25f, kPadTop, 1.62f}, {1.15f, 0.36f, 0.52f}, Office, kWallPale, 2, 0.14f, own(kRoofPale), 0.05f);
    b.box({1.25f, 0.4f, 1.62f}, {1.19f, 0.045f, 0.56f}, kTeam, 0.005f);
    b.cooler({1.0f, 0.42f, 1.6f}, 1); b.cooler({1.5f, 0.42f, 1.68f}, 1);
    b.walls({tx, kPadTop, tz}, {0.36f, 1.0f, 0.36f}, Facade, kWallPale, 4, 0.16f, own(kRoof), 0);
    const auto ring = [&](float r) { std::vector<Vector2> p; for (int i = 0; i < 8; ++i) { const float a = 0.3927f + 0.7854f * static_cast<float>(i); p.push_back({tx + std::cos(a) * r, tz + std::sin(a) * r}); } return p; };
    b.loft(ring(0.24f), ring(0.33f), 1.04f, 1.12f, kConcrete, kConcrete);
    b.loft(ring(0.27f), ring(0.33f), 1.12f, 1.33f, {112, 146, 166, Glass}, kSteelDark);
    for (int i = 0; i < 8; ++i) { const auto lo = ring(0.275f), hi = ring(0.335f); const size_t k = static_cast<size_t>(i); b.beam({lo[k].x, 1.12f, lo[k].y}, {hi[k].x, 1.33f, hi[k].y}, 0.016f, kWhite); }
    b.loft(ring(0.37f), ring(0.34f), 1.33f, 1.39f, kTeam, own(kRoofPale));
    b.railing({{tx - 0.3f, 1.12f, tz - 0.3f}, {tx + 0.3f, 1.12f, tz - 0.3f}, {tx + 0.3f, 1.12f, tz + 0.3f}, {tx - 0.3f, 1.12f, tz + 0.3f}, {tx - 0.3f, 1.12f, tz - 0.3f}}, 0.07f, kSteel);
    b.tube({tx, 1.39f, tz}, {tx, 1.85f, tz}, 0.01f, 0.005f, kSteel, 8);
    b.ball({tx, 1.87f, tz}, 0.02f, kBeacon, 8);
    b.dish({tx - 0.14f, 1.39f, tz + 0.1f}, 0.1f, 2.4f, 0.6f);
    for (float s : {-0.12f, 0.1f}) b.tube({tx + s, 1.39f, tz - 0.12f}, {tx + s, 1.6f, tz - 0.12f}, 0.004f, 0.003f, kSteel, 6);
    b.storageTank({-2.5f, kPadTop, 1.6f}, 0.24f, 0.36f, {216, 212, 200, Steel}, kTeam);
    b.tube({-2.72f, 0.17f, 1.12f}, {-2.32f, 0.17f, 1.12f}, 0.08f, 0.08f, kWhite, 16);
    for (float x : {-2.64f, -2.4f}) b.box({x, kPadTop, 1.12f}, {0.03f, 0.08f, 0.12f}, kConcreteDark, 0.004f);
    b.pipe({{-2.5f, 0.12f, 1.36f}, {-2.5f, 0.12f, 1.22f}}, 0.016f, kRustPipe, 8);
    b.box({-2.5f, kPadTop, 1.92f}, {0.8f, 0.08f, 0.03f}, kConcrete, 0.004f);
    b.box({-2.9f, kPadTop, 1.5f}, {0.03f, 0.08f, 0.86f}, kConcrete, 0.004f);
    fuelTruck(b, -2.62f, 0.62f, 1.4f);
    fuelTruck(b, 2.66f, 0.55f, -1.7f);
    // Bomb trolleys, windsock, lamps, blast fence behind the runway end
    b.enter({0.62f, kPadTop, 1.22f}, 0.2f);
    b.box({0, 0.03f, 0}, {0.26f, 0.015f, 0.12f}, kSteelDark, 0.002f);
    for (float z : {-0.035f, 0.035f}) b.body({{0.14f, 0.065f, 0.003f, 0.003f, 2, z}, {0.09f, 0.065f, 0.024f, 0.024f, 2, z}, {-0.06f, 0.065f, 0.022f, 0.022f, 2, z}, {-0.13f, 0.065f, 0.008f, 0.008f, 2, z}}, kDrab, 10);
    b.leave();
    b.tube({2.84f, kPadTop, -0.25f}, {2.84f, 0.5f, -0.25f}, 0.01f, 0.007f, kSteel, 8);
    b.body({{2.85f, 0.48f, 0.034f, 0.034f, 2, -0.25f}, {2.93f, 0.47f, 0.027f, 0.027f, 2, -0.24f}, {3.0f, 0.45f, 0.02f, 0.02f, 2, -0.23f}}, {232, 110, 40, Cloth}, 10);
    for (float x : {-2.86f, 1.2f, 2.86f}) b.lamp({x, kPadTop, 1.2f}, 0.62f);
    b.fence({{-2.92f, kPadTop, 1.93f}, {2.92f, kPadTop, 1.93f}}, 0.2f);
}

// ---------------------------------------------------------------- air defence missiles, 2 x 2

void sam(Builder& b) {
    b.slab({0, -0.7f, 0}, {1.88f, 0.7f + kPadTop, 1.88f}, kConcreteDark, kPad, 0.02f);
    b.tube({0.12f, kPadTop, -0.1f}, {0.12f, 0.1f, -0.1f}, 0.5f, 0.48f, kConcrete, 28);
    b.tube({0.12f, 0.098f, -0.1f}, {0.12f, 0.106f, -0.1f}, 0.44f, 0.44f, kLineYellow, 28);
    b.tube({0.12f, 0.1f, -0.1f}, {0.12f, 0.11f, -0.1f}, 0.41f, 0.41f, {132, 128, 118, Concrete}, 28);
    b.tube({0.12f, 0.1f, -0.1f}, {0.12f, 0.2f, -0.1f}, 0.17f, 0.15f, kSteelDark, 20);
    // Earth bank with sandbags on three sides
    for (float s : {-1.0f, 1.0f}) b.sandbags({s * 0.84f, kPadTop, -0.84f}, {s * 0.84f, kPadTop, 0.4f}, 4);
    b.sandbags({-0.76f, kPadTop, -0.86f}, {0.76f, kPadTop, -0.86f}, 4);
    // Fire control: cabin with a flat radar panel, generator, cables, spare rounds
    b.enter({-0.52f, kPadTop, 0.62f});
    b.box({0, 0.07f, 0}, {0.46f, 0.26f, 0.24f}, kTan, 0.01f);
    b.box({0.06f, 0.14f, 0.122f}, {0.09f, 0.17f, 0.008f}, kTanDark, 0.002f);
    b.box({-0.13f, 0.2f, 0.122f}, {0.1f, 0.06f, 0.006f}, kVent, 0);
    for (float x : {-0.16f, 0.16f}) for (float s : {-1.0f, 1.0f}) b.wheel(x, s * 0.1f, 0.045f, 0.035f, s);
    b.box({0, 0.33f, 0}, {0.12f, 0.05f, 0.1f}, kSteelDark, 0.004f);
    b.crate({0.02f, 0.38f, 0}, {-0.04f, 0.62f, 0}, 0.3f, 0.035f, {92, 100, 84, Painted});
    b.box({0, 0.32f, 0}, {0.3f, 0.012f, 0.2f}, kTeam, 0.002f);
    b.leave();
    b.box({0.02f, kPadTop, 0.72f}, {0.2f, 0.15f, 0.13f}, {118, 120, 92, Louver}, 0.008f);
    b.tube({0.08f, 0.2f, 0.72f}, {0.08f, 0.27f, 0.72f}, 0.012f, 0.012f, kSoot, 8);
    b.pipe({{-0.26f, 0.075f, 0.6f}, {-0.08f, 0.075f, 0.52f}, {0.08f, 0.075f, 0.36f}}, 0.012f, kBlack, 6);
    b.pipe({{-0.05f, 0.075f, 0.68f}, {-0.2f, 0.075f, 0.66f}}, 0.012f, kBlack, 6);
    for (int i = 0; i < 3; ++i) b.crate({0.38f, kPadTop + 0.055f + (i == 2 ? 0.1f : 0), 0.6f + 0.11f * static_cast<float>(i % 2) + (i == 2 ? 0.055f : 0)}, {0.88f, kPadTop + 0.055f + (i == 2 ? 0.1f : 0), 0.6f + 0.11f * static_cast<float>(i % 2) + (i == 2 ? 0.055f : 0)}, 0.095f, 0.095f, kDrab);
    b.lamp({-0.84f, kPadTop, 0.86f}, 0.5f);
}

void samHead(Builder& b) {
    b.tube({0, 0, 0}, {0, 0.06f, 0}, 0.19f, 0.17f, kTanDark, 20);
    b.box({-0.02f, 0.05f, 0}, {0.36f, 0.09f, 0.3f}, kTan, 0.012f);
    for (float s : {-1.0f, 1.0f}) {
        b.beam({-0.2f, 0.12f, s * 0.13f}, {-0.2f, 0.24f, s * 0.13f}, 0.035f, kTanDark);
        b.beam({0.12f, 0.12f, s * 0.1f}, {0.16f, 0.45f, s * 0.1f}, 0.024f, kSteel);  // rams
    }
    // Four launch canisters raised together
    const Vector3 f = Vector3Normalize({0.78f, 0.62f, 0}), n{-f.y, f.x, 0};
    for (float u : {0.0f, 0.155f}) for (float s : {-1.0f, 1.0f}) {
        const Vector3 a = Vector3Add(Vector3Add({-0.26f, 0.2f, s * 0.08f}, Vector3Scale(n, u)), {0, 0, 0}), c = Vector3Add(a, Vector3Scale(f, 0.92f));
        b.crate(a, c, 0.145f, 0.145f, kDrab);
        for (float k : {0.12f, 0.45f, 0.8f}) b.crate(Vector3Add(a, Vector3Scale(f, 0.92f * k)), Vector3Add(a, Vector3Scale(f, 0.92f * k + 0.02f)), 0.158f, 0.158f, kDrabDark);
        b.crate(c, Vector3Add(c, Vector3Scale(f, 0.012f)), 0.12f, 0.12f, {208, 200, 180, Painted});
        b.crate(Vector3Add(a, Vector3Scale(f, 0.56f)), Vector3Add(a, Vector3Scale(f, 0.64f)), 0.15f, 0.15f, kTeam);
    }
    b.box({-0.24f, 0.14f, 0}, {0.1f, 0.1f, 0.16f}, kSteelDark, 0.006f);
}

}  // namespace

const ModelPlan& helicopterPlan() { static const ModelPlan p{helicopter, rotor, 0, 0.44f, 0.5f, {}, {0.12f, 0.15f}}; return p; }
const ModelPlan& fighterPlan() { static const ModelPlan p{fighter, fighterGear, 0, 0, 0.45f, {}, {0.1f, 0.15f}}; return p; }
const ModelPlan& bomberPlan() { static const ModelPlan p{bomber, bomberGear, 0, 0, 0.45f, {}, {0.0f, 0.12f}}; return p; }
const ModelPlan& airbasePlan() { static const ModelPlan p{airbase, nullptr, 0, 0, 1.4f, {}}; return p; }
const ModelPlan& samPlan() { static const ModelPlan p{sam, samHead, 0.12f, 0.2f, 1.0f, {}, {0.55f, 0.85f}}; return p; }

void bomb(Builder& b) {
    b.body({{0.13f, 0, 0.003f, 0.003f}, {0.09f, 0, 0.022f, 0.022f}, {0.0f, 0, 0.03f, 0.03f}, {-0.08f, 0, 0.018f, 0.018f}, {-0.13f, 0, 0.008f, 0.008f}}, kDrab, 12);
    for (int i = 0; i < 4; ++i) {
        const float a = 0.785f + 1.571f * static_cast<float>(i), c = std::cos(a), s = std::sin(a);
        b.sheet({-0.13f, 0, 0}, {-0.07f, 0, 0}, {-0.11f, c * 0.045f, s * 0.045f}, {-0.15f, c * 0.045f, s * 0.045f}, kDrabDark);
    }
}
