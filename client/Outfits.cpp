// How soldiers, vehicles, aircraft and ships of the higher levels differ from the first ones: more armour, optics and
// aerials, and a darker finish. Three steps: levels 3 and 4, 5 and 6, and 7. Added to the finished model of each type.
#include "Models.h"
#include <algorithm>
#include <vector>

namespace {

constexpr Paint kPlate{120, 112, 92, Armour, 128}, kBar{70, 72, 72, Steel}, kLens{44, 62, 74, Glass}, kGlow{96, 196, 255, Painted, 64}, kPod{104, 108, 110, Armour, 128};

// Reactive blocks along both sides
void blocks(Builder& b, float x0, float x1, int n, float y, float h, float z, int rows = 1) {
    const float w = (x1 - x0) / static_cast<float>(n);
    for (float s : {-1.0f, 1.0f})
        for (int r = 0; r < rows; ++r)
            for (int i = 0; i < n; ++i) b.box({x0 + w * (static_cast<float>(i) + 0.5f), y + h / static_cast<float>(rows) * static_cast<float>(r), s * z}, {w * 0.88f, h / static_cast<float>(rows) * 0.9f, 0.03f}, kPlate, 0.004f);
}

// Bar armour along both sides, held off the hull
void cage(Builder& b, float x0, float x1, float y0, float y1, float z) {
    for (float s : {-1.0f, 1.0f}) {
        for (int i = 0; i < 4; ++i) { const float y = y0 + (y1 - y0) * static_cast<float>(i) / 3; b.beam({x0, y, s * z}, {x1, y, s * z}, 0.009f, kBar); }
        const int n = std::max(2, static_cast<int>((x1 - x0) / 0.13f));
        for (int i = 0; i <= n; ++i) { const float x = x0 + (x1 - x0) * static_cast<float>(i) / static_cast<float>(n); b.beam({x, y0, s * z}, {x, y1, s * z}, 0.008f, kBar); }
        for (float x : {x0 + 0.03f, x1 - 0.03f}) b.beam({x, (y0 + y1) / 2, s * z}, {x, (y0 + y1) / 2, s * (z - 0.05f)}, 0.01f, kBar);
    }
}

// Launchers that stop a missile on its way in, with the small radar faces that see it
void shield(Builder& b, float x, float y, float z) {
    for (float s : {-1.0f, 1.0f}) {
        b.box({x, y, s * z}, {0.09f, 0.05f, 0.05f}, kPod, 0.006f);
        for (float k : {-0.025f, 0.0f, 0.025f}) b.tube({x + k, y + 0.045f, s * z}, {x + k, y + 0.07f, s * (z + 0.02f)}, 0.01f, 0.01f, kBar, 8);
        b.box({x + 0.047f, y + 0.012f, s * z}, {0.004f, 0.026f, 0.034f}, kGlow, 0);
    }
}

void eye(Builder& b, float x, float y, float z, float h) {  // sight on a post
    b.tube({x, y, z}, {x, y + h, z}, 0.012f, 0.01f, kBar, 8);
    b.box({x, y + h, z}, {0.055f, 0.05f, 0.06f}, kPod, 0.008f);
    b.box({x + 0.029f, y + h + 0.012f, z}, {0.004f, 0.028f, 0.04f}, kGlow, 0);
}

void jammer(Builder& b, float x, float y, float z, float h) {
    b.box({x, y, z}, {0.06f, 0.045f, 0.06f}, kPod, 0.006f);
    b.tube({x, y + 0.04f, z}, {x, y + h, z}, 0.009f, 0.007f, kBar, 8);
    for (float k : {0.55f, 0.75f, 0.95f}) b.tube({x, y + h * k, z}, {x, y + h * k + 0.012f, z}, 0.022f, 0.022f, kPod, 10);
}

void soldiers(Builder& b, const std::vector<Vector3>& men, int tier) {  // x, z, yaw of each
    for (const Vector3& m : men) {
        b.enter({m.x, 0, m.y}, m.z);
        // Hard plates over chest and back, shoulder guards
        b.box({0.036f, 0.172f, 0}, {0.014f, 0.062f, 0.062f}, kPlate, 0.005f);
        for (float s : {-1.0f, 1.0f}) b.box({0, 0.218f, s * 0.06f}, {0.04f, 0.03f, 0.016f}, kPlate, 0.005f);
        // Night optics on the helmet
        b.box({0.036f, 0.291f, 0}, {0.02f, 0.013f, 0.03f}, kBar, 0.003f);
        for (float s : {-1.0f, 1.0f}) b.box({0.0f, 0.268f, s * 0.031f}, {0.024f, 0.024f, 0.009f}, kBar, 0.003f);
        if (tier >= 2) {
            b.box({-0.066f, 0.17f, 0}, {0.03f, 0.09f, 0.072f}, kPod, 0.008f);
            b.tube({-0.064f, 0.25f, 0.026f}, {-0.072f, 0.42f, 0.03f}, 0.0035f, 0.002f, kBar, 6);
            b.box({0.004f, 0.128f, 0}, {0.062f, 0.024f, 0.084f}, kPlate, 0.005f);
        }
        if (tier >= 3) {
            b.box({0.033f, 0.272f, 0}, {0.006f, 0.014f, 0.036f}, kGlow, 0);
            b.box({-0.083f, 0.2f, 0}, {0.004f, 0.04f, 0.012f}, kGlow, 0);
            for (float s : {-1.0f, 1.0f}) b.box({0, 0.226f, s * 0.07f}, {0.024f, 0.006f, 0.005f}, kGlow, 0);
        }
        b.leave();
    }
}

void aircraft(Builder& b, gc::UnitType t, int tier) {
    using gc::UnitType;
    if (t == UnitType::Helicopter) {
        for (float s : {-1.0f, 1.0f}) {
            b.box({0.14f, 0.19f, s * 0.074f}, {0.2f, 0.08f, 0.012f}, kPlate, 0.004f);                                          // cockpit armour
            if (tier >= 2) { b.box({-0.25f, 0.24f, s * 0.07f}, {0.1f, 0.05f, 0.03f}, kPod, 0.006f); for (float x : {-0.28f, -0.25f, -0.22f}) b.box({x, 0.25f, s * 0.087f}, {0.018f, 0.03f, 0.005f}, kBar, 0); }  // decoys
            if (tier >= 3) b.box({0.02f, 0.206f, s * 0.258f}, {0.12f, 0.012f, 0.012f}, kGlow, 0);
        }
        if (tier >= 2) { b.box({0.48f, 0.196f, 0}, {0.05f, 0.03f, 0.05f}, kPod, 0.008f); b.box({0.506f, 0.202f, 0}, {0.004f, 0.018f, 0.036f}, kLens, 0); }
        if (tier >= 3) b.box({-0.5f, 0.316f, 0}, {0.16f, 0.008f, 0.012f}, kGlow, 0);
        return;
    }
    const bool heavy = t == UnitType::Bomber;
    const float y = heavy ? 0.2f : 0.185f, z = heavy ? 0.062f : 0.056f;
    // A sighting pod under one intake, long tanks along the back, a jamming pod under the belly, lit strips
    b.tube({0.2f, y - 0.072f, -z * 1.5f}, {0.04f, y - 0.072f, -z * 1.5f}, 0.015f, 0.015f, kPod, 12);
    b.ball({0.2f, y - 0.072f, -z * 1.5f}, 0.0155f, kLens, 10);
    b.beam({0.11f, y - 0.06f, -z * 1.5f}, {0.11f, y - 0.03f, -z * 1.4f}, 0.014f, kPod);
    if (tier >= 2)
        for (float s : {-1.0f, 1.0f}) b.body({{0.14f, y + 0.046f, 0.006f, 0.005f, 2, s * z}, {0.06f, y + 0.048f, 0.026f, 0.02f, 2.4f, s * z}, {-0.2f, y + 0.048f, 0.028f, 0.02f, 2.4f, s * z}, {-0.32f, y + 0.044f, 0.008f, 0.006f, 2, s * z}}, kPlate, 14);
    if (tier >= 3)
        for (float s : {-1.0f, 1.0f}) {
            b.box({0.32f, y + 0.012f, s * (heavy ? 0.064f : 0.049f)}, {0.09f, 0.008f, 0.006f}, kGlow, 0);
            b.box({heavy ? -0.36f : -0.24f, y + (heavy ? 0.004f : 0.016f), s * (heavy ? 0.49f : 0.43f)}, {0.09f, 0.012f, 0.012f}, kGlow, 0);
        }
}

void land(Builder& b, gc::UnitType t, int tier, bool head) {
    using gc::UnitType;
    switch (t) {
    case UnitType::Recon:
        if (head) {
            for (float s : {-1.0f, 1.0f}) b.box({0.09f, 0.02f, s * 0.085f}, {0.012f, 0.11f, 0.07f}, kPlate, 0.004f);
            if (tier >= 2) eye(b, -0.06f, 0.02f, -0.06f, 0.14f);
            return;
        }
        for (float s : {-1.0f, 1.0f}) b.box({-0.04f, 0.17f, s * 0.232f}, {0.28f, 0.1f, 0.016f}, kPlate, 0.005f);
        b.box({0.47f, 0.2f, 0}, {0.02f, 0.06f, 0.24f}, kPlate, 0.006f);
        if (tier >= 2) { cage(b, -0.46f, -0.2f, 0.3f, 0.4f, 0.21f); jammer(b, -0.4f, 0.36f, -0.1f, 0.3f); }
        if (tier >= 3) for (float s : {-1.0f, 1.0f}) b.box({-0.04f, 0.274f, s * 0.235f}, {0.26f, 0.012f, 0.008f}, kGlow, 0);
        return;
    case UnitType::Ifv:
        if (head) {
            if (tier >= 2) { for (float s : {-1.0f, 1.0f}) b.box({0.13f, 0.03f, s * 0.15f}, {0.13f, 0.09f, 0.04f}, kPlate, 0.006f); eye(b, -0.14f, 0.14f, -0.08f, 0.08f); }
            if (tier >= 3) shield(b, -0.08f, 0.14f, 0.14f);
            return;
        }
        blocks(b, -0.46f, 0.42f, 6, 0.135f, 0.1f, 0.313f);
        if (tier >= 2) { cage(b, -0.5f, 0.1f, 0.25f, 0.37f, 0.325f); jammer(b, -0.44f, 0.345f, -0.2f, 0.32f); }
        if (tier >= 3) for (float s : {-1.0f, 1.0f}) b.box({-0.02f, 0.243f, s * 0.312f}, {0.8f, 0.01f, 0.012f}, kGlow, 0);
        return;
    case UnitType::Mbt:
        if (head) {
            if (tier >= 2) {
                for (float s : {-1.0f, 1.0f})
                    for (int i = 0; i < 3; ++i) {  // blocks along the slanting cheeks
                        const float k = (static_cast<float>(i) + 0.5f) / 3;
                        b.enter({0.36f - 0.17f * k + 0.012f, 0.025f, s * (0.075f + 0.16f * k + 0.012f)}, s * 0.815f);
                        b.box({0, 0, 0}, {0.045f, 0.11f, 0.07f}, kPlate, 0.005f);
                        b.leave();
                    }
                eye(b, -0.2f, 0.172f, 0, 0.1f);
            }
            if (tier >= 3) shield(b, -0.04f, 0.17f, 0.19f);
            return;
        }
        blocks(b, -0.54f, 0.52f, 8, 0.12f, 0.13f, 0.375f, 2);
        if (tier >= 2) cage(b, -0.6f, -0.2f, 0.3f, 0.38f, 0.35f);
        if (tier >= 3) for (float s : {-1.0f, 1.0f}) b.box({-0.02f, 0.258f, s * 0.372f}, {0.98f, 0.01f, 0.012f}, kGlow, 0);
        return;
    case UnitType::Artillery:
        blocks(b, -0.54f, 0.48f, 7, 0.135f, 0.09f, 0.343f);
        if (tier >= 2) { cage(b, -0.6f, -0.05f, 0.36f, 0.5f, 0.335f); eye(b, -0.3f, 0.58f, -0.06f, 0.1f); }
        if (tier >= 3) { shield(b, -0.14f, 0.575f, 0.17f); for (float s : {-1.0f, 1.0f}) b.box({-0.03f, 0.232f, s * 0.34f}, {0.92f, 0.01f, 0.012f}, kGlow, 0); }
        return;
    case UnitType::AntiAir:
        if (head) {
            if (tier >= 2) for (float s : {-1.0f, 1.0f}) b.box({-0.15f, 0.42f, s * 0.12f}, {0.03f, 0.07f, 0.08f}, kPod, 0.005f);
            if (tier >= 3) b.box({-0.118f, 0.44f, 0}, {0.006f, 0.012f, 0.3f}, kGlow, 0);
            return;
        }
        blocks(b, -0.46f, 0.42f, 6, 0.13f, 0.085f, 0.31f);
        if (tier >= 2) { cage(b, -0.5f, 0.16f, 0.24f, 0.33f, 0.32f); jammer(b, -0.44f, 0.3f, -0.21f, 0.3f); }
        if (tier >= 3) for (float s : {-1.0f, 1.0f}) b.box({-0.02f, 0.225f, s * 0.312f}, {0.8f, 0.01f, 0.012f}, kGlow, 0);
        return;
    case UnitType::Tanker: case UnitType::Extractor: {
        if (head) return;
        const bool big = t == UnitType::Extractor;
        const float x = big ? 0.58f : 0.44f, z = big ? 0.2f : 0.186f, top = big ? 0.51f : 0.505f;
        for (float s : {-1.0f, 1.0f}) b.box({x, 0.19f, s * z}, {0.2f, 0.12f, 0.016f}, kPlate, 0.005f);
        b.box({big ? 0.8f : 0.63f, 0.15f, 0}, {0.016f, 0.13f, 0.3f}, kPlate, 0.006f);
        if (tier >= 2) { cage(b, big ? -0.14f : -0.56f, big ? 0.34f : 0.22f, 0.25f, 0.47f, big ? 0.225f : 0.235f); jammer(b, big ? 0.48f : 0.38f, top, -0.09f, 0.28f); }
        if (tier >= 3) for (float s : {-1.0f, 1.0f}) b.box({x, 0.316f, s * z}, {0.2f, 0.01f, 0.012f}, kGlow, 0);
        return;
    }
    default: return;
    }
}

}  // namespace

// Even generations have separate silhouettes between the established odd generations.
static void intermediateFrame(Builder& b, gc::UnitType t, int mark, bool head) {
    using T=gc::UnitType;
    const Paint shell=mark==3?Paint{205,217,226,Armour}:own(kSteel);
    if (t==T::Rifle || t==T::AntiTank) {
        const float x=t==T::Rifle?.16f:.12f,z=t==T::Rifle?.05f:-.1f;
        b.box({x-.07f,.14f,z},{.042f,.113f,.083f},shell,.007f);
        b.tube({x-.07f,.25f,z},{x-.06f,.35f+mark*.042f,z},.005f,.003f,kSteelDark,6);
        for(float s:{-1.f,1.f}) b.box({x,.208f,z+s*.054f},{.065f,.055f,.032f},shell,.006f);
        return;
    }
    if (t==T::Fighter || t==T::Bomber) {
        const float span=(t==T::Bomber?.58f:.5f)+.05f*mark;
        for (float s:{-1.f,1.f}) {
            b.sheet({.17f,.225f,s*.075f},{-.31f,.225f,s*span},{-.55f,.23f,s*span},{-.3f,.224f,s*.08f},shell);
            b.beam({-.55f,.23f,s*span},{-.34f,.23f,s*span},.022f,kLamp);
        }
        return;
    }
    if (head && t!=T::Mbt && t!=T::Ifv && t!=T::Recon) return;
    if (head) {
        for(float s:{-1.f,1.f}){
            const float z=s*(t==T::Mbt?.196f:.117f);
            b.box({-.07f,.04f,z},{.26f,.09f,.08f},shell,.02f);
            for(int j=0;j<mark;++j)b.tube({0,.102f,z+s*.026f*j},{.16f,.16f,z+s*.026f*j},.022f,.021f,kSteelDark,8);
        }
        return;
    }
    if (gc::GameData::ship(t)) {
        const float span=t==T::SeaDrone?.142f:t==T::PatrolBoat?.114f:.17f;
        for(float s:{-1.f,1.f}){
            b.tube({-.28f,.028f,s*span},{.21f,.028f,s*span},.047f,.026f,shell,10);
            b.beam({-.16f,.07f,0},{-.19f,.064f,s*span},.048f,kSteelDark);
        }
    } else if(t==T::Helicopter || t==T::ScoutDrone){
        const float span=t==T::ScoutDrone?.18f:.296f;
        for(float s:{-1.f,1.f}) {
            b.beam({0,.167f,0},{-.06f,.153f,s*span},.046f,shell);
            b.tube({-.13f,.155f,s*span},{.07f,.155f,s*span},.042f,.029f,kSteelDark);
            b.ball({.072f,.155f,s*span},.023f,kGlass);
        }
    } else {
        const float z=t==T::Mbt?.40f:t==T::Recon?.24f:.31f;
        for(float s:{-1.f,1.f}) for(int i=0;i<mark+1;i++){
            float x=-.4f+.8f*(i+.5f)/(mark+1);
            b.box({x,.15f,s*z},{.74f/(mark+1),.08f+.027f*mark,.078f},shell,.017f);
            b.beam({x,.22f,s*z},{x+.06f,.3f,s*z*.74f},.025f,kSteelDark);
        }
    }
}

void outfit(Builder& b, gc::UnitType t, int variant, bool head) {
    if (variant % 2) intermediateFrame(b,t,1+variant/2,head);
    const int tier=variant/2;
    using gc::UnitType;
    if (tier <= 0) return;
    switch (t) {
    case UnitType::LightTank: t = UnitType::Ifv; break;
    case UnitType::HeavyTank: t = UnitType::Mbt; break;
    case UnitType::Lance: case UnitType::Rockets: t = UnitType::Recon; break;
    case UnitType::Lift: t = UnitType::Helicopter; break;
    case UnitType::Watch: t = UnitType::Bomber; break;
    case UnitType::Sentinel: t = UnitType::Rifle; break;
    case UnitType::Scout: soldiers(b, {{0.16f, 0, 0.05f}, {-0.03f, 0.17f, 0.25f}}, tier); break;
    case UnitType::Drone: case UnitType::Ucav: b.ball({0, 0.095f, 0}, 0.02f * tier, kGlow, 8); break;
    case UnitType::Walker: if (head) shield(b, -0.08f, 0.14f, 0.14f); break;
    default: break;
    }
    if (t == UnitType::ScoutDrone || t == UnitType::SeaDrone) {
        if (!head) for (int i = 0; i < tier; ++i) {
            const float x = -0.1f + 0.05f * static_cast<float>(i);
            const float y = t == UnitType::ScoutDrone ? 0.21f : 0.11f;
            for (float side : {-1.f, 1.f}) b.box({x,y,side*0.079f}, {0.035f,0.03f,0.045f}, own(kSteel),0.005f);
        }
        return;
    }
    if (t == UnitType::Rifle) soldiers(b, {{0.16f, 0, 0.05f}, {0, -0.17f, -0.2f}, {-0.03f, 0.17f, 0.25f}, {-0.2f, -0.02f, 0}}, tier);
    else if (t == UnitType::AntiTank) soldiers(b, {{0.12f, -0.1f, 0}, {0.02f, 0.15f, 0.12f}, {-0.18f, 0, -0.1f}}, tier);
    else if (t == UnitType::Helicopter || t == UnitType::Fighter || t == UnitType::Bomber) { if (!head) aircraft(b, t, tier); }
    else if (gc::GameData::ship(t)) { if (!head) shipOutfit(b, t, tier); }
    else land(b, t, tier, head);
    // The same paint, darker from step to step
    const float dark = tier == 1 ? 0.93f : tier == 2 ? 0.8f : 0.66f;
    for (Builder::Vert& v : b.v)
        if (v.c.mask == 128) for (unsigned char* c : {&v.c.r, &v.c.g, &v.c.b}) *c = static_cast<unsigned char>(static_cast<float>(*c) * dark);
}
