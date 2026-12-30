// Warships, the landing ship and the torpedo. All generic designs.
// The origin lies on the waterline amidships; what is below y = 0 is under water.
#include "Models.h"

namespace {

constexpr Paint kHaze{146, 154, 160, Armour, 128}, kHazeDark{104, 112, 118, Armour, 128}, kDeck{86, 92, 94, Armour}, kBoot{70, 38, 34, Painted}, kSootTop{44, 44, 46, Painted};
constexpr Paint kPane{44, 60, 72, Glass}, kMark{226, 226, 218, Painted}, kRaft{232, 232, 226, Painted}, kHullBlack{58, 62, 66, Painted, 128}, kHullBlackPale{74, 78, 82, Painted, 128}, kBronze{170, 128, 64, Steel}, kBoat{204, 92, 34, Painted};

// One cross-section: half widths at the waterline and of the deck, height of the deck, how far the deck reaches ahead of the waterline.
struct Section { float x, water, deck, y, rake = 0; };

void hullOf(Builder& b, const std::vector<Section>& s, float draught, Paint side, Paint deck) {
    const auto low = [&](const Section& r, float z) { return Vector3{r.x - r.rake * 0.5f, -draught, z * r.water * 0.7f}; };
    const auto line = [&](const Section& r, float z) { return Vector3{r.x, 0.022f, z * r.water}; };
    const auto top = [&](const Section& r, float z) { return Vector3{r.x + r.rake, r.y, z * r.deck}; };
    for (size_t i = 0; i + 1 < s.size(); ++i) {
        const Section &p = s[i], &q = s[i + 1];
        const Vector3 in{(p.x + q.x) / 2, 0.01f, 0};
        for (float z : {-1.0f, 1.0f}) {
            b.face({low(p, z), line(p, z), line(q, z), low(q, z)}, in, kBoot);
            b.face({line(p, z), top(p, z), top(q, z), line(q, z)}, in, side);
        }
        b.face({top(p, -1), top(p, 1), top(q, 1), top(q, -1)}, in, deck);
    }
    const Section& e = s.back();
    b.face({low(e, -1), line(e, -1), line(e, 1), low(e, 1)}, {e.x + 0.2f, 0, 0}, kBoot);
    b.face({line(e, -1), top(e, -1), top(e, 1), line(e, 1)}, {e.x + 0.2f, 0, 0}, side);
}

// Guard rail along both edges of the deck between two sections.
void rails(Builder& b, const std::vector<Section>& s, size_t from, size_t to, float h = 0.03f) {
    if (b.coarse > 0) return;
    for (size_t i = from; i < to; ++i)
        for (float z : {-1.0f, 1.0f}) {
            const Vector3 p{s[i].x + s[i].rake, s[i].y, z * (s[i].deck - 0.006f)}, q{s[i + 1].x + s[i + 1].rake, s[i + 1].y, z * (s[i + 1].deck - 0.006f)};
            for (float k : {0.5f, 1.0f}) b.beam({p.x, p.y + h * k, p.z}, {q.x, q.y + h * k, q.z}, 0.0032f, kHazeDark);
            const int n = std::max(1, static_cast<int>(Vector3Distance(p, q) / 0.07f));
            for (int j = 0; j < n; ++j) { const Vector3 o = Vector3Lerp(p, q, static_cast<float>(j) / static_cast<float>(n)); b.beam(o, {o.x, o.y + h, o.z}, 0.0032f, kHazeDark); }
        }
}

// Deckhouse with sloping walls.
void house(Builder& b, float x0, float x1, float half, float y0, float y1, Paint side, Paint top, float lean = 0.012f, float front = 0.03f) {
    b.loft({{x0, -half}, {x1, -half}, {x1, half}, {x0, half}}, {{x0 + lean, -half + lean}, {x1 - front, -half + lean}, {x1 - front, half - lean}, {x0 + lean, half - lean}}, y0, y1, side, top);
}

void ringMark(Builder& b, float x, float y, float r, float w, Paint c) {
    const int n = b.coarse > 0 ? 12 : 28;
    for (int i = 0; i < n; ++i) {
        const float a0 = 2 * PI * static_cast<float>(i) / static_cast<float>(n), a1 = 2 * PI * static_cast<float>(i + 1) / static_cast<float>(n);
        b.face({{x + std::cos(a0) * r, y, std::sin(a0) * r}, {x + std::cos(a1) * r, y, std::sin(a1) * r}, {x + std::cos(a1) * (r - w), y, std::sin(a1) * (r - w)}, {x + std::cos(a0) * (r - w), y, std::sin(a0) * (r - w)}}, {x, y - 1, 0}, c);
    }
}

void flightDeck(Builder& b, float x, float y, float r) {
    ringMark(b, x, y + 0.002f, r, 0.012f, kTeam);
    for (float s : {-1.0f, 1.0f}) b.box({x, y - 0.001f, s * r * 0.36f}, {r * 0.95f, 0.003f, r * 0.13f}, kMark, 0);
    b.box({x, y - 0.001f, 0}, {r * 0.13f, 0.003f, r * 0.72f}, kMark, 0);
}

void mast(Builder& b, float x, float y, float h, float w) {
    b.lattice({x, y, 0}, h, w, w * 0.4f, 5, 0.006f, kHazeDark);
    b.beam({x, y + h * 0.62f, -w * 1.7f}, {x, y + h * 0.62f, w * 1.7f}, 0.006f, kHazeDark);
    b.beam({x, y + h * 0.86f, -w * 1.1f}, {x, y + h * 0.86f, w * 1.1f}, 0.005f, kHazeDark);
    b.box({x + w * 0.2f, y + h * 0.44f, 0}, {w * 1.1f, 0.008f, w * 1.1f}, kHaze, 0.002f);
    b.crate({x + w * 0.35f, y + h * 0.5f, -w * 0.9f}, {x + w * 0.35f, y + h * 0.5f, w * 0.9f}, 0.012f, 0.026f, kRaft);
    b.tube({x, y + h, 0}, {x, y + h * 1.32f, 0}, 0.0035f, 0.0015f, kSteelDark, 6);
    b.ball({x, y + h, 0}, w * 0.36f, kRaft, 12);
    for (float s : {-1.0f, 1.0f}) b.tube({x - 0.02f, y, s * w * 1.8f}, {x - 0.05f, y + h * 0.95f, s * w * 2.1f}, 0.0028f, 0.0014f, kSteelDark, 5);
}

void radome(Builder& b, float x, float y, float z, float r) {
    b.tube({x, y, z}, {x, y + r * 0.9f, z}, r * 0.7f, r * 0.7f, kHaze, 12);
    b.ball({x, y + r * 1.4f, z}, r, kRaft, 14);
}

void rafts(Builder& b, float x0, float x1, int n, float y, float z) {
    if (b.coarse > 0) return;
    for (int i = 0; i < n; ++i)
        for (float s : {-1.0f, 1.0f}) {
            const float x = x0 + (x1 - x0) * static_cast<float>(i) / static_cast<float>(std::max(1, n - 1));
            b.tube({x - 0.016f, y, s * z}, {x + 0.016f, y, s * z}, 0.0115f, 0.0115f, kRaft, 10);
        }
}

void cutter(Builder& b, float x, float y, float z) {  // inflatable boat in its davit
    b.body({{x + 0.075f, y + 0.022f, 0.004f, 0.004f, 2, z}, {x + 0.05f, y + 0.017f, 0.016f, 0.012f, 2.4f, z}, {x - 0.06f, y + 0.014f, 0.019f, 0.013f, 2.8f, z}}, kBoat, 12);
    b.box({x - 0.02f, y + 0.02f, z}, {0.05f, 0.014f, 0.018f}, kBlack, 0.003f);
    for (float o : {-0.04f, 0.04f}) b.beam({x + o, y - 0.02f, z * 0.9f}, {x + o, y + 0.05f, z * 0.93f}, 0.006f, kHazeDark);
}

void anchorGear(Builder& b, float x, float y) {
    for (float s : {-1.0f, 1.0f}) {
        b.tube({x, y, s * 0.022f}, {x, y + 0.016f, s * 0.022f}, 0.011f, 0.009f, kSteelDark, 10);
        b.beam({x, y + 0.004f, s * 0.022f}, {x + 0.1f, y + 0.008f, s * 0.012f}, 0.004f, kBlack);
    }
}

// Gun with a faceted shield; the pivot is at the origin.
void gunHouse(Builder& b, float size, float barrel, float r) {
    b.tube({0, -0.012f, 0}, {0, 0.012f * size, 0}, 0.062f * size, 0.062f * size, kHazeDark, 18);
    b.loft({{-0.075f * size, -0.05f * size}, {0.05f * size, -0.05f * size}, {0.085f * size, -0.025f * size}, {0.085f * size, 0.025f * size}, {0.05f * size, 0.05f * size}, {-0.075f * size, 0.05f * size}},
           {{-0.06f * size, -0.034f * size}, {0.0f, -0.034f * size}, {0.02f * size, -0.018f * size}, {0.02f * size, 0.018f * size}, {0.0f, 0.034f * size}, {-0.06f * size, 0.034f * size}}, 0.012f * size, 0.086f * size, kHaze, kHaze);
    const float y = 0.05f * size, up = barrel * 0.1f;
    b.tube({0.05f * size, y, 0}, {0.13f * size, y + up * 0.3f, 0}, r * 2.1f, r * 1.6f, kHazeDark, 12);
    b.tube({0.12f * size, y + up * 0.25f, 0}, {barrel, y + up, 0}, r, r * 0.8f, kGun, 12);
    b.tube({barrel - r * 3, y + up * 0.96f, 0}, {barrel, y + up, 0}, r * 1.35f, r * 1.35f, kGun, 12);
}

// ---------------------------------------------------------------- patrol boat

void patrolBoat(Builder& b) {
    const std::vector<Section> s = {{0.52f, 0.002f, 0.01f, 0.118f, 0.1f}, {0.42f, 0.03f, 0.06f, 0.11f, 0.06f}, {0.27f, 0.072f, 0.1f, 0.102f, 0.025f}, {0.06f, 0.1f, 0.118f, 0.094f}, {-0.25f, 0.108f, 0.12f, 0.088f}, {-0.55f, 0.104f, 0.112f, 0.086f}};
    hullOf(b, s, 0.06f, kHaze, kDeck);
    rails(b, s, 0, 5, 0.024f);
    // The flash of colour on the bow
    for (float z : {-1.0f, 1.0f}) b.face({{0.345f, 0.03f, z * 0.0545f}, {0.4f, 0.1f, z * 0.0815f}, {0.32f, 0.1f, z * 0.0985f}, {0.265f, 0.03f, z * 0.0755f}}, {0.3f, 0.06f, 0}, kTeam);
    house(b, -0.24f, 0.16f, 0.082f, 0.088f, 0.158f, kHaze, kHazeDark, 0.01f, 0.045f);
    house(b, -0.12f, 0.1f, 0.064f, 0.158f, 0.216f, kHaze, kTeam, 0.008f, 0.03f);
    house(b, -0.116f, 0.0935f, 0.0635f, 0.18f, 0.203f, kPane, kPane, 0.0042f, 0.0085f);
    mast(b, -0.07f, 0.216f, 0.1f, 0.032f);
    radome(b, -0.16f, 0.158f, 0, 0.017f);
    b.dish({0.0f, 0.216f, 0.03f}, 0.014f, 0.6f, 0.3f);
    cutter(b, -0.42f, 0.094f, 0);
    b.box({-0.3f, 0.086f, 0}, {0.06f, 0.03f, 0.1f}, kHazeDark, 0.005f);
    for (float z : {-0.055f, 0.055f}) { b.tube({-0.55f, 0.03f, z}, {-0.6f, 0.026f, z}, 0.018f, 0.018f, kSteelDark, 12); b.tube({-0.3f, 0.1f, z}, {-0.3f, 0.128f, z}, 0.012f, 0.012f, kSootTop, 10); }
    anchorGear(b, 0.44f, 0.112f);
    b.ball({-0.06f, 0.232f, 0.055f}, 0.006f, kLamp, 6);
}
void patrolHead(Builder& b) {
    b.tube({0, -0.012f, 0}, {0, 0.02f, 0}, 0.03f, 0.024f, kHazeDark, 14);
    b.loft({{-0.045f, -0.028f}, {0.03f, -0.028f}, {0.03f, 0.028f}, {-0.045f, 0.028f}}, {{-0.035f, -0.018f}, {0.012f, -0.018f}, {0.012f, 0.018f}, {-0.035f, 0.018f}}, 0.016f, 0.056f, kHaze, kHaze);
    b.tube({0.02f, 0.036f, 0}, {0.15f, 0.045f, 0}, 0.0062f, 0.0045f, kGun, 10);
    b.box({0.0f, 0.028f, 0.034f}, {0.036f, 0.026f, 0.014f}, kHazeDark, 0.003f);
}

// ---------------------------------------------------------------- frigate: missiles against ships and aircraft, a helicopter deck

void frigate(Builder& b) {
    const std::vector<Section> s = {{0.86f, 0.002f, 0.012f, 0.186f, 0.16f}, {0.75f, 0.026f, 0.062f, 0.172f, 0.1f}, {0.58f, 0.066f, 0.106f, 0.158f, 0.05f}, {0.36f, 0.11f, 0.138f, 0.145f, 0.016f}, {0.08f, 0.136f, 0.15f, 0.136f}, {-0.3f, 0.14f, 0.152f, 0.132f}, {-0.64f, 0.13f, 0.146f, 0.132f}, {-0.94f, 0.112f, 0.132f, 0.132f, -0.02f}};
    hullOf(b, s, 0.1f, kHaze, kDeck);
    rails(b, s, 0, 7);
    for (float z : {-1.0f, 1.0f}) b.face({{0.625f, 0.035f, z * 0.0615f}, {0.7f, 0.145f, z * 0.0925f}, {0.6f, 0.145f, z * 0.1105f}, {0.525f, 0.035f, z * 0.0825f}}, {0.6f, 0.08f, 0}, kTeam);
    anchorGear(b, 0.76f, 0.176f);
    // Fixed gun on the foredeck, launcher (the turning part) behind it
    b.enter({0.61f, 0.162f, 0}); gunHouse(b, 0.72f, 0.19f, 0.0075f); b.leave();
    b.box({0.41f, 0.14f, 0}, {0.13f, 0.022f, 0.13f}, kHazeDark, 0.006f);
    // Bridge
    house(b, -0.04f, 0.31f, 0.128f, 0.134f, 0.222f, kHaze, kHazeDark, 0.014f, 0.04f);
    house(b, 0.04f, 0.25f, 0.104f, 0.222f, 0.292f, kHaze, kTeam, 0.012f, 0.03f);
    house(b, 0.0445f, 0.2415f, 0.1025f, 0.25f, 0.272f, kPane, kPane, 0.0038f, 0.0092f);
    for (float z : {-1.0f, 1.0f}) b.box({0.17f, 0.222f, z * 0.116f}, {0.05f, 0.036f, 0.036f}, kHaze, 0.004f);
    mast(b, 0.1f, 0.292f, 0.2f, 0.048f);
    radome(b, 0.2f, 0.292f, 0.05f, 0.019f);
    b.dish({0.2f, 0.292f, -0.045f}, 0.02f, 0.4f, 0.35f);
    // Funnel with its band
    house(b, -0.22f, -0.07f, 0.058f, 0.132f, 0.285f, kHaze, kSootTop, 0.012f, 0.02f);
    house(b, -0.2125f, -0.0815f, 0.0525f, 0.222f, 0.252f, kTeam, kTeam, 0.0024f, 0.0036f);
    for (float z : {-0.022f, 0.022f}) b.tube({-0.145f, 0.28f, z}, {-0.155f, 0.31f, z}, 0.015f, 0.014f, kSootTop, 12);
    // Hangar, close defence on its roof, helicopter deck
    house(b, -0.56f, -0.26f, 0.124f, 0.131f, 0.236f, kHaze, kHazeDark, 0.01f, 0.014f);
    b.box({-0.553f, 0.132f, 0}, {0.012f, 0.088f, 0.15f}, {150, 156, 160, Louver}, 0);
    b.tube({-0.48f, 0.236f, 0}, {-0.48f, 0.256f, 0}, 0.026f, 0.022f, kHazeDark, 12);
    b.ball({-0.48f, 0.284f, 0}, 0.019f, kRaft, 12);
    b.tube({-0.48f, 0.264f, 0}, {-0.56f, 0.268f, 0}, 0.006f, 0.0045f, kGun, 8);
    flightDeck(b, -0.76f, 0.132f, 0.115f);
    rafts(b, -0.52f, -0.3f, 6, 0.15f, 0.139f);
    cutter(b, -0.01f, 0.15f, 0.136f);
    cutter(b, -0.01f, 0.15f, -0.136f);
    b.tube({-0.96f, 0.13f, 0}, {-0.985f, 0.24f, 0}, 0.003f, 0.002f, kSteel, 6);
    b.sheet({-0.985f, 0.235f, 0}, {-1.05f, 0.23f, 0.012f}, {-1.05f, 0.19f, 0.012f}, {-0.976f, 0.195f, 0}, {255, 255, 255, Cloth, 255});
}
void frigateHead(Builder& b) {
    b.tube({0, -0.01f, 0}, {0, 0.03f, 0}, 0.036f, 0.028f, kHazeDark, 16);
    b.box({0, 0.028f, 0}, {0.05f, 0.044f, 0.022f}, kHazeDark, 0.005f);
    for (float z : {-0.038f, 0.038f}) {
        b.crate({-0.075f, 0.036f, z}, {0.075f, 0.078f, z}, 0.05f, 0.052f, kHaze);
        for (float y : {-0.012f, 0.012f}) for (float o : {-0.012f, 0.012f}) b.crate({0.0742f, 0.078f + y, z + o}, {0.0772f, 0.0788f + y, z + o}, 0.018f, 0.018f, kBoat);
    }
}

// ---------------------------------------------------------------- destroyer: heavy guns for the shore

void destroyer(Builder& b) {
    const std::vector<Section> s = {{1.02f, 0.002f, 0.014f, 0.216f, 0.2f}, {0.9f, 0.028f, 0.07f, 0.2f, 0.13f}, {0.7f, 0.076f, 0.122f, 0.184f, 0.065f}, {0.42f, 0.128f, 0.16f, 0.168f, 0.018f}, {0.08f, 0.158f, 0.174f, 0.158f}, {-0.38f, 0.162f, 0.176f, 0.15f}, {-0.8f, 0.15f, 0.168f, 0.148f}, {-1.14f, 0.126f, 0.15f, 0.148f, -0.025f}};
    hullOf(b, s, 0.12f, kHaze, kDeck);
    rails(b, s, 0, 7, 0.032f);
    for (float z : {-1.0f, 1.0f}) b.face({{0.76f, 0.04f, z * 0.0685f}, {0.86f, 0.17f, z * 0.1035f}, {0.74f, 0.17f, z * 0.126f}, {0.64f, 0.04f, z * 0.0935f}}, {0.7f, 0.1f, 0}, kTeam);
    anchorGear(b, 0.92f, 0.206f);
    b.box({0.42f, 0.16f, 0}, {0.13f, 0.02f, 0.15f}, kHazeDark, 0.004f);  // vertical launch cells
    if (b.coarse <= 0) for (int i = 0; i < 4; ++i) for (int j = 0; j < 5; ++j) b.box({0.375f + 0.03f * static_cast<float>(i), 0.179f, -0.056f + 0.028f * static_cast<float>(j)}, {0.022f, 0.003f, 0.02f}, kHaze, 0);
    // Forward superstructure
    house(b, -0.06f, 0.33f, 0.15f, 0.156f, 0.26f, kHaze, kHazeDark, 0.018f, 0.045f);
    house(b, 0.0f, 0.28f, 0.126f, 0.26f, 0.335f, kHaze, kHazeDark, 0.016f, 0.035f);
    house(b, 0.03f, 0.235f, 0.104f, 0.335f, 0.395f, kHaze, kTeam, 0.012f, 0.026f);
    house(b, 0.034f, 0.2285f, 0.1025f, 0.358f, 0.378f, kPane, kPane, 0.004f, 0.0086f);
    for (float z : {-1.0f, 1.0f}) {
        b.box({0.16f, 0.335f, z * 0.12f}, {0.06f, 0.034f, 0.04f}, kHaze, 0.004f);
        b.enter({0.215f, 0.284f, z * 0.102f}, z * 0.7f); b.box({0, 0, 0}, {0.012f, 0.05f, 0.056f}, kHazeDark, 0.003f); b.leave();  // fixed radar panels
    }
    mast(b, 0.08f, 0.395f, 0.24f, 0.06f);
    radome(b, 0.18f, 0.395f, 0.048f, 0.022f);
    radome(b, 0.18f, 0.395f, -0.048f, 0.022f);
    // Two funnels, boats and torpedo tubes between them
    for (float x : {-0.2f, -0.5f}) {
        house(b, x - 0.09f, x + 0.08f, 0.066f, 0.15f, 0.325f, kHaze, kSootTop, 0.012f, 0.022f);
        house(b, x - 0.0815f, x + 0.0665f, 0.0592f, 0.262f, 0.294f, kTeam, kTeam, 0.0022f, 0.004f);
        for (float z : {-0.026f, 0.026f}) b.tube({x - 0.01f, 0.32f, z}, {x - 0.02f, 0.352f, z}, 0.017f, 0.016f, kSootTop, 12);
    }
    for (float z : {-1.0f, 1.0f}) {
        cutter(b, -0.35f, 0.17f, z * 0.15f);
        b.enter({-0.35f, 0.15f, z * 0.045f}, z * 0.35f);
        for (float o : {-0.02f, 0.0f, 0.02f}) b.tube({-0.08f, 0.03f, o}, {0.08f, 0.03f, o}, 0.0088f, 0.0088f, kHazeDark, 10);
        b.box({0, 0, 0}, {0.05f, 0.024f, 0.05f}, kHazeDark, 0.004f);
        b.leave();
    }
    // After superstructure and gun, flight deck at the stern
    house(b, -0.8f, -0.63f, 0.112f, 0.149f, 0.235f, kHaze, kHazeDark, 0.012f, 0.014f);
    b.dish({-0.66f, 0.235f, 0}, 0.026f, 2.6f, 0.4f);
    b.enter({-0.75f, 0.235f, 0}, PI); gunHouse(b, 0.7f, 0.17f, 0.007f); b.leave();
    flightDeck(b, -0.98f, 0.148f, 0.12f);
    rafts(b, -0.02f, 0.2f, 6, 0.18f, 0.163f);
    b.tube({-1.16f, 0.146f, 0}, {-1.19f, 0.27f, 0}, 0.003f, 0.002f, kSteel, 6);
    b.sheet({-1.19f, 0.265f, 0}, {-1.27f, 0.258f, 0.015f}, {-1.27f, 0.212f, 0.015f}, {-1.178f, 0.22f, 0}, {255, 255, 255, Cloth, 255});
}
void destroyerHead(Builder& b) { gunHouse(b, 1.3f, 0.36f, 0.0125f); }

// ---------------------------------------------------------------- submarine

void submarine(Builder& b) {
    b.body({{0.86f, -0.012f, 0.003f, 0.003f}, {0.84f, -0.012f, 0.034f, 0.034f}, {0.78f, -0.01f, 0.066f, 0.066f}, {0.68f, -0.006f, 0.088f, 0.088f}, {0.52f, 0, 0.1f, 0.1f}, {-0.35f, 0, 0.1f, 0.1f}, {-0.6f, -0.004f, 0.082f, 0.082f}, {-0.8f, -0.01f, 0.046f, 0.046f}, {-0.93f, -0.014f, 0.018f, 0.018f}}, kHullBlack, 26);
    b.box({0.08f, 0.092f, 0}, {1.0f, 0.012f, 0.058f}, kHullBlackPale, 0.004f);  // walkway
    // Sail with its planes, periscopes and mast
    b.loft({{0.04f, -0.02f}, {0.12f, -0.032f}, {0.28f, -0.028f}, {0.34f, 0.0f}, {0.28f, 0.028f}, {0.12f, 0.032f}, {0.04f, 0.02f}}, {{0.07f, -0.016f}, {0.13f, -0.026f}, {0.26f, -0.023f}, {0.305f, 0.0f}, {0.26f, 0.023f}, {0.13f, 0.026f}, {0.07f, 0.016f}}, 0.094f, 0.255f, kHullBlack, kHullBlackPale);
    for (float z : {-1.0f, 1.0f}) {
        b.face({{0.11f, 0.2f, z * 0.0295f}, {0.27f, 0.2f, z * 0.0262f}, {0.263f, 0.235f, z * 0.0246f}, {0.116f, 0.235f, z * 0.0278f}}, {0.2f, 0.21f, 0}, kTeam);
        b.wing({0.27f, 0.17f, 0.014f, {0, 0.182f, z * 0.022f}}, {0.245f, 0.185f, 0.006f, {0, 0.182f, z * 0.13f}}, kHullBlack);
        b.wing({-0.7f, -0.86f, 0.016f, {0, -0.01f, z * 0.03f}}, {-0.8f, -0.87f, 0.006f, {0, -0.01f, z * 0.15f}}, kHullBlack);
    }
    b.wing({-0.7f, -0.86f, 0.016f, {0, 0.02f, 0}}, {-0.8f, -0.87f, 0.006f, {0, 0.13f, 0}}, kHullBlack, {0, 0, 1});
    b.wing({-0.7f, -0.86f, 0.016f, {0, -0.03f, 0}}, {-0.8f, -0.87f, 0.006f, {0, -0.12f, 0}}, kHullBlack, {0, 0, 1});
    b.tube({0.24f, 0.25f, 0}, {0.24f, 0.345f, 0}, 0.0055f, 0.0045f, kSteelDark, 8);
    b.box({0.246f, 0.342f, 0}, {0.016f, 0.012f, 0.011f}, kGlass, 0.002f);
    b.tube({0.205f, 0.25f, 0.008f}, {0.205f, 0.32f, 0.008f}, 0.004f, 0.0035f, kSteelDark, 8);
    b.tube({0.16f, 0.25f, 0}, {0.16f, 0.305f, 0}, 0.009f, 0.008f, kHullBlackPale, 10);
    b.ball({0.16f, 0.31f, 0}, 0.011f, kHullBlackPale, 10);
    b.tube({0.115f, 0.25f, -0.006f}, {0.1f, 0.37f, -0.006f}, 0.0022f, 0.0012f, kSteelDark, 5);
    for (float x : {0.55f, -0.12f, -0.4f}) b.tube({x, 0.1f, 0}, {x, 0.107f, 0}, 0.017f, 0.017f, kHullBlack, 14);
    b.motion(-0.945f, -0.014f, 0);
    for (int i = 0; i < 7; ++i) {
        const float a = 2 * PI * static_cast<float>(i) / 7;
        b.face({{-0.93f, -0.014f + 0.012f * std::cos(a), 0.012f * std::sin(a)}, {-0.95f, -0.014f + 0.06f * std::cos(a - 0.25f), 0.06f * std::sin(a - 0.25f)}, {-0.965f, -0.014f + 0.06f * std::cos(a + 0.25f), 0.06f * std::sin(a + 0.25f)}}, {0, 0, 0}, kBronze);
    }
    b.still();
}

// ---------------------------------------------------------------- landing ship: open deck, ramp at the bow, bridge aft

void landingShip(Builder& b) {
    const std::vector<Section> s = {{0.86f, 0.15f, 0.185f, 0.1f, 0.04f}, {0.72f, 0.19f, 0.222f, 0.1f, 0.012f}, {0.5f, 0.215f, 0.232f, 0.1f}, {-0.55f, 0.218f, 0.232f, 0.1f}, {-0.9f, 0.195f, 0.215f, 0.1f, -0.02f}};
    hullOf(b, s, 0.07f, kHaze, kDeck);
    // Side walls around the vehicle deck
    for (float z : {-1.0f, 1.0f}) {
        b.box({0.13f, 0.095f, z * 0.222f}, {1.2f, 0.105f, 0.022f}, kHaze, 0.004f);
        b.box({0.13f, 0.198f, z * 0.215f}, {1.2f, 0.008f, 0.042f}, kHazeDark, 0.002f);
        for (int i = 0; i < 8 && b.coarse <= 0; ++i) b.box({-0.4f + 0.15f * static_cast<float>(i), 0.1f, z * 0.236f}, {0.014f, 0.09f, 0.01f}, kHazeDark, 0.002f);
        b.face({{0.34f, 0.11f, z * 0.2345f}, {0.44f, 0.19f, z * 0.2345f}, {0.62f, 0.19f, z * 0.2345f}, {0.52f, 0.11f, z * 0.2345f}}, {0.5f, 0.15f, 0}, kTeam);
        b.box({0.79f, 0.095f, z * 0.2f}, {0.13f, 0.15f, 0.028f}, kHaze, 0.004f);
        b.beam({0.77f, 0.24f, z * 0.186f}, {0.95f, 0.205f, z * 0.15f}, 0.005f, kBlack);  // chains of the ramp
        for (int i = 0; i < 4 && b.coarse <= 0; ++i) b.tube({-0.3f + 0.24f * static_cast<float>(i), 0.06f, z * 0.243f}, {-0.27f + 0.24f * static_cast<float>(i), 0.06f, z * 0.243f}, 0.02f, 0.02f, kRubber, 10);
    }
    const Vector3 r0{0.875f, 0.085f, 0}, r1{0.98f, 0.245f, 0};
    for (float z0 : {-0.165f}) b.face({{r0.x, r0.y, z0}, {r0.x, r0.y, -z0}, {r1.x, r1.y, -z0}, {r1.x, r1.y, z0}}, {0, 0.1f, 0}, kHaze);
    b.face({{r0.x - 0.014f, r0.y, -0.165f}, {r0.x - 0.014f, r0.y, 0.165f}, {r1.x - 0.014f, r1.y, 0.165f}, {r1.x - 0.014f, r1.y, -0.165f}}, {2, 0.3f, 0}, kHazeDark);
    b.beam({r1.x - 0.007f, r1.y, -0.165f}, {r1.x - 0.007f, r1.y, 0.165f}, 0.012f, kHazeDark);
    for (int i = 0; i < 4 && b.coarse <= 0; ++i) { const float k = 0.2f + 0.2f * static_cast<float>(i); b.beam({r0.x - 0.016f + (r1.x - r0.x) * k, r0.y + (r1.y - r0.y) * k, -0.15f}, {r0.x - 0.016f + (r1.x - r0.x) * k, r0.y + (r1.y - r0.y) * k, 0.15f}, 0.006f, kSteelDark); }
    for (float z : {-0.07f, 0.0f, 0.07f}) b.box({0.18f, 0.0985f, z}, {1.02f, 0.003f, 0.008f}, z == 0 ? kYellow : kMark, 0);
    // Bridge and crew aft
    house(b, -0.86f, -0.46f, 0.2f, 0.098f, 0.2f, kHaze, kHazeDark, 0.012f, 0.012f);
    house(b, -0.8f, -0.53f, 0.15f, 0.2f, 0.285f, kHaze, kHazeDark, 0.012f, 0.02f);
    house(b, -0.75f, -0.555f, 0.12f, 0.285f, 0.35f, kHaze, kTeam, 0.01f, 0.022f);
    house(b, -0.746f, -0.5615f, 0.1188f, 0.31f, 0.332f, kPane, kPane, 0.0034f, 0.0076f);
    mast(b, -0.69f, 0.35f, 0.13f, 0.036f);
    for (float z : {-0.09f, 0.09f}) { b.tube({-0.81f, 0.2f, z}, {-0.82f, 0.31f, z}, 0.02f, 0.018f, kSootTop, 12); b.tube({-0.815f, 0.25f, z}, {-0.817f, 0.275f, z}, 0.0215f, 0.0212f, kTeam, 12, false); }
    rafts(b, -0.74f, -0.56f, 4, 0.212f, 0.176f);
    cutter(b, -0.6f, 0.215f, 0.168f);
    b.railing({{-0.84f, 0.2f, -0.185f}, {-0.48f, 0.2f, -0.185f}, {-0.48f, 0.2f, 0.185f}, {-0.84f, 0.2f, 0.185f}}, 0.028f, kHazeDark);
}

}  // namespace

// More aerials, sensors and close defence from step to step
void shipOutfit(Builder& b, gc::UnitType t, int tier) {
    using gc::UnitType;
    const Paint blue{96, 196, 255, Painted, 64};
    const auto close = [&](float x, float y, float z, float k) {  // gun against missiles under its white dome
        b.tube({x, y, z}, {x, y + 0.02f * k, z}, 0.026f * k, 0.022f * k, kHazeDark, 12);
        b.ball({x, y + 0.046f * k, z}, 0.019f * k, kRaft, 12);
        b.tube({x, y + 0.03f * k, z}, {x + 0.085f * k, y + 0.036f * k, z}, 0.007f * k, 0.005f * k, kGun, 8);
    };
    const auto cells = [&](float x, float y, float z, float w) { b.box({x, y, z}, {w, 0.05f, 0.05f}, kHazeDark, 0.005f); for (float k : {-0.33f, 0.0f, 0.33f}) b.box({x + k * w, y + 0.049f, z}, {w * 0.24f, 0.006f, 0.036f}, kSteelDark, 0); };
    const auto strip = [&](float x, float y, float half, float len) { for (float s : {-1.0f, 1.0f}) b.box({x, y, s * half}, {len, 0.009f, 0.006f}, blue, 0); };
    switch (t) {
    case UnitType::PatrolBoat:
        radome(b, 0.06f, 0.216f, -0.03f, 0.02f);
        for (float s : {-1.0f, 1.0f}) b.box({-0.19f, 0.158f, s * 0.05f}, {0.07f, 0.03f, 0.03f}, kHazeDark, 0.004f);
        if (tier >= 2) { cells(-0.36f, 0.09f, 0, 0.1f); b.tube({-0.12f, 0.216f, -0.05f}, {-0.16f, 0.42f, -0.05f}, 0.004f, 0.002f, kBlack, 6); }
        if (tier >= 3) { strip(-0.04f, 0.14f, 0.086f, 0.34f); b.ball({-0.07f, 0.335f, 0}, 0.012f, blue, 8); }
        return;
    case UnitType::Frigate:
        radome(b, 0.06f, 0.292f, -0.07f, 0.024f);
        for (float s : {-1.0f, 1.0f}) close(-0.3f, 0.236f, s * 0.09f, 0.8f);
        if (tier >= 2) { cells(0.52f, 0.152f, 0, 0.09f); for (float s : {-1.0f, 1.0f}) b.box({0.232f, 0.24f, s * 0.112f}, {0.05f, 0.044f, 0.014f}, kHazeDark, 0.004f); radome(b, -0.4f, 0.236f, 0, 0.03f); }
        if (tier >= 3) { strip(0.13f, 0.2f, 0.131f, 0.28f); strip(-0.41f, 0.212f, 0.127f, 0.26f); b.ball({0.1f, 0.505f, 0}, 0.014f, blue, 8); }
        return;
    case UnitType::Destroyer:
        for (float s : {-1.0f, 1.0f}) close(0.3f, 0.26f, s * 0.11f, 0.9f);
        radome(b, 0.03f, 0.335f, 0.1f, 0.026f);
        if (tier >= 2) { cells(-0.66f, 0.235f, 0.07f, 0.12f); cells(-0.66f, 0.235f, -0.07f, 0.12f); radome(b, 0.03f, 0.335f, -0.1f, 0.03f); close(-0.35f, 0.17f, 0, 1.0f); }
        if (tier >= 3) { strip(0.13f, 0.235f, 0.154f, 0.36f); strip(-0.71f, 0.212f, 0.115f, 0.15f); b.ball({0.08f, 0.65f, 0}, 0.017f, blue, 8); }
        return;
    case UnitType::Submarine:
        for (float s : {-1.0f, 1.0f}) b.box({-0.1f, 0.0f, s * 0.1f}, {0.5f, 0.034f, 0.012f}, kHullBlackPale, 0.005f);  // listening arrays along the hull
        b.tube({0.18f, 0.25f, -0.01f}, {0.18f, 0.36f, -0.01f}, 0.006f, 0.005f, kSteelDark, 8);
        if (tier >= 2) { b.body({{-0.2f, 0.104f, 0.004f, 0.004f}, {-0.24f, 0.108f, 0.036f, 0.026f, 2.4f}, {-0.5f, 0.1f, 0.036f, 0.026f, 2.4f}, {-0.56f, 0.09f, 0.01f, 0.008f}}, kHullBlackPale, 14); }
        if (tier >= 3) { strip(0.2f, 0.17f, 0.031f, 0.12f); b.ball({0.18f, 0.366f, -0.01f}, 0.011f, blue, 8); }
        return;
    case UnitType::LandingShip:
        for (float s : {-1.0f, 1.0f}) close(-0.5f, 0.2f, s * 0.175f, 0.9f);
        radome(b, -0.6f, 0.35f, 0.07f, 0.024f);
        if (tier >= 2) { for (float s : {-1.0f, 1.0f}) { cells(-0.75f, 0.285f, s * 0.12f, 0.1f); close(0.66f, 0.205f, s * 0.215f, 0.7f); } }
        if (tier >= 3) { strip(0.13f, 0.18f, 0.2345f, 1.1f); b.ball({-0.69f, 0.49f, 0}, 0.014f, blue, 8); }
        return;
    default: return;
    }
}

const std::vector<ModelPlan>& shipPlans() {
    static const std::vector<ModelPlan> plans = {
        {patrolBoat, patrolHead, 0.27f, 0.112f, 0.35f, {{{-0.3f, 0.14f, 0}, Vent::Smoke}}, {0.16f, 0.16f}},
        {frigate, frigateHead, 0.41f, 0.17f, 0.55f, {{{-0.15f, 0.32f, 0}, Vent::Smoke}}, {0.1f, 0.26f}},
        {destroyer, destroyerHead, 0.68f, 0.188f, 0.7f, {{{-0.21f, 0.36f, 0}, Vent::Smoke}, {{-0.51f, 0.36f, 0}, Vent::Smoke}}, {0.38f, 0.28f}},
        {submarine, nullptr, 0, 0, 0.36f, {}, {0.85f, 0.02f}},
        {landingShip, nullptr, 0, 0, 0.5f, {{{-0.82f, 0.32f, 0}, Vent::Smoke}}},
    };
    return plans;
}

void torpedo(Builder& b) {
    b.body({{0.14f, 0, 0.003f, 0.003f}, {0.13f, 0, 0.014f, 0.014f}, {0.09f, 0, 0.02f, 0.02f}, {-0.1f, 0, 0.02f, 0.02f}, {-0.16f, 0, 0.007f, 0.007f}}, kHullBlackPale, 14);
    b.tube({0.08f, 0, 0}, {0.1f, 0, 0}, 0.0212f, 0.0212f, kBoat, 14, false);
    for (int i = 0; i < 4; ++i) {
        const float a = 1.571f * static_cast<float>(i), c = std::cos(a), s = std::sin(a);
        b.sheet({-0.1f, c * 0.015f, s * 0.015f}, {-0.16f, c * 0.006f, s * 0.006f}, {-0.16f, c * 0.034f, s * 0.034f}, {-0.13f, c * 0.034f, s * 0.034f}, kBronze);
    }
}
