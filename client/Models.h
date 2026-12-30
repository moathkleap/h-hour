// Every 3D model of the game. They are described in code (Structures, Vehicles, Aircraft, Ships, Town) and built at start-up.
#pragma once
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
    enum Kind : unsigned char { Villa, OldHouse, Flats, Shop, Office, Tower, Mosque, Warehouse, Count };
    void (*body)(Builder&);
    Kind kind;
};
const std::vector<TownPlan>& townPlans();
void palm(Builder& b), shrub(Builder& b), rock(Builder& b, int kind), siteFlag(Builder& b), oilWell(Builder& b), shell(Builder& b), missile(Builder& b), bomb(Builder& b), torpedo(Builder& b), crane(Builder& b), outriggers(Builder& b);

struct Models {
    struct Shape { Mesh fine{}, coarse{}; };  // coarse is drawn from far away
    struct Pair { Shape body, head; bool hasHead = false; float headX = 0, headY = 0, height = 0; std::vector<Vent> vents; Vector2 muzzle{}; };
    std::array<Pair, gc::kUnitTypes> units;
    std::array<Pair, gc::kBuildingTypes> buildings;
    std::vector<Shape> town;  // in the order of townPlans()
    std::array<Shape, 3> rocks;
    Shape flag, shrub, palm, well, shell, missile, bomb, torpedo, crane, outriggers, footing;
    void build(const std::function<void(float)>& told);  // needs the graphics window; `told` hears how far it is, 0 to 1
};
