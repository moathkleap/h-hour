// Game rules loaded from data/rules/*.csv. Balance changes never need a rebuild.
#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include "gc/Types.h"

namespace gc {

enum class UnitType : uint8_t { Rifle, AntiTank, Recon, Ifv, Mbt, Artillery, Tanker, AntiAir, Helicopter, Fighter, Bomber, PatrolBoat, Frigate, Destroyer, Submarine, LandingShip, Extractor, Count };  // new ones go to the end: saved battles store the number
enum class BuildingType : uint8_t { Hq, Power, Barracks, Factory, Logistics, Radar, Research, Repair, Turret, OilPump, Refinery, AirBase, Sam, Shipyard, Count };
enum class Armor : uint8_t { Infantry, Light, Heavy, Building, Helicopter, Jet, Ship, Submarine, Count };  // Helicopter and Jet only while in the air
enum class Warhead : uint8_t { Bullet, Autocannon, Cannon, Missile, Shell, AntiAir, Bomb, Torpedo, SeaMissile, Count };
enum class MoveClass : uint8_t { Foot, Wheeled, Tracked, Air, Ship, Count };

constexpr int kUnitTypes = static_cast<int>(UnitType::Count);
constexpr int kBuildingTypes = static_cast<int>(BuildingType::Count);

struct Weapon {
    float range = 0, minRange = 0, damage = 0, reload = 1, splash = 0, projectileSpeed = 0;
    Warhead warhead = Warhead::Bullet;
    bool armed() const { return damage > 0; }
};

struct UnitDef {
    std::string id, nameEn, nameAr;
    int tech = 1;
    Money cost = 0;
    float buildTime = 0, hp = 1, speed = 1, turnRate = 1, radius = 0.5f, sight = 8, turretRate = 0;
    Money upkeep = 0;  // per second
    Armor armor = Armor::Infantry;
    MoveClass move = MoveClass::Foot;
    bool turret = false;
    Weapon weapon;
    Money cargo = 0;   // value of a full load, for units that carry oil
    Money pump = 0;    // oil a machine draws by itself per second, on a well of yield 1
    int ammo = 0;      // shots an aircraft carries on one sortie
    float fuel = 0;    // seconds it can stay in the air
    float sonar = 0;   // finds submarines this far away
    int hold = 0;      // room for troops on board, see berth()
    BuildingType producer = BuildingType::Barracks;
    bool flies() const { return move == MoveClass::Air; }
    bool hovers() const { return armor == Armor::Helicopter; }
    bool floats() const { return move == MoveClass::Ship; }
    bool dives() const { return armor == Armor::Submarine; }
    bool walks() const { return !flies() && !floats(); }  // moves on land
    int berth() const { return !walks() || cargo > 0 ? 0 : armor == Armor::Infantry ? 1 : armor == Armor::Light ? 2 : 3; }  // room it takes on a landing ship, 0: cannot board
};

struct BuildingDef {
    std::string id, nameEn, nameAr;
    int w = 1, h = 1, power = 0;
    bool buildable = true, hasRequirement = false;
    BuildingType requirement = BuildingType::Hq;
    Money cost = 0, income = 0;  // income per second
    Money pump = 0, store = 0;   // oil drawn per second on a well of yield 1, and how much the tank holds
    float buildTime = 0, hp = 1, sight = 6, turretRate = 0;
    int pads = 0;                // parking places for aircraft
    bool coast = false;          // stands half on land and half in the sea
    float sonar = 0;
    Weapon weapon;
};

struct GameData {
    std::array<UnitDef, kUnitTypes> units;
    std::array<BuildingDef, kBuildingTypes> buildings;
    float damage[static_cast<int>(Warhead::Count)][static_cast<int>(Armor::Count)] = {};

    const UnitDef& operator[](UnitType t) const { return units[static_cast<int>(t)]; }
    const BuildingDef& operator[](BuildingType t) const { return buildings[static_cast<int>(t)]; }
    float effect(Warhead w, Armor a) const { return damage[static_cast<int>(w)][static_cast<int>(a)]; }  // 0: cannot be hit at all
    bool harms(const Weapon& w, Armor a) const { return w.armed() && effect(w.warhead, a) > 0; }
    bool harmsAir(const Weapon& w) const { return harms(w, Armor::Helicopter) || harms(w, Armor::Jet); }
    bool harmsGround(const Weapon& w) const { return harms(w, Armor::Light) || harms(w, Armor::Infantry); }
    bool harmsShips(const Weapon& w) const { return harms(w, Armor::Ship) || harms(w, Armor::Submarine); }

    static bool ship(UnitType t) { return t >= UnitType::PatrolBoat && t <= UnitType::LandingShip; }  // for what is prepared before the rules are read

    // Returns an empty string on success, otherwise a message naming the bad row and column.
    std::string load(std::string_view unitsCsv, std::string_view buildingsCsv, std::string_view damageCsv);
};

// Minimal CSV: comma separated, header row, no quoting. Shared by rules and map sites.
struct Csv {
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;
    explicit Csv(std::string_view text);
    int column(std::string_view name) const;  // -1 if missing
};

std::string readFile(const std::string& path, bool& ok);

}  // namespace gc
