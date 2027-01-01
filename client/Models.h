// Every 3D model of the game. They are described in code (Structures, Vehicles, Aircraft, Ships, Town) and built at start-up.
#pragma once
#include "Presentation.h"
#include <array>
#include <functional>
#include <string>
#include <vector>
#include "Builder.h"
#include "gc/Data.h"
#include "raylib.h"

struct Vent {
    enum Kind : unsigned char { Steam, Smoke, Flame };  // Smoke only while something is being built
    Vector3 at;
    Kind kind;
};

struct ModelPlan {
    void (*body)(Builder&);
    void (*head)(Builder&);  // part that turns on its own, or null
    float headX, headY;      // its pivot
    float height;
    std::vector<Vent> vents;
    Vector2 muzzle{0.3f, 0.36f};  // forward of the pivot, above the ground
};
const std::vector<ModelPlan>& structurePlans();  // in the order of gc::BuildingType
const std::vector<ModelPlan>& vehiclePlans();    // in the order of gc::UnitType

const std::vector<ModelPlan>& shipPlans();       // after the aircraft: Ships.cpp
const ModelPlan &helicopterPlan(), &fighterPlan(), &bomberPlan(), &airbasePlan(), &samPlan();  // Aircraft.cpp

struct TownPlan {
    enum Kind : unsigned char { Villa, OldHouse, Flats, Shop, Office, Tower, Mosque, Warehouse, Landmark, Count };
    void (*body)(Builder&);
    Kind kind;
};
const std::vector<TownPlan>& townPlans();
void palm(Builder& b), shrub(Builder& b), rock(Builder& b, int kind), siteFlag(Builder& b), oilWell(Builder& b), shell(Builder& b), missile(Builder& b), bomb(Builder& b), torpedo(Builder& b), crane(Builder& b), outriggers(Builder& b);

inline bool replacesBody(gc::BuildingType t) {
    using B = gc::BuildingType;
    return t==B::Hq || t==B::Research || t==B::Barracks || t==B::Factory;
}
void buildCampus(Builder& b,gc::BuildingType t,int level);
void extension(Builder& b, gc::BuildingType t, int level);  // what a building has gained up to this level: Extensions.cpp
void buildWheeledScout(Builder& b, bool head);
void buildTank(Builder& b, int level, bool head);
void outfit(Builder& b, gc::UnitType t, int tier, bool head);  // what a unit of a higher level carries on top: Outfits.cpp
void shipOutfit(Builder& b, gc::UnitType t, int tier);         // Ships.cpp
inline constexpr int kTiers = gc::kLevels - 1;
inline int tierOf(int level) { return level > gc::kLevels ? gc::kLevels - 1 : level > 1 ? level - 1 : 0; }

struct Models {
    struct Shape { Mesh fine{}, coarse{}; Texture2D skin{}; };  // coarse is drawn from far away
    struct Pair { Shape body, head; bool hasHead = false; float headX = 0, headY = 0, height = 0; std::vector<Vent> vents; Vector2 muzzle{}; };
    std::array<Pair, gc::kUnitTypes> units;
    std::array<std::array<Pair, kTiers>, gc::kUnitTypes> better;  // the same units at higher levels
    const Pair& unit(gc::UnitType t, int level) const { const size_t i = static_cast<size_t>(t); return tierOf(level) > 0 ? better[i][static_cast<size_t>(tierOf(level) - 1)] : units[i]; }
    std::array<Pair, gc::kBuildingTypes> buildings;
    std::array<std::array<Shape, gc::kLevels + 1>, gc::kBuildingTypes> extensions;  // additional parts or a complete replacement
    std::array<std::array<float,gc::kLevels+1>,gc::kBuildingTypes> heights{};
    std::vector<Shape> town;  // in the order of townPlans()
    std::array<Shape, 3> rocks;
    Shape flag, shrub, palm, well, shell, missile, bomb, torpedo, crane, outriggers, footing;
    void build(const gc::GameData& data, const std::string& dir, const std::function<void(float)>& told);  // needs the graphics window; `told` hears how far it is, 0 to 1
};
