#include "Architecture.h"
// What a building gains with every level: works of defence, power, signals, production and optics around and on top of it.
// The pieces look for free ground and flat roofs of the finished building by themselves, so none stands in a wall, on a
// runway or in the way out.
#include "Models.h"
#include <algorithm>
#include <mutex>

namespace {

constexpr float kStep = 0.05f, kGround = 0.06f;
constexpr Paint kGlow{96, 196, 255, Painted, 64}, kCell{34, 52, 92, Glass}, kArmoured{118, 122, 116, Armour}, kShelter{124, 128, 98, Painted};

struct Area { float x0, z0, x1, z1; };

// How high the building stands above each small square of its ground.
class Lie {
public:
    Lie(float w, float h, const Builder& b) : w_(static_cast<int>(w / kStep + 0.5f)), h_(static_cast<int>(h / kStep + 0.5f)), low_(static_cast<size_t>(w_ * h_), 99.0f), high_(low_.size(), 0.0f) {
        for (size_t i = 0; i + 2 < b.v.size(); i += 3) {
            const Vector3 &p = b.v[i].p, &q = b.v[i + 1].p, &r = b.v[i + 2].p;
            const float far = std::max({Vector3Distance(p, q), Vector3Distance(q, r), Vector3Distance(r, p)});
            const int n = std::max(1, static_cast<int>(far / (kStep * 0.7f)) + 1);
            for (int j = 0; j <= n; ++j)
                for (int k = 0; j + k <= n; ++k) {
                    const float s = static_cast<float>(j) / static_cast<float>(n), t = static_cast<float>(k) / static_cast<float>(n);
                    note(Vector3Add(Vector3Scale(p, 1 - s - t), Vector3Add(Vector3Scale(q, s), Vector3Scale(r, t))));
                }
        }
        low_ = high_;
    }
    void forbid(Area a) { each(a, [&](size_t i) { high_[i] = 50; low_[i] = 0; }); }
    void raise(Area a, float y) { each(a, [&](size_t i) { high_[i] = std::max(high_[i], y); low_[i] = std::min(low_[i], 0.0f); }); }
    // Free ground of this size, the most outlying first; none: false.
    template <class F> bool ground(float w, float d, F&& worth, Vector2& at) const {
        return search(w, d, at, [&](float x, float z, float low, float high) { return high < kGround + 0.034f && low > -1 ? worth(x, z) : -1e9f; });
    }
    // A flat piece of roof, the highest first.
    bool roof(float w, float d, Vector3& at) const {
        Vector2 q;
        float y = 0;
        const bool found = search(w, d, q, [&](float x, float z, float low, float high) { return high - low < 0.02f && high > 0.25f ? high * 3 - std::fabs(x) - std::fabs(z) : -1e9f; });
        if (found) each({q.x - kStep, q.y - kStep, q.x + kStep, q.y + kStep}, [&](size_t i) { y = std::max(y, high_[i]); });
        at = {q.x, y, q.y};
        return found;
    }

private:
    int w_, h_;
    std::vector<float> low_, high_;
    void note(Vector3 p) {
        const int x = static_cast<int>(std::floor(p.x / kStep)) + w_ / 2, z = static_cast<int>(std::floor(p.z / kStep)) + h_ / 2;
        if (x < 0 || z < 0 || x >= w_ || z >= h_) return;
        float& v = high_[static_cast<size_t>(z * w_ + x)];
        v = std::max(v, p.y);
    }
    template <class F> void each(Area a, F&& f) const {
        for (int z = std::max(0, static_cast<int>(std::floor(a.z0 / kStep)) + h_ / 2); z < h_ && static_cast<float>(z - h_ / 2) * kStep < a.z1 - 0.001f; ++z)
            for (int x = std::max(0, static_cast<int>(std::floor(a.x0 / kStep)) + w_ / 2); x < w_ && static_cast<float>(x - w_ / 2) * kStep < a.x1 - 0.001f; ++x) f(static_cast<size_t>(z * w_ + x));
    }
    template <class F> bool search(float w, float d, Vector2& at, F&& worth) const {
        const int a = std::max(1, static_cast<int>(std::ceil(w / kStep - 0.01f))), c = std::max(1, static_cast<int>(std::ceil(d / kStep - 0.01f)));
        float best = -1e8f;
        for (int z = 1; z + c < h_; ++z)
            for (int x = 1; x + a < w_; ++x) {
                float low = 1e9f, high = -1e9f;
                for (int j = 0; j < c && high < 40; ++j)
                    for (int i = 0; i < a; ++i) { const size_t k = static_cast<size_t>((z + j) * w_ + x + i); low = std::min(low, low_[k]); high = std::max(high, high_[k]); }
                const float mx = (static_cast<float>(x - w_ / 2) + static_cast<float>(a) / 2) * kStep, mz = (static_cast<float>(z - h_ / 2) + static_cast<float>(c) / 2) * kStep;
                if (const float v = worth(mx, mz, low, high); v > best) { best = v; at = {mx, mz}; }
            }
        return best > -1e7f;
    }
};

// ---------------------------------------------------------------- the pieces, each around (0, 0, 0)

void generator(Builder& b) {
    b.box({0, 0, 0}, {0.34f, 0.03f, 0.19f}, kConcrete, 0.004f);
    b.box({0, 0.03f, 0}, {0.3f, 0.15f, 0.15f}, {112, 128, 104, Louver}, 0.01f);
    b.box({0.08f, 0.08f, 0.078f}, {0.09f, 0.06f, 0.008f}, kYellow, 0.002f);
    b.tube({-0.1f, 0.18f, 0}, {-0.1f, 0.27f, 0}, 0.014f, 0.014f, kSteelDark, 8);
    b.pipe({{0.15f, 0.06f, 0}, {0.18f, 0.06f, 0}, {0.18f, 0, 0}}, 0.009f, kBlack, 6);
}

void floodlight(Builder& b) {
    b.box({0, 0, 0}, {0.07f, 0.03f, 0.07f}, kConcrete, 0.004f);
    b.tube({0, 0, 0}, {0, 0.62f, 0}, 0.014f, 0.009f, kSteel, 8);
    b.beam({0, 0.62f, -0.09f}, {0, 0.62f, 0.09f}, 0.012f, kSteelDark);
    for (float z : {-0.07f, 0.0f, 0.07f}) { b.box({0, 0.6f, z}, {0.03f, 0.05f, 0.05f}, kSteelDark, 0.004f); b.box({0.017f, 0.605f, z}, {0.006f, 0.04f, 0.042f}, kLamp, 0); }
}

void signalPost(Builder& b) {  // a shelter with its lattice mast
    b.box({0, 0, 0.03f}, {0.3f, 0.16f, 0.18f}, kShelter, 0.01f);
    b.box({0.06f, 0.02f, 0.122f}, {0.07f, 0.12f, 0.006f}, kSteelDark, 0.002f);
    b.box({0, 0.16f, 0.03f}, {0.32f, 0.012f, 0.2f}, kTeam, 0.003f);
    b.lattice({-0.09f, 0, -0.12f}, 0.95f, 0.07f, 0.03f, 8, 0.007f, kSteel);
    for (float y : {0.62f, 0.78f}) b.beam({-0.17f, y, -0.12f}, {-0.01f, y, -0.12f}, 0.006f, kSteel);
    b.tube({-0.06f, 0.5f, -0.12f}, {-0.02f, 0.5f, -0.12f}, 0.05f, 0.05f, kWhite, 14);
    b.ball({-0.09f, 0.97f, -0.12f}, 0.014f, kBeacon, 8);
}

void store(Builder& b) {
    b.container({0, 0, 0}, 0, own(Paint{168, 176, 150}));
    b.container({0.02f, 0.215f, 0}, 0, {150, 146, 132});
}

void coolers(Builder& b) {
    b.box({0, 0, 0}, {0.42f, 0.025f, 0.2f}, kSteelDark, 0.004f);
    for (float x : {-0.13f, 0.0f, 0.13f}) b.cooler({x, 0.025f, 0}, 0.62f);
    b.pipe({{-0.2f, 0.05f, 0.08f}, {0.2f, 0.05f, 0.08f}}, 0.012f, kSteel, 8);
}

void sunPanels(Builder& b) {
    for (float z : {-0.1f, 0.1f}) {
        b.hull({{-0.2f, 0}, {0.2f, 0}, {0.2f, 0.012f}, {-0.2f, 0.012f}}, 0.012f, kSteelDark);
        const Vector3 p[] = {{-0.2f, 0.025f, z + 0.075f}, {0.2f, 0.025f, z + 0.075f}, {0.2f, 0.115f, z - 0.065f}, {-0.2f, 0.115f, z - 0.065f}};
        b.sheet(p[0], p[1], p[2], p[3], kCell);
        for (int i = 0; i <= 4; ++i) { const float t = static_cast<float>(i) / 4; b.beam(Vector3Lerp(p[0], p[1], t), Vector3Lerp(p[3], p[2], t), 0.005f, kWhite); }
        b.beam(p[0], p[1], 0.006f, kWhite); b.beam(p[2], p[3], 0.006f, kWhite);
        for (float x : {-0.17f, 0.17f}) b.beam({x, 0, z - 0.06f}, {x, 0.11f, z - 0.06f}, 0.008f, kSteelDark);
    }
}

void radome(Builder& b, float r) {
    b.tube({0, 0, 0}, {0, r * 0.55f, 0}, r * 0.75f, r * 0.7f, kConcrete, 16);
    b.tube({0, r * 0.5f, 0}, {0, r * 0.58f, 0}, r * 0.78f, r * 0.78f, kTeam, 16);
    b.ball({0, r * 1.25f, 0}, r, kWhite, 18);
}

void techMast(Builder& b) {
    b.loft({{-0.09f, -0.09f}, {0.09f, -0.09f}, {0.09f, 0.09f}, {-0.09f, 0.09f}}, {{-0.06f, -0.06f}, {0.06f, -0.06f}, {0.06f, 0.06f}, {-0.06f, 0.06f}}, 0, 0.16f, kArmoured, kArmoured);
    b.tube({0, 0.16f, 0}, {0, 1.12f, 0}, 0.045f, 0.03f, kArmoured, 8);
    for (float y : {0.34f, 0.56f, 0.78f}) b.tube({0, y, 0}, {0, y + 0.028f, 0}, 0.053f, 0.053f, kGlow, 12);
    // Four flat radar faces look in all directions.
    b.loft({{-0.08f, -0.08f}, {0.08f, -0.08f}, {0.08f, 0.08f}, {-0.08f, 0.08f}}, {{-0.055f, -0.055f}, {0.055f, -0.055f}, {0.055f, 0.055f}, {-0.055f, 0.055f}}, 0.98f, 1.2f, {92, 104, 116, Louver}, kSteelDark);
    b.tube({0, 1.2f, 0}, {0, 1.4f, 0}, 0.008f, 0.004f, kSteel, 6);
    b.ball({0, 1.41f, 0}, 0.018f, kGlow, 8);
}

// For small plots, where the larger pieces find no room.
void whip(Builder& b) {
    b.box({0, 0, 0}, {0.08f, 0.12f, 0.08f}, kShelter, 0.008f);
    b.tube({0, 0.12f, 0}, {0, 1.0f, 0}, 0.009f, 0.004f, kSteel, 6);
    for (float y : {0.5f, 0.65f, 0.8f}) b.beam({0, y, -0.07f}, {0, y, 0.07f}, 0.007f, kSteel);
    b.ball({0, 1.01f, 0}, 0.014f, kBeacon, 8);
}

void crates(Builder& b) {
    b.box({-0.045f, 0, 0}, {0.085f, 0.075f, 0.1f}, {104, 112, 76, Painted}, 0.006f);
    b.box({0.045f, 0, 0}, {0.085f, 0.075f, 0.1f}, {118, 124, 86, Painted}, 0.006f);
    b.box({0, 0.076f, 0}, {0.1f, 0.06f, 0.09f}, own(Paint{150, 160, 130}), 0.006f);
}

void sensor(Builder& b) {
    b.box({0, 0, 0}, {0.09f, 0.05f, 0.09f}, kConcrete, 0.006f);
    b.tube({0, 0.05f, 0}, {0, 0.42f, 0}, 0.022f, 0.016f, kArmoured, 8);
    b.ball({0, 0.48f, 0}, 0.07f, kWhite, 14);
    b.box({0.055f, 0.46f, 0}, {0.04f, 0.045f, 0.045f}, kSteelDark, 0.004f);
}

// One concrete element of a blast wall along x; the last level lights its top.
void rampart(Builder& b, float len, bool lit) {
    b.enter({0, 0, 0}, PI / 2);
    b.hull({{-0.045f, 0}, {0.045f, 0}, {0.02f, 0.06f}, {0.016f, 0.34f}, {-0.016f, 0.34f}, {-0.02f, 0.06f}}, len / 2 - 0.005f, kConcrete);
    b.leave();
    b.box({0, 0.24f, 0}, {len - 0.012f, 0.055f, 0.042f}, kTeam, 0);
    if (lit) b.box({0, 0.34f, 0}, {len - 0.02f, 0.02f, 0.026f}, kGlow, 0);
}

struct Piece { int kind; Vector3 at; float yaw, size; int from; };

// Everything a building will ever get, in the order it comes.
std::vector<Piece> plan(gc::BuildingType t) {
    using gc::BuildingType;
    static const std::array<Vector2, gc::kBuildingTypes> sizes{{{4, 4}, {2, 2}, {3, 2}, {4, 3}, {3, 3}, {2, 2}, {3, 3}, {3, 3}, {2, 2}, {2, 2}, {4, 3}, {6, 4}, {2, 2}, {4, 4}}};
    const auto [w, h] = sizes[static_cast<size_t>(t)];
    const ModelPlan& model = structurePlans()[static_cast<size_t>(t)];
    Builder whole;
    model.body(whole);
    Lie lie(w, h, whole);
    if (t == BuildingType::AirBase) lie.forbid({-3, -1.78f, 3, 1.12f});         // runway, taxiway and stands
    else if (t == BuildingType::Shipyard) { lie.forbid({0.2f, -1.45f, 2, 1.45f}); for (float s : {-1.0f, 1.0f}) lie.forbid({-2, s * 1.94f - 0.05f, 2, s * 1.94f + 0.05f}); }
    else if (t == BuildingType::Factory) lie.forbid({-1.45f, 0.4f, 0.75f, 1.5f});
    else lie.forbid({-w * 0.2f, h * 0.2f, w * 0.2f, h / 2});                      // the way out
    if (t == BuildingType::Hq) lie.forbid({0.35f, -1.45f, 1.55f, -0.25f});       // the helipad
    if (t == BuildingType::Power) for (float z : {-0.47f, 0.45f}) lie.forbid({-0.85f, z - 0.38f, -0.09f, z + 0.38f});  // the cooling towers are open at the top
    const float reach = t == BuildingType::Turret ? 1.02f : t == BuildingType::Sam ? 0.72f : t == BuildingType::Radar ? 0.62f : 0;  // of the part that turns: nothing tall below it
    const bool wide = w * h > 5, vast = w * h > 11;
    std::vector<Piece> out;
    enum { Lights, Power, Signals, Dish, Store, Coolers, Sun, Dome, Mast, Wall, Bags, Whip, Crates, Sensor };
    const float big = vast ? 1.4f : wide ? 1.2f : 1;
    const auto place = [&](int kind, int from, float a, float d, bool tall, float size = 1, bool ends = false) {
        Vector2 at;
        a *= size; d *= size;
        for (const bool turned : {false, true}) {
            const float x = turned ? d : a, z = turned ? a : d;
            if (!lie.ground(x, z, [&](float mx, float mz) {
                    if (tall && std::max(0.0f, std::fabs(mx) - x / 2) * std::max(0.0f, std::fabs(mx) - x / 2) + std::max(0.0f, std::fabs(mz) - z / 2) * std::max(0.0f, std::fabs(mz) - z / 2) < reach * reach) return -1e9f;
                    return std::fabs(mx) / w + (ends ? mz : -mz * 0.8f) / h;
                }, at)) continue;
            out.push_back({kind, {at.x, kGround, at.y}, turned ? PI / 2 : 0, size, from});
            lie.raise({at.x - x / 2, at.y - z / 2, at.x + x / 2, at.y + z / 2}, 0.6f);
            return true;
        }
        return false;
    };
    const auto crown = [&](int kind, int from, float a, float d, float size = 1) {
        Vector3 at;
        a *= size; d *= size;
        for (const bool turned : {false, true}) {
            const float x = turned ? d : a, z = turned ? a : d;
            if (reach > 0 || !lie.roof(x, z, at)) continue;
            out.push_back({kind, at, turned ? PI / 2 : 0, size, from});
            lie.raise({at.x - x / 2, at.z - z / 2, at.x + x / 2, at.z + z / 2}, at.y + 0.5f);
            return true;
        }
        return false;
    };
    // The larger form of a piece if there is room for it, otherwise the plain one.
    const auto fit = [&](int kind, int from, float a, float d, bool tall) { return (big > 1 && place(kind, from, a, d, tall, big)) || place(kind, from, a, d, tall); };
    const auto top = [&](int kind, int from, float a, float d) { return (big > 1 && crown(kind, from, a, d, big)) || crown(kind, from, a, d); };
    // The largest pieces choose first; the walls take what is left along the edge.
    if (!fit(Mast, 7, 0.22f, 0.22f, true)) top(Mast, 7, 0.22f, 0.22f);
    if (!top(Dome, 6, 0.34f, 0.34f) && !place(Dome, 6, 0.34f, 0.34f, true)) place(Sensor, 6, 0.12f, 0.12f, true);
    if (!fit(Store, 4, 0.64f, 0.24f, true) && !top(Coolers, 4, 0.44f, 0.22f)) place(Crates, 4, 0.2f, 0.12f, false);
    if (!fit(Signals, 3, 0.34f, 0.32f, true) && !top(Signals, 3, 0.34f, 0.32f)) place(Whip, 3, 0.1f, 0.1f, true);
    if (!fit(Power, 2, 0.36f, 0.22f, false)) top(Power, 2, 0.36f, 0.22f);
    top(Coolers, 4, 0.44f, 0.22f);
    top(Dish, 3, 0.36f, 0.36f);
    for (int i = 0; i < (vast ? 4 : wide ? 3 : 2); ++i) crown(Sun, 6, 0.44f, 0.4f);
    if (vast) { place(Store, 5, 0.64f, 0.24f, true); crown(Coolers, 5, 0.44f, 0.22f); }
    for (int i = 0; i < (vast ? 4 : wide ? 3 : 2); ++i) place(Lights, 2, 0.09f, 0.2f, true, wide ? 1.3f : 1, i % 2 == 0);
    if (t != BuildingType::Shipyard) {
        const float edge = 0.1f;
        const auto along = [&](bool side, float fixed, float len) {
            const int n = static_cast<int>((len - 0.16f) / 0.3f);
            for (int i = 0; i < n; ++i) {
                const float q = (static_cast<float>(i) + 0.5f - static_cast<float>(n) / 2) * 0.3f;
                const Vector2 m = side ? Vector2{fixed, q} : Vector2{q, fixed};
                Vector2 at;
                const float a = side ? 0.1f : 0.3f, d = side ? 0.3f : 0.1f;
                if (lie.ground(a, d, [&](float x, float z) { return std::fabs(x - m.x) + std::fabs(z - m.y) < 0.06f ? 1.0f : -1e9f; }, at)) out.push_back({Wall, {m.x, kGround, m.y}, side ? PI / 2 : 0, 0.3f, 5});
            }
        };
        along(false, -h / 2 + edge, w);
        along(true, w / 2 - edge, h);
        along(true, -w / 2 + edge, h);
    }
    for (int i = 0; i < (vast ? 3 : 2); ++i) place(Bags, 2, 0.46f, 0.09f, false, 1, true);
    return out;
}

const std::vector<Piece>& pieces(gc::BuildingType t) {
    static std::array<std::vector<Piece>, gc::kBuildingTypes> all;
    static std::array<std::once_flag, gc::kBuildingTypes> once;
    const size_t i = static_cast<size_t>(t);
    std::call_once(once[i], [&] { all[i] = plan(t); });
    return all[i];
}

}  // namespace

void extension(Builder& b, gc::BuildingType t, int level) {
    architecture::build(b, t, level);
    for (const Piece& p : pieces(t)) {
        if (p.from > level) continue;
        const size_t first = b.v.size();
        b.enter(p.at, p.yaw);
        switch (p.kind) {
        case 0: floodlight(b); break;
        case 1: generator(b); break;
        case 2: signalPost(b); break;
        case 3: b.dish({0, 0, 0}, 0.17f, 2.3f, 0.7f); break;
        case 4: store(b); break;
        case 5: coolers(b); break;
        case 6: sunPanels(b); break;
        case 7: radome(b, 0.16f); break;
        case 8: techMast(b); break;
        case 9: rampart(b, p.size, level >= gc::kWatchLevel); break;
        case 11: whip(b); break;
        case 12: crates(b); break;
        case 13: sensor(b); break;
        default: b.sandbags({-0.22f, 0, 0}, {0.22f, 0, 0}, 3); break;
        }
        b.leave();
        if (p.kind != 9) for (size_t i = first; i < b.v.size(); ++i) b.v[i].p = Vector3Add(p.at, Vector3Scale(Vector3Subtract(b.v[i].p, p.at), p.size));
    }
}
