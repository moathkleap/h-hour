#include "gc/Map.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace gc {
namespace {
template <class T>
T take(std::string_view& in) {
    T v{};
    std::memcpy(&v, in.data(), sizeof v);
    in.remove_prefix(sizeof v);
    return v;
}
}  // namespace

std::string Map::load(std::string_view in, std::string_view sitesCsv, std::string_view oilCsv) {
    constexpr size_t kHeader = 4 + 4 * 4 + 2 * 4 + 4 * 8;
    if (in.size() < kHeader || in.substr(0, 4) != "GCMP") return "not a gcmap file";
    in.remove_prefix(4);
    if (take<uint32_t>(in) != 1) return "unsupported gcmap version";
    w = static_cast<int>(take<uint32_t>(in));
    h = static_cast<int>(take<uint32_t>(in));
    verts = static_cast<int>(take<uint32_t>(in));
    cellMetres = take<float>(in);
    exaggeration = take<float>(in);
    lon0 = take<double>(in); lon1 = take<double>(in);
    latTop = take<double>(in); latBottom = take<double>(in);
    if (w < 8 || h < 8 || w > 4096 || h > 4096 || verts < 1 || verts > 8 || !(cellMetres > 0)) return "bad gcmap header";
    const size_t nv = static_cast<size_t>(w * verts + 1) * static_cast<size_t>(h * verts + 1);
    const size_t nc = static_cast<size_t>(w) * static_cast<size_t>(h);
    if (in.size() != nv * 2 + nc) return "gcmap has the wrong size";
    metres.resize(nv);
    std::memcpy(metres.data(), in.data(), nv * 2);
    cells.assign(in.begin() + static_cast<std::ptrdiff_t>(nv * 2), in.end());
    for (uint8_t c : cells)
        if ((c & 0x0F) > static_cast<uint8_t>(Terrain::Protected)) return "unknown terrain class";

    const Csv csv(sitesCsv);
    const char* cols[] = {"id", "name_en", "name_ar", "x", "y", "tier", "port", "airport", "protected"};
    int c[9];
    for (int i = 0; i < 9; ++i)
        if ((c[i] = csv.column(cols[i])) < 0) return std::string("sites.csv: missing column ") + cols[i];
    sites.clear();
    for (const auto& r : csv.rows) {
        if (r.size() != csv.header.size()) return "sites.csv: short row";
        Site s;
        s.id = r[c[0]]; s.nameEn = r[c[1]]; s.nameAr = r[c[2]];
        s.pos = {std::strtof(r[c[3]].c_str(), nullptr), std::strtof(r[c[4]].c_str(), nullptr)};
        s.tier = std::atoi(r[c[5]].c_str());
        s.port = r[c[6]] == "1"; s.airport = r[c[7]] == "1"; s.isProtected = r[c[8]] == "1";
        if (!inside(s.pos)) return "sites.csv: " + s.id + " is off the map";
        sites.push_back(std::move(s));
    }
    const Csv oil(oilCsv);
    const char* oilCols[] = {"field", "name_en", "name_ar", "kind", "x", "y", "yield"};
    int o[7];
    for (int i = 0; i < 7; ++i)
        if ((o[i] = oil.column(oilCols[i])) < 0) return std::string("oil.csv: missing column ") + oilCols[i];
    fields.clear();
    wells.clear();
    for (const auto& r : oil.rows) {
        if (r.size() != oil.header.size()) return "oil.csv: short row";
        if (fields.empty() || fields.back().id != r[o[0]]) {
            if (field(r[o[0]])) return "oil.csv: the wells of " + r[o[0]] + " are not listed together";
            fields.push_back({r[o[0]], r[o[1]], r[o[2]], r[o[3]] == "gas", {}, 0});
        }
        Well k{static_cast<int>(fields.size()) - 1, std::atoi(r[o[4]].c_str()), std::atoi(r[o[5]].c_str()), std::strtof(r[o[6]].c_str(), nullptr)};
        if (!inside(k.cx - 1, k.cy - 1) || !inside(k.cx + 2, k.cy + 2) || !(k.yield > 0 && k.yield < 10)) return "oil.csv: bad well on " + r[o[0]];
        OilField& f = fields.back();
        f.pos = (f.pos * static_cast<float>(f.wells) + k.pos()) * (1 / static_cast<float>(f.wells + 1));
        ++f.wells;
        wells.push_back(k);
    }
    buildMovement();
    for (Site& s : sites) s.sea = s.isProtected ? 0 : seaAt(static_cast<int>(s.pos.x) - 2, static_cast<int>(s.pos.y) - 2, 5, 5);
    shareOut();
    return {};
}

// Three districts with the same amount of usable land each, so that a city between the sea and the mountains has all three.
void Map::shareOut() {
    for (Site& s : sites) {
        std::vector<float> way;
        const int reach = static_cast<int>(s.zone()) + 1;
        for (int y = static_cast<int>(s.pos.y) - reach; y <= static_cast<int>(s.pos.y) + reach; ++y)
            for (int x = static_cast<int>(s.pos.x) - reach; x <= static_cast<int>(s.pos.x) + reach; ++x) {
                bool room = true;  // for something to stand on, not just a strip beside a road
                for (int j = y - 1; j <= y + 1; ++j) for (int i = x - 1; i <= x + 1; ++i) room = room && inside(i, j) && firm(terrain(index(i, j))) && !road(index(i, j));
                if (!room) continue;
                const Vec2 d = centre(index(x, y)) - s.pos;
                if (length(d) >= s.radius() && length(d) <= s.zone()) way.push_back(std::atan2(d.y, d.x));
            }
        std::sort(way.begin(), way.end());
        if (way.size() < 3) continue;
        // The first one begins behind the widest gap, which is usually the sea: no district lies on both sides of it.
        size_t from = 0;
        float widest = way.front() + 2 * kPi - way.back();
        for (size_t i = 1; i < way.size(); ++i) if (way[i] - way[i - 1] > widest) { widest = way[i] - way[i - 1]; from = i; }
        for (size_t k = 0; k < 3; ++k) s.cuts[k] = way[(from + way.size() * k / 3) % way.size()];
    }
}

int Map::zoneAt(Vec2 p) const {
    int best = -1;
    float near = 1e9f;
    for (size_t i = 0; i < sites.size(); ++i)
        if (const float d = distance(sites[i].pos, p); !sites[i].isProtected && d <= sites[i].zone() && d < near) { near = d; best = static_cast<int>(i); }
    return best;
}

District Map::district(Vec2 p) const {
    const int i = zoneAt(p);
    if (i < 0) return District::None;
    const Site& s = sites[static_cast<size_t>(i)];
    const float way = std::atan2(p.y - s.pos.y, p.x - s.pos.x);
    const auto past = [&](float cut) { const float d = way - cut; return d < 0 ? d + 2 * kPi : d; };
    size_t best = 0;
    for (size_t k = 1; k < 3; ++k) if (past(s.cuts[k]) < past(s.cuts[best])) best = k;
    return static_cast<District>(best);
}

int Map::seaAt(int cx, int cy, int ww, int hh) const {
    constexpr int kSea = 400;  // cells; anything smaller is a pond or a lagoon without a way out
    for (int y = cy - 1; y <= cy + hh; ++y)
        for (int x = cx - 1; x <= cx + ww; ++x)
            if (inside(x, y))
                if (const int r = region(MoveClass::Ship, index(x, y)); r && seaSize_[static_cast<size_t>(r)] >= kSea) return r;
    return 0;
}

float Map::seaward(int cx, int cy, int ww, int hh) const {
    // Water counts for the side it lies on, up to two cells beyond the building.
    const Vec2 c{static_cast<float>(cx) + static_cast<float>(ww) * 0.5f, static_cast<float>(cy) + static_cast<float>(hh) * 0.5f};
    Vec2 pull{};
    for (int y = cy - 2; y < cy + hh + 2; ++y)
        for (int x = cx - 2; x < cx + ww + 2; ++x)
            if (inside(x, y) && terrain(index(x, y)) == Terrain::Sea) pull = pull + (Vec2{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f} - c);
    if (std::abs(pull.x) >= std::abs(pull.y)) return pull.x >= 0 ? 0 : kPi;
    return pull.y >= 0 ? kPi / 2 : -kPi / 2;
}

const OilField* Map::field(std::string_view id) const {
    for (const OilField& f : fields)
        if (f.id == id) return &f;
    return nullptr;
}

int Map::wellAt(int cx, int cy) const {
    for (size_t i = 0; i < wells.size(); ++i)
        if (wells[i].cx == cx && wells[i].cy == cy) return static_cast<int>(i);
    return -1;
}

void Map::buildMovement() {
    //                              sea plain sand rough mountain outside protected
    constexpr uint8_t kCost[5][7] = {{0, 10, 13, 14, 26, 0, 0},   // foot
                                     {0, 10, 18, 22, 0, 0, 0},    // wheeled
                                     {0, 10, 13, 16, 0, 0, 0},    // tracked
                                     {10, 10, 10, 10, 10, 0, 0},  // air: anywhere inside the borders but over protected cities
                                     {10, 0, 0, 0, 0, 0, 0}};     // ship
    constexpr uint8_t kShallow = 16;  // next to the shore a ship goes slowly
    constexpr uint8_t kRoadCost[5] = {9, 6, 7, 10, 0};
    for (int m = 0; m < static_cast<int>(MoveClass::Count); ++m) {
        auto& cost = moveCost_[m];
        cost.resize(cells.size());
        for (size_t i = 0; i < cells.size(); ++i) {
            const auto t = cells[i] & 0x0F;
            const bool usable = t != 0 && t != static_cast<int>(Terrain::Outside) && t != static_cast<int>(Terrain::Protected);
            cost[i] = (cells[i] & kRoad) && usable ? kRoadCost[m] : kCost[m][t];
        }
        if (static_cast<MoveClass>(m) == MoveClass::Ship)
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    if (!cost[static_cast<size_t>(index(x, y))]) continue;
                    for (int j = std::max(0, y - 1); j <= std::min(h - 1, y + 1); ++j)
                        for (int i = std::max(0, x - 1); i <= std::min(w - 1, x + 1); ++i)
                            if (terrain(index(i, j)) != Terrain::Sea) cost[static_cast<size_t>(index(x, y))] = kShallow;
                }
        auto& reg = region_[m];
        reg.assign(cells.size(), 0);
        int next = 0;
        std::vector<int> stack;
        for (int s = 0; s < static_cast<int>(cells.size()); ++s) {
            if (!cost[s] || reg[s]) continue;
            reg[s] = ++next;
            int size = 0;
            stack.push_back(s);
            while (!stack.empty()) {
                const int i = stack.back();
                stack.pop_back();
                ++size;
                const int x = i % w, y = i / w;
                const int n[4] = {x > 0 ? i - 1 : -1, x < w - 1 ? i + 1 : -1, y > 0 ? i - w : -1, y < h - 1 ? i + w : -1};
                for (int j : n)
                    if (j >= 0 && cost[j] && !reg[j]) { reg[j] = next; stack.push_back(j); }
            }
            if (static_cast<MoveClass>(m) == MoveClass::Ship) { seaSize_.resize(static_cast<size_t>(next) + 1); seaSize_[static_cast<size_t>(next)] = size; }
        }
    }
}

float Map::height(Vec2 p) const {
    const int vw = w * verts + 1;
    const float fx = std::clamp(p.x, 0.0f, static_cast<float>(w) - 0.001f) * static_cast<float>(verts);
    const float fy = std::clamp(p.y, 0.0f, static_cast<float>(h) - 0.001f) * static_cast<float>(verts);
    const int x = static_cast<int>(fx), y = static_cast<int>(fy);
    const float tx = fx - static_cast<float>(x), ty = fy - static_cast<float>(y);
    const int16_t* m = &metres[static_cast<size_t>(y * vw + x)];
    const float top = static_cast<float>(m[0]) * (1 - tx) + static_cast<float>(m[1]) * tx;
    const float bottom = static_cast<float>(m[vw]) * (1 - tx) + static_cast<float>(m[vw + 1]) * tx;
    return (top * (1 - ty) + bottom * ty) * exaggeration / cellMetres;
}

bool Map::lineOfSight(Vec2 a, float eyeA, Vec2 b, float eyeB) const {
    const float ha = surface(a) + eyeA, hb = surface(b) + eyeB;
    const float d = distance(a, b);
    const int steps = static_cast<int>(d / 0.6f);
    for (int i = 1; i < steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        if (surface(a + (b - a) * t) > ha + (hb - ha) * t) return false;
    }
    return true;
}

const Site* Map::site(std::string_view id) const {
    for (const Site& s : sites)
        if (s.id == id) return &s;
    return nullptr;
}

}  // namespace gc
