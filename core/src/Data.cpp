#include "gc/Data.h"
#include <cstdio>
#include <cstdlib>

namespace gc {
namespace {

constexpr const char* kArmorNames[] = {"infantry", "light", "heavy", "building", "helicopter", "jet", "ship", "submarine"};
constexpr const char* kWarheadNames[] = {"bullet", "autocannon", "cannon", "missile", "shell", "antiair", "bomb", "torpedo", "seamissile"};
constexpr const char* kMoveNames[] = {"foot", "wheeled", "tracked", "air", "ship"};
constexpr const char* kUnitNames[] = {"rifle", "antitank", "recon", "ifv", "mbt", "artillery", "tanker", "antiair", "helicopter", "fighter", "bomber",
                                      "patrolboat", "frigate", "destroyer", "submarine", "landingship", "extractor"};
constexpr const char* kBuildingNames[] = {"hq", "power", "barracks", "factory", "logistics",
                                          "radar", "research", "repair", "turret", "oilpump", "refinery", "airbase", "sam", "shipyard"};

template <size_t N>
int indexOf(const char* const (&names)[N], const std::string& s) {
    for (size_t i = 0; i < N; ++i)
        if (s == names[i]) return static_cast<int>(i);
    return -1;
}

// Typed access to one CSV row; remembers the first problem instead of throwing.
struct Row {
    const Csv& csv;
    const std::vector<std::string>& cells;
    std::string& error;

    std::string text(const char* col) const {
        const int c = csv.column(col);
        if (c < 0 || c >= static_cast<int>(cells.size())) {
            fail(col, "missing column");
            return {};
        }
        return cells[c];
    }
    float num(const char* col) const {
        const std::string s = text(col);
        char* end = nullptr;
        const float v = std::strtof(s.c_str(), &end);
        if (s.empty() || *end != '\0' || !std::isfinite(v)) fail(col, "not a number");
        return v;
    }
    Money money(const char* col) const { return std::llround(num(col) * kCredit); }
    template <class E, size_t N>
    E name(const char* col, const char* const (&names)[N]) const {
        const int i = indexOf(names, text(col));
        if (i < 0) fail(col, "unknown value");
        return static_cast<E>(i < 0 ? 0 : i);
    }
    void fail(const char* col, const char* why) const {
        if (error.empty()) error = (cells.empty() ? "?" : cells[0]) + "." + col + ": " + why;
    }
};

Weapon readWeapon(const Row& r) {
    Weapon w;
    w.damage = r.num("damage");
    if (!w.armed()) return w;
    w.range = r.num("range");
    w.minRange = r.num("min_range");
    w.reload = r.num("reload");
    w.splash = r.num("splash");
    w.projectileSpeed = r.num("proj_speed");
    w.warhead = r.name<Warhead>("warhead", kWarheadNames);
    if (w.reload <= 0) r.fail("reload", "must be positive");
    return w;
}

}  // namespace

Csv::Csv(std::string_view text) {
    if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
    while (!text.empty()) {
        const size_t eol = text.find('\n');
        std::string_view line = text.substr(0, eol);
        text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.empty()) continue;
        std::vector<std::string> cells;
        for (;;) {
            const size_t comma = line.find(',');
            cells.emplace_back(line.substr(0, comma));
            if (comma == std::string_view::npos) break;
            line.remove_prefix(comma + 1);
        }
        if (header.empty()) header = std::move(cells);
        else rows.push_back(std::move(cells));
    }
}

int Csv::column(std::string_view name) const {
    for (size_t i = 0; i < header.size(); ++i)
        if (header[i] == name) return static_cast<int>(i);
    return -1;
}

std::string GameData::load(std::string_view unitsCsv, std::string_view buildingsCsv, std::string_view damageCsv) {
    std::string error;
    unsigned seenUnits = 0, seenBuildings = 0, seenWarheads = 0;

    const Csv u(unitsCsv);
    for (const auto& cells : u.rows) {
        const Row r{u, cells, error};
        const int i = indexOf(kUnitNames, r.text("id"));
        if (i < 0) { r.fail("id", "unknown unit"); break; }
        seenUnits |= 1u << i;
        UnitDef& d = units[i];
        d.id = r.text("id"); d.nameEn = r.text("name_en"); d.nameAr = r.text("name_ar");
        d.tech = static_cast<int>(r.num("tech"));
        d.cost = r.money("cost"); d.upkeep = r.money("upkeep"); d.cargo = r.money("cargo"); d.pump = r.money("pump");
        d.buildTime = r.num("build_time"); d.hp = r.num("hp");
        d.speed = r.num("speed"); d.turnRate = r.num("turn_rate"); d.radius = r.num("radius");
        d.sight = r.num("sight"); d.turret = r.num("turret") != 0; d.turretRate = r.num("turret_rate");
        d.armor = r.name<Armor>("armor", kArmorNames);
        d.move = r.name<MoveClass>("move", kMoveNames);
        d.producer = r.name<BuildingType>("producer", kBuildingNames);
        d.ammo = static_cast<int>(r.num("ammo")); d.fuel = r.num("fuel");
        d.sonar = r.num("sonar"); d.hold = static_cast<int>(r.num("hold"));
        d.weapon = readWeapon(r);
        if (d.flies() != (d.armor == Armor::Helicopter || d.armor == Armor::Jet)) r.fail("armor", "helicopter and jet are for aircraft, and only for them");
        if (d.flies() && (d.ammo < 1 || d.fuel <= 0 || d.turnRate <= 0 || !d.weapon.armed())) r.fail("ammo", "an aircraft needs a weapon, ammunition and fuel");
        if (d.floats() != (d.armor == Armor::Ship || d.armor == Armor::Submarine)) r.fail("armor", "ship and submarine are for vessels, and only for them");
        if (d.hold < 0 || d.hold > 16 || (d.hold > 0 && (!d.floats() || d.weapon.armed()))) r.fail("hold", "only an unarmed ship carries troops, 16 at most");
        if (d.sonar < 0 || d.sonar > 30) r.fail("sonar", "out of range");
        if (d.pump < 0 || (d.pump > 0 && (d.cargo <= 0 || !d.walks() || d.weapon.armed()))) r.fail("pump", "only an unarmed land vehicle with a tank of its own draws oil");
        if (d.cost <= 0 || d.buildTime <= 0 || d.hp <= 0 || d.speed <= 0) r.fail("cost", "cost, time, hp and speed must be positive");
    }
    const Csv b(buildingsCsv);
    for (const auto& cells : b.rows) {
        const Row r{b, cells, error};
        const int i = indexOf(kBuildingNames, r.text("id"));
        if (i < 0) { r.fail("id", "unknown building"); break; }
        seenBuildings |= 1u << i;
        BuildingDef& d = buildings[i];
        d.id = r.text("id"); d.nameEn = r.text("name_en"); d.nameAr = r.text("name_ar");
        d.w = static_cast<int>(r.num("w")); d.h = static_cast<int>(r.num("h"));
        d.buildable = r.num("buildable") != 0;
        d.cost = r.money("cost"); d.income = r.money("income");
        d.pump = r.money("pump"); d.store = r.money("store");
        d.buildTime = r.num("build_time"); d.hp = r.num("hp");
        d.power = static_cast<int>(r.num("power")); d.sight = r.num("sight");
        d.turretRate = r.num("turret_rate"); d.pads = static_cast<int>(r.num("pads"));
        d.coast = r.num("coast") != 0; d.sonar = r.num("sonar");
        d.hasRequirement = !r.text("requires").empty();
        if (d.hasRequirement) d.requirement = r.name<BuildingType>("requires", kBuildingNames);
        d.weapon = readWeapon(r);
        if (d.pads < 0 || d.pads > 8 || (d.pads > 0 && (d.w < 6 || d.h < 4))) r.fail("pads", "an air base has up to 8 places and needs 6 by 4 cells");
        if (d.w < 1 || d.h < 1 || d.hp <= 0) r.fail("w", "size and hp must be positive");
        if (d.coast && (d.w != d.h || d.w < 3)) r.fail("coast", "a building on the shore can face any side, so it is square and at least 3 by 3");
        if (d.buildable && (d.cost <= 0 || d.buildTime <= 0)) r.fail("cost", "cost and time must be positive");
    }
    const Csv m(damageCsv);
    for (const auto& cells : m.rows) {
        const Row r{m, cells, error};
        const int i = indexOf(kWarheadNames, r.text("warhead"));
        if (i < 0) { r.fail("warhead", "unknown warhead"); break; }
        seenWarheads |= 1u << i;
        for (int a = 0; a < static_cast<int>(Armor::Count); ++a) damage[i][a] = r.num(kArmorNames[a]);
    }
    for (const UnitDef& d : units)
        if (error.empty() && d.flies() && buildings[static_cast<int>(d.producer)].pads == 0) error = "units.csv: " + d.id + " is an aircraft, but its producer has no parking places";
    for (const UnitDef& d : units)
        if (error.empty() && d.floats() != buildings[static_cast<int>(d.producer)].coast) error = "units.csv: " + d.id + ": ships are built on the shore, and nothing else is";
    if (error.empty() && seenUnits != (1u << kUnitTypes) - 1) error = "units.csv: a unit is missing";
    if (error.empty() && seenBuildings != (1u << kBuildingTypes) - 1) error = "buildings.csv: a building is missing";
    if (error.empty() && seenWarheads != (1u << static_cast<int>(Warhead::Count)) - 1) error = "damage.csv: a warhead is missing";
    return error;
}

std::string readFile(const std::string& path, bool& ok) {
    std::string out;
    std::FILE* f = std::fopen(path.c_str(), "rb");
    ok = f != nullptr;
    if (!f) return out;
    char buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) out.append(buf, n);
    std::fclose(f);
    return out;
}

}  // namespace gc
