// Gulf and Najdi neighbourhoods with protected skyline features.
#include "Landmarks.h"
#include "Models.h"

namespace {

constexpr Paint kMud{198, 160, 112, Plaster}, kCream{236, 224, 196, Plaster}, kStone{214, 196, 160, Plaster}, kSolar{40, 60, 104, Glass};

float pick(int seed, int k) { unsigned h = static_cast<unsigned>(seed * 7349 + k * 911) * 2654435761u; h ^= h >> 15; return static_cast<float>(h * 2246822519u >> 20) / 4095.0f; }

void tanks(Builder& b, float x, float y, float z, int n) {
    for (int i = 0; i < n; ++i) {
        const float px = x + 0.085f * static_cast<float>(i);
        b.tube({px, y, z}, {px, y + 0.065f, z}, 0.034f, 0.034f, kWhite, 12);
        b.tube({px, y + 0.065f, z}, {px, y + 0.076f, z}, 0.034f, 0.012f, kWhite, 12);
    }
}
void coolers(Builder& b, float hx, float hz, float y, int seed, int n) {
    for (int i = 0; i < n; ++i) b.cooler({(pick(seed, i * 3) - 0.5f) * 2 * hx, y, (pick(seed, i * 3 + 1) - 0.5f) * 2 * hz}, 0.42f);
}
void entrance(Builder& b, float x, float z, float w = 0.06f) {
    b.box({x, 0, z}, {w + 0.02f, 0.115f, 0.012f}, kConcreteDark, 0.002f);
    b.box({x, 0, z + 0.006f}, {w, 0.105f, 0.008f}, {96, 66, 44, Painted}, 0);
    b.box({x, 0.12f, z + 0.025f}, {w + 0.05f, 0.01f, 0.06f}, kConcrete, 0.002f);
}
void yardWall(Builder& b, float hx, float hz, Paint c) {
    for (float s : {-1.0f, 1.0f}) b.box({s * hx, -0.1f, 0}, {0.018f, 0.18f, hz * 2}, c, 0.003f);
    b.box({0, -0.1f, -hz}, {hx * 2, 0.18f, 0.018f}, c, 0.003f);
    for (float s : {-1.0f, 1.0f}) b.box({s * hx * 0.62f, -0.1f, hz}, {hx * 0.76f, 0.18f, 0.018f}, c, 0.003f);
    b.box({0, 0, hz}, {hx * 0.46f, 0.07f, 0.008f}, {70, 74, 76, Louver}, 0);
}

void villa(Builder& b, int seed, Paint c) {
    yardWall(b, 0.245f, 0.245f, c);
    b.walls({-0.02f, -0.1f, -0.03f}, {0.34f, 0.36f, 0.30f}, Facade, c, 2, 0.115f, kRoofPale, 0.035f);
    b.walls({0.10f, -0.1f, 0.10f}, {0.17f, 0.24f, 0.12f}, Facade, c, 1, 0.115f, kRoofPale, 0.03f);
    b.box({-0.11f, 0.26f, -0.11f}, {0.11f, 0.085f, 0.1f}, c, 0.004f);
    b.box({-0.11f, 0.345f, -0.11f}, {0.125f, 0.01f, 0.115f}, kRoofPale, 0.002f);
    entrance(b, -0.08f, 0.122f);
    tanks(b, 0.05f, 0.26f, -0.13f, 2);
    coolers(b, 0.1f, 0.05f, 0.26f, seed, 3);
    b.dish({0.10f, 0.14f, 0.1f}, 0.035f, 1.1f, 0.7f);
}
void villa1(Builder& b) { villa(b, 1, kCream); }
void villa2(Builder& b) { villa(b, 2, kStone); }
void villa3(Builder& b) { villa(b, 3, {244, 238, 226, Plaster}); }

// Mud-brick house: battered walls, stepped crenels, triangular openings, courtyard.
void oldHouse(Builder& b) {
    Paint wall = kMud;
    wall.m = Najdi;
    const auto block = [&](float x, float z, float w, float d, float h) {
        const float k = 0.02f;
        b.loft({{x - w / 2, z - d / 2}, {x + w / 2, z - d / 2}, {x + w / 2, z + d / 2}, {x - w / 2, z + d / 2}}, {{x - w / 2 + k, z - d / 2 + k}, {x + w / 2 - k, z - d / 2 + k}, {x + w / 2 - k, z + d / 2 - k}, {x - w / 2 + k, z + d / 2 - k}}, -0.1f, h, wall, {178, 144, 100, Roof});
        for (float sx : {-1.0f, 1.0f}) for (float sz : {-1.0f, 1.0f}) for (int i = 0; i < 3; ++i) b.box({x + sx * (w / 2 - 0.035f), h + 0.018f * static_cast<float>(i) - 0.003f, z + sz * (d / 2 - 0.035f)}, {0.05f - 0.014f * static_cast<float>(i), 0.021f, 0.05f - 0.014f * static_cast<float>(i)}, kCream, 0.002f);
        for (float t = -0.3f; t < 0.31f; t += 0.15f) for (float s : {-1.0f, 1.0f}) { b.box({x + t * w, h - 0.003f, z + s * (d / 2 - 0.026f)}, {0.03f, 0.022f, 0.016f}, kCream, 0.002f); b.box({x + s * (w / 2 - 0.026f), h - 0.003f, z + t * d}, {0.016f, 0.022f, 0.03f}, kCream, 0.002f); }
    };
    block(-0.1f, -0.08f, 0.27f, 0.31f, 0.24f);
    block(0.13f, -0.12f, 0.2f, 0.22f, 0.17f);
    block(-0.16f, 0.16f, 0.15f, 0.13f, 0.36f);
    b.box({0.1f, -0.1f, 0.21f}, {0.28f, 0.2f, 0.022f}, kMud, 0.004f);
    b.box({0.23f, -0.1f, 0.1f}, {0.022f, 0.2f, 0.22f}, kMud, 0.004f);
    b.box({0.07f, 0, 0.222f}, {0.055f, 0.08f, 0.008f}, {92, 58, 34, Painted}, 0);
}

void flats(Builder& b, int floors, Paint c, int seed) {
    const float h = 0.135f * static_cast<float>(floors) + 0.12f;
    b.box({0, -0.1f, 0}, {0.44f, 0.235f, 0.40f}, kConcrete, 0.004f);
    for (int i = 0; i < 4; ++i) { const float x = -0.16f + 0.107f * static_cast<float>(i); b.box({x, 0.012f, 0.198f}, {0.088f, 0.088f, 0.01f}, i % 2 ? kGlass : Paint{120, 126, 126, Louver}, 0); b.sheet({x - 0.046f, 0.115f, 0.2f}, {x + 0.046f, 0.115f, 0.2f}, {x + 0.046f, 0.09f, 0.25f}, {x - 0.046f, 0.09f, 0.25f}, i == 1 ? Paint{160, 60, 48, Cloth} : i == 2 ? Paint{60, 100, 90, Cloth} : kCanvas); }
    b.walls({0, 0.13f, 0}, {0.42f, h - 0.13f, 0.38f}, Facade, c, floors, 0.108f, kRoofPale, 0.04f);
    for (int f = 0; f < floors; ++f)  // balconies
        for (float x : {-0.105f, 0.105f}) {
            const float y = 0.15f + 0.135f * static_cast<float>(f);
            b.box({x, y, 0.21f}, {0.115f, 0.01f, 0.05f}, kConcrete, 0.002f);
            b.box({x, y + 0.01f, 0.233f}, {0.115f, 0.036f, 0.006f}, c, 0.001f);
        }
    b.box({-0.09f, h, -0.06f}, {0.12f, 0.1f, 0.12f}, c, 0.004f);
    tanks(b, 0.04f, h, -0.12f, 2);
    coolers(b, 0.15f, 0.12f, h, seed, 5);
    b.dish({0.14f, h, 0.1f}, 0.045f, 0.9f, 0.7f);
}
void flats4(Builder& b) { flats(b, 4, kCream, 4); }
void flats5(Builder& b) { flats(b, 5, {226, 206, 176, Plaster}, 5); }
void flats6(Builder& b) { flats(b, 6, {240, 234, 222, Plaster}, 6); }

void shops(Builder& b) {
    b.walls({0, -0.1f, 0}, {0.5f, 0.32f, 0.3f}, Plaster, kStone, 1, 0.12f, kRoofPale, 0.05f);
    const Paint sign[] = {{40, 110, 90, Painted}, {190, 60, 44, Painted}, {40, 80, 140, Painted}, {214, 160, 50, Painted}};
    for (int i = 0; i < 4; ++i) {
        const float x = -0.18f + 0.12f * static_cast<float>(i);
        b.box({x, 0.008f, 0.15f}, {0.1f, 0.095f, 0.008f}, kGlass, 0);
        b.box({x, 0.125f, 0.154f}, {0.108f, 0.036f, 0.014f}, sign[i], 0.002f);
        b.sheet({x - 0.052f, 0.118f, 0.155f}, {x + 0.052f, 0.118f, 0.155f}, {x + 0.052f, 0.098f, 0.205f}, {x - 0.052f, 0.098f, 0.205f}, {sign[i].r, sign[i].g, sign[i].b, Cloth});
    }
    coolers(b, 0.19f, 0.09f, 0.22f, 8, 6);
}

void office(Builder& b) {
    b.box({0, -0.1f, 0}, {0.5f, 0.12f, 0.46f}, kConcrete, 0.006f);
    b.walls({0, 0.02f, 0}, {0.44f, 1.02f, 0.38f}, Office, {232, 226, 214}, 7, 0.095f, kRoof, 0.045f);
    b.walls({0, 0.02f, 0.05f}, {0.17f, 1.13f, 0.33f}, Glass, {150, 180, 194, Glass}, 8, 0.1f, kRoof, 0.03f);
    b.box({0.1f, 1.04f, -0.07f}, {0.16f, 0.09f, 0.16f}, kVent, 0.004f);
    coolers(b, 0.16f, 0.13f, 1.04f, 12, 5);
    b.box({0, 0.15f, 0.24f}, {0.22f, 0.014f, 0.09f}, kSteel, 0.003f);
}
void office2(Builder& b) {
    b.box({0, -0.1f, 0}, {0.5f, 0.12f, 0.48f}, kConcrete, 0.006f);
    b.walls({-0.07f, 0.02f, 0}, {0.3f, 1.3f, 0.4f}, Office, {206, 188, 160}, 9, 0.1f, kRoof, 0.045f);
    b.walls({0.14f, 0.02f, 0.02f}, {0.16f, 0.86f, 0.36f}, Office, {240, 236, 226}, 6, 0.09f, kRoofPale, 0.04f);
    b.box({-0.07f, 1.32f, 0}, {0.16f, 0.1f, 0.18f}, kVent, 0.004f);
    b.tube({-0.12f, 1.4f, 0.05f}, {-0.12f, 1.72f, 0.05f}, 0.007f, 0.003f, kSteel, 6);
    coolers(b, 0.05f, 0.12f, 0.88f, 14, 2);
}

// Three glass towers: tapered with a fin crown, twisted prism, round with bands.
void towerA(Builder& b) {
    b.box({0, -0.1f, 0}, {0.54f, 0.2f, 0.54f}, kStone, 0.008f);
    const float r[] = {0.205f, 0.2f, 0.185f, 0.162f, 0.13f}, y[] = {0.1f, 0.75f, 1.4f, 2.0f, 2.5f};
    const auto ring = [](float k) { const float c = k * 0.62f; return std::vector<Vector2>{{-k, -c}, {-c, -k}, {c, -k}, {k, -c}, {k, c}, {c, k}, {-c, k}, {-k, c}}; };
    for (int i = 0; i < 4; ++i) { b.loft(ring(r[i]), ring(r[i + 1]), y[i], y[i + 1], {134, 172, 196, Glass}, kRoof); b.loft(ring(r[i + 1] * 1.03f), ring(r[i + 1] * 1.03f), y[i + 1] - 0.012f, y[i + 1] + 0.012f, kSteel, kSteel); }
    for (float s : {-1.0f, 1.0f}) { b.enter({0, 0, s * 0.1f}); b.hull({{-0.13f, 2.45f}, {0.13f, 2.45f}, {0.03f, 2.86f}, {-0.03f, 2.86f}}, 0.012f, kSteel); b.leave(); }
    b.tube({0, 2.5f, 0}, {0, 3.15f, 0}, 0.014f, 0.004f, kSteel, 8);
    b.ball({0, 3.15f, 0}, 0.013f, kBeacon, 8);
}
void towerB(Builder& b) {
    b.box({0, -0.1f, 0}, {0.52f, 0.24f, 0.5f}, kConcrete, 0.008f);
    const int n = 14;
    const auto ring = [](int i) { const float a = 0.075f * static_cast<float>(i), k = 0.2f - 0.0045f * static_cast<float>(i); std::vector<Vector2> p; for (int j = 0; j < 4; ++j) for (float e : {-0.22f, 0.22f}) { const float t = a + PI / 2 * static_cast<float>(j) + e + PI / 4; p.push_back({std::cos(t) * k * 1.2f, std::sin(t) * k * 1.2f}); } return p; };
    for (int i = 0; i < n; ++i) { const float y = 0.14f + 0.148f * static_cast<float>(i); b.loft(ring(i), ring(i + 1), y, y + 0.148f, {158, 186, 190, Glass}, kRoof); if (i % 2) b.loft(ring(i + 1), ring(i + 1), y + 0.14f, y + 0.153f, kWhite, kWhite); }
    b.box({0, 2.21f, 0}, {0.17f, 0.09f, 0.17f}, kVent, 0.005f);
    b.tube({0.05f, 2.3f, 0}, {0.05f, 2.62f, 0}, 0.008f, 0.003f, kSteel, 6);
}
void towerC(Builder& b) {
    b.box({0, -0.1f, 0}, {0.5f, 0.2f, 0.5f}, kStone, 0.008f);
    for (int i = 0; i < 12; ++i) { const float y = 0.1f + 0.14f * static_cast<float>(i); b.tube({0, y, 0}, {0, y + 0.115f, 0}, 0.19f, 0.19f, {128, 164, 184, Glass}, 24, false); b.tube({0, y + 0.115f, 0}, {0, y + 0.14f, 0}, 0.2f, 0.2f, kCream, 24); }
    b.tube({0, 1.78f, 0}, {0, 1.9f, 0}, 0.13f, 0.12f, kCream, 20);
    b.ball({0, 1.9f, 0}, 0.12f, {120, 160, 170, Glass}, 18, 0.7f, true);
    b.tube({0, 1.98f, 0}, {0, 2.3f, 0}, 0.008f, 0.003f, kSteel, 6);
}

void mosque(Builder& b) {
    b.slab({0, -0.1f, 0}, {0.66f, 0.12f, 0.6f}, kStone, {226, 216, 196, Apron}, 0.004f);
    b.walls({-0.04f, 0.02f, -0.06f}, {0.38f, 0.25f, 0.34f}, Najdi, {240, 230, 206}, 2, 0.12f, kRoofPale, 0.03f);
    b.tube({-0.04f, 0.27f, -0.06f}, {-0.04f, 0.33f, -0.06f}, 0.125f, 0.125f, kCream, 20);
    const float r[] = {0.128f, 0.134f, 0.12f, 0.088f, 0.045f, 0.008f}, y[] = {0.33f, 0.37f, 0.415f, 0.455f, 0.485f, 0.51f};
    for (int i = 0; i < 5; ++i) b.tube({-0.04f, y[i], -0.06f}, {-0.04f, y[i + 1], -0.06f}, r[i], r[i + 1], {206, 196, 160, Steel}, 20, false);
    b.tube({-0.04f, 0.505f, -0.06f}, {-0.04f, 0.56f, -0.06f}, 0.005f, 0.003f, kYellow, 6);
    for (int i = 0; i < 6; ++i) {  // arcade
        const float x = -0.215f + 0.07f * static_cast<float>(i);
        b.tube({x, 0.02f, 0.19f}, {x, 0.13f, 0.19f}, 0.01f, 0.01f, kCream, 8);
    }
    b.box({-0.04f, 0.13f, 0.155f}, {0.39f, 0.032f, 0.09f}, kCream, 0.004f);
    b.box({-0.04f, 0.02f, 0.112f}, {0.07f, 0.12f, 0.008f}, {84, 58, 38, Painted}, 0);
    // Minaret
    const float mx = 0.23f, mz = 0.16f;
    b.box({mx, 0, mz}, {0.09f, 0.3f, 0.09f}, kCream, 0.005f);
    b.tube({mx, 0.3f, mz}, {mx, 0.68f, mz}, 0.035f, 0.031f, kCream, 14);
    for (float k : {0.52f, 0.68f}) b.tube({mx, k, mz}, {mx, k + 0.018f, mz}, 0.052f, 0.056f, kCream, 14);
    b.tube({mx, 0.69f, mz}, {mx, 0.79f, mz}, 0.024f, 0.022f, kCream, 12);
    b.tube({mx, 0.79f, mz}, {mx, 0.87f, mz}, 0.03f, 0.002f, {206, 196, 160, Steel}, 12);
    b.tube({mx, 0.865f, mz}, {mx, 0.92f, mz}, 0.004f, 0.002f, kYellow, 6);
}

void warehouse(Builder& b) {
    b.enter({0, 0, 0});
    b.hull({{-0.27f, -0.1f}, {0.27f, -0.1f}, {0.27f, 0.17f}, {0, 0.24f}, {-0.27f, 0.17f}}, 0.22f, kSheet);
    for (float x : {-0.13f, 0.13f}) { b.box({x, 0, 0.222f}, {0.14f, 0.13f, 0.01f}, {120, 134, 146, Louver}, 0); b.box({x, 0.2f, -0.06f}, {0.05f, 0.03f, 0.05f}, kVent, 0.002f); }
    b.sheet({-0.2f, 0.196f, -0.12f}, {-0.07f, 0.229f, -0.12f}, {-0.07f, 0.229f, 0.12f}, {-0.2f, 0.196f, 0.12f}, kSolar);
    b.leave();
    b.container({0.0f, 0, 0.29f}, 0, {178, 72, 44, Corrugated});
}

// Permanent silhouettes at the centre of the five strategic cities. These are geographic set pieces, not buildings.
void riyadhLandmark(Builder& b) {
    b.box({0, -0.1f, 0}, {0.82f, 0.16f, 0.72f}, kStone, 0.012f);
    for (float x : {-0.24f, 0.24f}) {
        b.walls({x, 0, 0}, {0.18f, 1.75f, 0.28f}, Glass, {132, 168, 188, Glass}, 12, 0.09f, kRoof, 0.035f);
        b.box({x, 1.76f, 0}, {0.21f, 0.08f, 0.31f}, kSteel, 0.006f);
    }
    b.walls({0, 0, 0}, {0.33f, 1.14f, 0.28f}, Glass, {132, 168, 188, Glass}, 8, 0.09f, kRoof, 0.035f);
    b.box({0, 1.76f, 0}, {0.36f, 0.08f, 0.30f}, kSteel, 0.006f);
    for (float s : {-1.f, 1.f}) b.tube({0, 1.13f, 0}, {s * 0.18f, 1.49f, 0}, 0.11f, 0.055f, kGlass, 8);
    b.tube({0.57f, 0, 0.05f}, {0.57f, 1.06f, 0.05f}, 0.24f, 0.09f, {148, 176, 188, Glass}, 4);
    b.ball({0.57f, 1.14f, 0.05f}, 0.105f, kYellow, 12);
    b.tube({0.57f, 1.23f, 0.05f}, {0.57f, 1.54f, 0.05f}, 0.07f, 0.008f, kSteel, 4);
}

void jeddahLandmark(Builder& b) {
    b.slab({0, -0.1f, 0}, {0.75f, 0.15f, 0.62f}, {214, 224, 226, Concrete}, {126, 174, 190, Glass}, 0.01f);
    // A slender, tapering coastal tower with three wings and a long spire.
    for (int i = 0; i < 12; ++i) {
        const float y = 0.08f + i * 0.19f, r = 0.19f - i * 0.010f;
        b.tube({0, y, 0}, {0, y + 0.17f, 0}, r, r * 0.94f, {142, 184, 196, Glass}, 12, false);
    }
    b.tube({0, 2.22f, 0}, {0, 3.05f, 0}, 0.026f, 0.003f, kSteel, 8);
    for (float a : {0.0f, 2.094f, 4.188f}) {
        const Vector3 d{std::cos(a), 0, std::sin(a)};
        b.beam({0, 0.22f, 0}, {d.x * 0.46f, 0.15f, d.z * 0.46f}, 0.018f, kSteel);
        b.box({d.x * 0.46f, 0.12f, d.z * 0.46f}, {0.30f, 0.08f, 0.28f}, kConcrete, 0.006f);
    }
}

void dammamLandmark(Builder& b) {
    b.slab({0, -0.1f, 0}, {0.88f, 0.16f, 0.72f}, kStone, {206, 222, 224, Concrete}, 0.012f);
    // Port gantry, storage tanks and a radar dome establish the Gulf industrial skyline.
    for (float x : {-0.43f, 0.43f}) b.lattice({x, 0, 0}, 1.35f, 0.055f, 0.055f, 10, 0.012f, kRed);
    b.truss({-0.43f, 1.30f, 0}, {0.43f, 1.30f, 0}, 0.07f, 12, 0.016f, kRed);
    b.box({-0.17f, 0.62f, 0.12f}, {0.31f, 1.20f, 0.28f}, {142, 176, 188, Glass}, 0.008f);
    for (float x : {0.17f, 0.42f}) {
        b.tube({x, 0, -0.22f}, {x, 0.52f, -0.22f}, 0.14f, 0.14f, kWhite, 16);
        b.tube({x, 0.52f, -0.22f}, {x, 0.59f, -0.22f}, 0.14f, 0.10f, kSteel, 16);
    }
    b.box({-0.42f, 0.14f, 0.30f}, {0.25f, 0.26f, 0.22f}, kConcrete, 0.006f);
    b.tube({-0.42f, 0.27f, 0.30f}, {-0.42f, 0.44f, 0.30f}, 0.085f, 0.085f, {130, 174, 190, Glass}, 16);
}

void kharjLandmark(Builder& b) {
    b.slab({0, -0.1f, 0}, {0.84f, 0.16f, 0.72f}, {192, 180, 142, Concrete}, {114, 142, 82, Sand}, 0.01f);
    // Grain silos, an elevated water tank and irrigated field rows mark the agricultural region.
    for (float x : {-0.34f, -0.10f, 0.14f}) {
        b.tube({x, 0, -0.08f}, {x, 0.70f, -0.08f}, 0.105f, 0.105f, kWhite, 16);
        b.tube({x, 0.70f, -0.08f}, {x, 0.83f, -0.08f}, 0.105f, 0.018f, kSteel, 16);
    }
    b.lattice({0.42f, 0, 0.10f}, 0.95f, 0.10f, 0.10f, 8, 0.012f, kSteel);
    b.tube({0.42f, 0.95f, 0.10f}, {0.42f, 1.25f, 0.10f}, 0.24f, 0.20f, {124, 164, 182, Glass}, 18);
    b.tube({0.42f, 1.25f, 0.10f}, {0.42f, 1.32f, 0.10f}, 0.20f, 0.12f, kSteel, 18);
    for (float x : {-0.42f, -0.24f, -0.06f, 0.12f}) b.box({x, 0.015f, 0.33f}, {0.08f, 0.02f, 0.36f}, {84, 118, 58, Sand}, 0);
}

void jizanLandmark(Builder& b) {
    b.slab({0, -0.1f, 0}, {0.90f, 0.16f, 0.70f}, {210, 224, 220, Concrete}, {82, 148, 164, Glass}, 0.012f);
    // A working Red Sea port, with a lighthouse, container stacks and a compact industrial skyline.
    b.tube({-0.35f, 0, -0.12f}, {-0.35f, 0.92f, -0.12f}, 0.095f, 0.055f, kWhite, 16);
    b.box({-0.35f, 0.90f, -0.12f}, {0.16f, 0.10f, 0.16f}, kRed, 0.004f);
    b.ball({-0.35f, 0.98f, -0.12f}, 0.065f, kBeacon, 12);
    b.lattice({0.12f, 0, -0.02f}, 1.16f, 0.06f, 0.06f, 9, 0.013f, kYellow);
    b.truss({0.12f, 1.10f, -0.02f}, {0.62f, 1.10f, -0.02f}, 0.05f, 8, 0.014f, kYellow);
    for (int i = 0; i < 3; ++i) b.container({0.10f + 0.18f * i, 0.12f, 0.30f}, i % 2, i == 1 ? Paint{178, 72, 44, Corrugated} : Paint{56, 108, 132, Corrugated});
    b.box({-0.10f, 0.43f, -0.36f}, {0.20f, 0.86f, 0.18f}, {142, 180, 192, Glass}, 0.008f);
    b.tube({0.47f, 0, -0.32f}, {0.47f, 1.20f, -0.32f}, 0.08f, 0.05f, kConcrete, 12);
}

}  // namespace

const std::vector<TownPlan>& townPlans() {
    static const std::vector<TownPlan> plans = [] { std::vector<TownPlan> result = {
        {villa1, TownPlan::Villa}, {villa2, TownPlan::Villa}, {villa3, TownPlan::Villa}, {oldHouse, TownPlan::OldHouse},
        {flats4, TownPlan::Flats}, {flats5, TownPlan::Flats}, {flats6, TownPlan::Flats}, {shops, TownPlan::Shop},
        {office, TownPlan::Office}, {office2, TownPlan::Office}, {towerA, TownPlan::Tower}, {towerB, TownPlan::Tower}, {towerC, TownPlan::Tower},
        {mosque, TownPlan::Mosque}, {warehouse, TownPlan::Warehouse},
        {riyadhLandmark, TownPlan::Landmark}, {jeddahLandmark, TownPlan::Landmark}, {dammamLandmark, TownPlan::Landmark},
        {kharjLandmark, TownPlan::Landmark}, {jizanLandmark, TownPlan::Landmark},
    };
    for (auto f : skyline::features) result.push_back({f.build, TownPlan::Landmark});
    return result; }();
    return plans;
}

// ---------------------------------------------------------------- plants, rocks, map objects

void palm(Builder& b) {
    Vector3 p{0, -0.05f, 0};
    for (int i = 0; i < 6; ++i) {  // slightly leaning trunk, ringed
        const float k = static_cast<float>(i + 1) / 6;
        const Vector3 q{0.05f * k * k, 0.46f * k, 0.02f * k};
        b.tube(p, q, 0.024f - 0.0015f * static_cast<float>(i), 0.019f - 0.0015f * static_cast<float>(i), {132, 104, 72, Cloth}, 8, false);
        p = q;
    }
    for (int i = 0; i < 15; ++i) {
        const float a = 2.4f * static_cast<float>(i), up = 0.10f - 0.012f * static_cast<float>(i), len = 0.21f - 0.003f * static_cast<float>(i);
        const Vector3 d{std::cos(a), 0, std::sin(a)}, w{-d.z * 0.024f, 0, d.x * 0.024f};
        Vector3 last = p;
        for (int k = 1; k <= 3; ++k) {
            const float t = static_cast<float>(k) / 3, y = p.y + up * std::sin(t * 2.2f) - 0.13f * t * t;
            const Vector3 q{p.x + d.x * len * t, y, p.z + d.z * len * t};
            const float s0 = k == 1 ? 0.35f : 1, s1 = k == 3 ? 0.1f : 1;
            const Paint leaf{static_cast<unsigned char>(88 + i * 3), static_cast<unsigned char>(118 + i * 2), 58, Cloth};
            b.sheet({last.x - w.x * s0, last.y - 0.008f, last.z - w.z * s0}, last, q, {q.x - w.x * s1, q.y - 0.012f, q.z - w.z * s1}, leaf);
            b.sheet(last, {last.x + w.x * s0, last.y - 0.008f, last.z + w.z * s0}, {q.x + w.x * s1, q.y - 0.012f, q.z + w.z * s1}, q, leaf);
            last = q;
        }
    }
    for (int i = 0; i < 4; ++i) b.ball({p.x + 0.03f * std::cos(1.6f * static_cast<float>(i)), p.y - 0.025f, p.z + 0.03f * std::sin(1.6f * static_cast<float>(i))}, 0.014f, {150, 82, 38, Cloth}, 7, 1.3f);
}

void shrub(Builder& b) {
    for (int i = 0; i < 16; ++i) {
        const float a = 2.4f * static_cast<float>(i), r = 0.05f + 0.055f * pick(31, i), h = 0.05f + 0.06f * pick(32, i), w = 0.022f;
        const Vector3 d{std::cos(a), 0, std::sin(a)}, s{-d.z * w, 0, d.x * w}, q{d.x * r, h, d.z * r};
        const Paint c = i % 3 ? Paint{118, 122, 74, Cloth} : Paint{146, 132, 84, Cloth};
        b.beam({0, -0.01f, 0}, q, 0.004f, {110, 90, 62, Cloth});
        b.sheet({q.x * 0.35f - s.x, q.y * 0.4f, q.z * 0.35f - s.z}, {q.x * 0.35f + s.x, q.y * 0.4f, q.z * 0.35f + s.z}, {q.x + s.x * 0.7f, q.y, q.z + s.z * 0.7f}, {q.x - s.x * 0.7f, q.y + 0.01f, q.z - s.z * 0.7f}, c);
    }
}

void rock(Builder& b, int kind) {
    const int seg = 9, rings = 5, parts = kind == 0 ? 1 : 3;
    for (int k = 0; k < parts; ++k) {
        const float s = kind == 0 ? 0.15f : k == 0 ? 0.12f : 0.055f + 0.02f * static_cast<float>(k), a0 = 2.2f * static_cast<float>(k), d = k ? 0.14f : 0;
        const Vector3 o{std::cos(a0) * d, -0.02f, std::sin(a0) * d};
        const auto at = [&](int i, int j) {
            const float a = 2 * PI * static_cast<float>(i % seg) / seg, e = -0.3f + (PI / 2 + 0.3f) * static_cast<float>(j) / rings;
            const float r = s * (0.80f + 0.16f * std::sin(a * 2 + static_cast<float>(kind * 3 + k)) + 0.17f * pick(kind * 17 + k * 5 + 40, (i % seg) * 7 + (j == rings ? 0 : j * 31)));
            return Vector3{o.x + std::cos(e) * std::cos(a) * r, o.y + std::sin(e) * r * (kind == 2 ? 1.25f : 0.72f), o.z + std::cos(e) * std::sin(a) * r};
        };
        const Paint c = kind == 2 ? Paint{150, 112, 82, Concrete} : Paint{168, 144, 112, Concrete};
        for (int j = 0; j < rings; ++j) for (int i = 0; i < seg; ++i) { b.face({at(i, j), at(i + 1, j), at(i + 1, j + 1)}, o, c); b.face({at(i, j), at(i + 1, j + 1), at(i, j + 1)}, o, c); }
    }
}

// Marks a city: stone base, tall pole, large cloth in the owner's colour.
void siteFlag(Builder& b) {
    b.slab({0, -0.3f, 0}, {0.42f, 0.36f, 0.42f}, kStone, kStone, 0.012f);
    b.box({0, 0.06f, 0}, {0.26f, 0.06f, 0.26f}, kConcrete, 0.01f);
    b.tube({0, 0.1f, 0}, {0, 2.5f, 0}, 0.026f, 0.014f, kSteel, 12);
    b.ball({0, 2.52f, 0}, 0.03f, kYellow, 12);
    Vector3 a{0.015f, 2.45f, 0}, c{0.015f, 1.95f, 0};
    for (int i = 1; i <= 9; ++i) {
        const float t = static_cast<float>(i) / 9, w = 0.06f * std::sin(t * 7) * t;
        const Vector3 d{0.015f + 0.82f * t, 2.45f - 0.05f * t, w}, e{0.015f + 0.82f * t, 1.95f - 0.05f * t, w};
        b.sheet(a, d, e, c, {255, 255, 255, Cloth, 255});
        a = d; c = e;
    }
    for (float s : {-1.0f, 1.0f}) { b.tube({s * 0.16f, 0.06f, 0.16f}, {s * 0.16f, 0.12f, 0.16f}, 0.03f, 0.022f, kSteelDark, 8); b.ball({s * 0.16f, 0.13f, 0.16f}, 0.022f, kLamp, 8); }
}

// A well nobody pumps yet: capped wellhead, small pit, marker posts.
void oilWell(Builder& b) {
    b.tube({0, -0.2f, 0}, {0, 0.02f, 0}, 0.42f, 0.36f, {150, 128, 92, Sand}, 22);
    b.tube({0, 0.0f, 0}, {0, 0.032f, 0}, 0.27f, 0.24f, {40, 32, 26, Painted}, 20);
    b.tube({0, 0.0f, 0}, {0, 0.06f, 0}, 0.12f, 0.12f, kConcreteDark, 16);
    b.tube({0, 0.04f, 0}, {0, 0.36f, 0}, 0.036f, 0.032f, kSteelDark, 12);
    for (float y : {0.09f, 0.2f, 0.3f}) b.tube({0, y, 0}, {0, y + 0.022f, 0}, 0.066f, 0.066f, kSteel, 12);
    for (float s : {-1.0f, 1.0f}) { b.tube({0, 0.16f, 0}, {s * 0.15f, 0.16f, 0}, 0.022f, 0.022f, kSteelDark, 8); b.tube({s * 0.15f, 0.16f, 0}, {s * 0.165f, 0.16f, 0}, 0.045f, 0.045f, kRed, 12); }
    b.tube({0, 0.36f, 0}, {0, 0.38f, 0}, 0.05f, 0.05f, kYellow, 12);
    for (int i = 0; i < 4; ++i) {
        const float a = 0.785f + 1.571f * static_cast<float>(i), x = std::cos(a) * 0.72f, z = std::sin(a) * 0.72f;
        b.tube({x, -0.2f, z}, {x, 0.2f, z}, 0.02f, 0.02f, kWhite, 8);
        b.tube({x, 0.1f, z}, {x, 0.15f, z}, 0.0215f, 0.0215f, kRed, 8, false);
    }
    b.pipe({{0.17f, 0.16f, 0}, {0.3f, 0.16f, 0}, {0.3f, 0.02f, 0.05f}, {0.55f, 0.02f, 0.12f}}, 0.018f, kRustPipe, 8);
}

// Tower crane beside a building that is going up.
void crane(Builder& b) {
    b.box({0, 0, 0}, {0.26f, 0.08f, 0.26f}, kConcrete, 0.01f);
    b.lattice({0, 0.08f, 0}, 1.75f, 0.1f, 0.1f, 15, 0.014f, kYellow);
    b.box({0, 1.83f, 0}, {0.13f, 0.06f, 0.13f}, kSteelDark, 0.006f);
    b.box({0.09f, 1.84f, 0.07f}, {0.12f, 0.11f, 0.09f}, {150, 176, 188, Glass}, 0.008f);
    b.lattice({0, 1.88f, 0}, 0.3f, 0.09f, 0.02f, 3, 0.012f, kYellow);
    b.truss({0.04f, 1.98f, 0.035f}, {1.35f, 1.98f, 0.035f}, 0.07f, 16, 0.011f, kYellow);
    b.truss({0.04f, 1.98f, -0.035f}, {1.35f, 1.98f, -0.035f}, 0.07f, 16, 0.011f, kYellow);
    b.truss({-0.04f, 1.96f, 0}, {-0.5f, 1.96f, 0}, 0.05f, 6, 0.012f, kYellow);
    for (float x : {-0.36f, -0.45f}) b.box({x, 1.76f, 0}, {0.07f, 0.17f, 0.1f}, kConcreteDark, 0.006f);
    b.beam({0, 2.17f, 0}, {1.0f, 1.99f, 0}, 0.006f, kBlack);
    b.beam({0, 2.17f, 0}, {-0.46f, 1.97f, 0}, 0.006f, kBlack);
    b.box({0.86f, 1.88f, 0}, {0.07f, 0.04f, 0.09f}, kSteelDark, 0.004f);
    b.beam({0.86f, 1.2f, 0}, {0.86f, 1.9f, 0}, 0.004f, kBlack);
    b.box({0.86f, 1.12f, 0}, {0.18f, 0.06f, 0.06f}, kSteelDark, 0.004f);
}
