#include "gc/Data.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>

namespace gc {
namespace {

constexpr const char* kArmorNames[] = {"infantry", "light", "heavy", "building", "helicopter", "jet", "ship", "submarine"};
constexpr const char* kWarheadNames[] = {"bullet", "autocannon", "cannon", "missile", "shell", "antiair", "bomb", "torpedo", "seamissile"};
constexpr const char* kMoveNames[] = {"foot", "wheeled", "tracked", "air", "ship"};
constexpr const char* kUnitNames[] = {"rifle", "antitank", "recon", "ifv", "mbt", "artillery", "tanker", "antiair", "helicopter", "fighter", "bomber",
                                      "patrolboat", "frigate", "destroyer", "submarine", "landingship", "extractor",
                                      "scout", "lighttank", "heavytank", "rockets", "drone", "ucav", "sentinel", "walker", "lance", "lift", "watch", "scoutdrone", "seadrone"};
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

void GameData::grow() {
    for (int i = 0; i < kUnitTypes; ++i)
        for (int l = 1; l <= kLevels; ++l) {
            UnitDef d = units[static_cast<size_t>(i)];
            const LevelDef &from = levels[static_cast<size_t>(d.tech)], &to = levels[static_cast<size_t>(std::max(l, d.tech))];
            const auto money = [](Money m, float f, Money unit) { return static_cast<Money>(std::llround(static_cast<double>(m) * static_cast<double>(f) / static_cast<double>(unit))) * unit; };
            d.cost = money(d.cost, to.unitCost / from.unitCost, 5 * kCredit);
            d.upkeep = money(d.upkeep, to.unitUpkeep / from.unitUpkeep, 1);
            d.hp *= to.unitHp / from.unitHp;
            d.weapon.damage *= to.unitDamage / from.unitDamage;
            d.cargo = money(d.cargo, to.unitCost / from.unitCost, 10 * kCredit);  // the larger tank is what a better tanker is paid for
            d.pump = money(d.pump, to.unitDamage / from.unitDamage, 1);
            if (l >= kOpticsLevel) { d.weapon.range *= 1.12f; d.sight *= 1.15f; }
            unitAt_[static_cast<size_t>(i)][static_cast<size_t>(l)] = d;
        }
    for (int i = 0; i < kBuildingTypes; ++i)
        for (int l = 1; l <= kLevels; ++l) {
            BuildingDef d = buildings[static_cast<size_t>(i)];
            const int at = std::max(l, d.level), n = at - d.level;
            const float more = static_cast<float>(n);
            const auto grown = [&](Money m) { return static_cast<Money>(std::llround(static_cast<double>(m) * static_cast<double>(d.work))); };
            d.work = 1 + d.growth * more;
            d.speed = levels[static_cast<size_t>(at)].speed / levels[static_cast<size_t>(d.level)].speed;
            d.lines = 1 + (at >= kLineLevel) + (at >= kLevels);
            d.hp *= levels[static_cast<size_t>(at)].buildingHp / levels[static_cast<size_t>(d.level)].buildingHp;
            for (int k = d.level + 1; k <= at; ++k) d.cost += upgradeCost(static_cast<BuildingType>(i), k);  // all that was put into it
            d.power = static_cast<int>(std::lround(static_cast<float>(d.power) * (d.power > 0 ? d.work : 1 + 0.15f * more)));
            d.income = grown(d.income); d.pump = grown(d.pump); d.store = grown(d.store);
            d.sight *= i == static_cast<int>(BuildingType::Radar) ? d.work : 1 + 0.03f * more;
            d.sonar *= d.work;
            d.weapon.damage *= d.work;
            d.weapon.range *= 1 + 0.035f * more;
            buildingAt_[static_cast<size_t>(i)][static_cast<size_t>(l)] = d;
        }
}

std::string GameData::load(std::string_view unitsCsv, std::string_view buildingsCsv, std::string_view damageCsv, std::string_view levelsCsv) {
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
        if (d.tech < 1 || d.tech > kLevels) { r.fail("tech", "out of range"); d.tech = 1; }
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
        if (d.flies() && (d.fuel <= 0 || d.turnRate <= 0 || (i == static_cast<int>(UnitType::ScoutDrone) ? d.ammo != 0 || d.weapon.armed() : d.ammo < 1 || !d.weapon.armed()))) r.fail("ammo", "invalid aircraft fuel, turn rate or armament");
        if (d.floats() != (d.armor == Armor::Ship || d.armor == Armor::Submarine)) r.fail("armor", "ship and submarine are for vessels, and only for them");
        if (d.hold < 0 || d.hold > 16 || (d.hold > 0 && !(d.hovers() || (d.floats() && !d.weapon.armed())))) r.fail("hold", "only a hovering aircraft or unarmed ship carries troops, 16 at most");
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
        d.level = static_cast<int>(r.num("level")); d.growth = r.num("growth"); d.upgrade = r.money("upgrade");
        if (d.level < 1 || d.level > kLevels) { r.fail("level", "out of range"); d.level = 1; }
        if (d.growth < 0 || d.growth > 2 || d.upgrade <= 0) r.fail("growth", "growth is 0 to 2, and upgrade a price");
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
    const Csv g(levelsCsv);
    unsigned seenLevels = 0;
    for (const auto& cells : g.rows) {
        const Row r{g, cells, error};
        const float n = r.num("level");
        if (!(n >= 1 && n <= kLevels)) { r.fail("level", "out of range"); break; }
        seenLevels |= 1u << static_cast<int>(n);
        LevelDef& d = levels[static_cast<size_t>(n)];
        d.research = r.money("research_cost"); d.researchTime = r.num("research_time");
        d.upgrade = r.num("upgrade_cost"); d.upgradeTime = r.num("upgrade_time");
        d.unitCost = r.num("unit_cost"); d.unitUpkeep = r.num("unit_upkeep"); d.unitHp = r.num("unit_hp"); d.unitDamage = r.num("unit_damage");
        d.buildingHp = r.num("building_hp"); d.speed = r.num("speed");
        for (float f : {d.unitCost, d.unitUpkeep, d.unitHp, d.unitDamage, d.buildingHp, d.speed}) if (!(f >= 1 && f <= 10)) r.fail("unit_cost", "factors are 1 to 10");
        if (n > 1 && (d.research <= 0 || d.researchTime <= 0 || d.upgrade <= 0 || d.upgradeTime <= 0)) r.fail("research_cost", "every level after the first has its price and takes its time");
    }
    if (error.empty() && seenLevels != (1u << (kLevels + 1)) - 2) error = "levels.csv: a level is missing";
    for (const UnitDef& d : units)
        if (error.empty() && buildings[static_cast<size_t>(d.producer)].level > d.tech) error = "units.csv: " + d.id + " begins below the level of its producer";
    for (const UnitDef& d : units)
        if (error.empty() && d.flies() && buildings[static_cast<int>(d.producer)].pads == 0) error = "units.csv: " + d.id + " is an aircraft, but its producer has no parking places";
    for (const UnitDef& d : units)
        if (error.empty() && d.floats() != buildings[static_cast<int>(d.producer)].coast) error = "units.csv: " + d.id + ": ships are built on the shore, and nothing else is";
    if (error.empty() && seenUnits != (1u << kUnitTypes) - 1) error = "units.csv: a unit is missing";
    if (error.empty() && seenBuildings != (1u << kBuildingTypes) - 1) error = "buildings.csv: a building is missing";
    if (error.empty() && seenWarheads != (1u << static_cast<int>(Warhead::Count)) - 1) error = "damage.csv: a warhead is missing";
    if (error.empty()) grow();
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
