// The battle map: real elevation, terrain classes, roads and capturable cities.
#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include "gc/Data.h"

namespace gc {

enum class Terrain : uint8_t { Sea, Plain, Sand, Rough, Mountain, Outside, Protected };

struct Site {
    std::string id, nameEn, nameAr;
    Vec2 pos;
    int tier = 3;            // 1 = largest city
    bool port = false, airport = false;
    bool isProtected = false;  // no combat, no building, not capturable
    int sea = 0;             // region number of the sea it lies on, 0 for a city inland
    float radius() const { return tier == 1 ? 4.6f : tier == 2 ? 3.4f : 2.5f; }  // of the built-up area
    // A player's first city is their seat of government and pays like the largest ones. Its port and airport may stand still.
    Money income(bool seat, bool services = true) const { return ((tier == 1 || seat ? 6 : tier == 2 ? 4 : 2) + (services && port ? 2 : 0) + (services && airport ? 1 : 0)) * kCredit; }
    static constexpr float kZone = 10;   // the land for building goes this far beyond the built-up area
    float zone() const { return radius() + kZone + (id == "jizan" ? 7.0f : 0.0f); }
    std::array<float, 3> cuts{};         // directions from the city, rising, where a new district of that land begins
};

// Every city has land for building around it, shared out among three districts.
enum class District : uint8_t { Industrial, Military, Logistics, None };

// A place where a pumping station can stand: two by two cells, on a real field.
struct Well {
    int field = 0, cx = 0, cy = 0;  // top-left cell
    float yield = 1;
    Vec2 pos() const { return {static_cast<float>(cx) + 1, static_cast<float>(cy) + 1}; }
};
struct OilField { std::string id, nameEn, nameAr; bool gas = false; Vec2 pos; int wells = 0; };  // pos: middle of its wells

class Map {
public:
    int w = 0, h = 0, verts = 2;
    float cellMetres = 0, exaggeration = 1;
    double lon0 = 0, lon1 = 0, latTop = 0, latBottom = 0;
    std::vector<int16_t> metres;  // (w*verts+1) * (h*verts+1)
    std::vector<uint8_t> cells;   // Terrain in the low bits, kRoad flag
    std::vector<Site> sites;
    std::vector<OilField> fields;
    std::vector<Well> wells;
    static constexpr uint8_t kRoad = 0x80;

    std::string load(std::string_view gcmap, std::string_view sitesCsv, std::string_view oilCsv);

    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    bool inside(Vec2 p) const { return p.x >= 0 && p.y >= 0 && p.x < static_cast<float>(w) && p.y < static_cast<float>(h); }
    int index(int x, int y) const { return y * w + x; }
    int index(Vec2 p) const { return index(static_cast<int>(p.x), static_cast<int>(p.y)); }
    Vec2 centre(int cell) const { return {static_cast<float>(cell % w) + 0.5f, static_cast<float>(cell / w) + 0.5f}; }

    Terrain terrain(int cell) const { return static_cast<Terrain>(cells[cell] & 0x0F); }
    bool road(int cell) const { return (cells[cell] & kRoad) != 0; }
    // 10 is normal ground, lower is faster, 0 cannot be entered.
    uint8_t moveCost(MoveClass c, int cell) const { return moveCost_[static_cast<int>(c)][cell]; }
    // Cells with the same region number are connected for that class, ignoring buildings.
    int region(MoveClass c, int cell) const { return region_[static_cast<int>(c)][cell]; }

    float height(Vec2 p) const;  // in cells, exaggeration included; negative on the sea bed
    float surface(Vec2 p) const { const float z = height(p); return z > 0 ? z : 0; }  // what one stands or floats on
    // Region number of the sea next to or inside these cells, 0 if there is none. Ponds do not count.
    int seaAt(int cx, int cy, int w, int h) const;
    // Which way the water lies from a building on the shore: a multiple of a quarter turn.
    float seaward(int cx, int cy, int w, int h) const;
    bool lineOfSight(Vec2 a, float eyeA, Vec2 b, float eyeB) const;
    const Site* site(std::string_view id) const;
    const OilField* field(std::string_view id) const;
    int wellAt(int cx, int cy) const;  // index of the well with this top-left cell, or -1
    int zoneAt(Vec2 p) const;          // the city around which this land lies (the nearest one), or -1
    District district(Vec2 p) const;
    // Rock and slopes can be levelled for a building; water, foreign land and holy places cannot.
    static bool firm(Terrain t) { return t == Terrain::Plain || t == Terrain::Sand || t == Terrain::Rough || t == Terrain::Mountain; }

private:
    std::array<std::vector<uint8_t>, static_cast<int>(MoveClass::Count)> moveCost_;
    std::array<std::vector<int>, static_cast<int>(MoveClass::Count)> region_;
    std::vector<int> seaSize_;  // cells in each sea region
    void buildMovement();
    void shareOut();
};

}  // namespace gc
