// Missions of the campaign: who starts where, what has to be achieved and what happens on the way.
// They are read from data/missions/campaign.txt; World itself judges them (Mission.cpp), so a goal
// is reached, paid for or failed by the same rules on every machine, and is saved with the battle.
#pragma once
#include <array>
#include <string>
#include <string_view>
#include <vector>
#include "gc/Data.h"
#include "gc/Map.h"

namespace gc {

struct Goal {
    enum class Kind : uint8_t {
        Build,    // `count` finished buildings of a type
        Have,     // `count` living units of a type
        Sell,     // oil worth `count` credits
        Take,     // all of `sites` at the same time
        Destroy,  // everything that carries `tag`
        Reach,    // `count` units that carry `tag` within `radius` of `place`
        Survive,  // `count` seconds after the goal was set
        Kill,     // `count` enemy units on land (0), in the air (1) or at sea (2)
        Keep,     // never fewer than `count` alive of those that carry `tag`
        Hold      // `sites` never fall to the enemy
    };
    std::string id, ar, en;
    Kind kind = Kind::Build;
    bool bonus = false;      // worth a star, but the mission can be won without it
    int after = -1;          // set only once this goal is reached
    Money reward = 0;
    int type = 0, tag = -1, count = 1;
    std::vector<int> sites;
    Vec2 place;
    float radius = 0;
    bool condition() const { return kind == Kind::Keep || kind == Kind::Hold; }  // can only fail; fulfilled when the rest is
};

struct Troop { UnitType type = UnitType::Rifle; int count = 1; };
struct Force { PlayerId owner = 0; Vec2 from, to; bool attack = false; int tag = -1; std::vector<Troop> troops, load; };  // load: on board each of its landing ships

// Something that happens at a time of the battle, or some time after a goal was reached.
struct Cue {
    enum class What : uint8_t { Say, Warn, Wave };
    What what = What::Say;
    float at = 0, every = 0, grow = 0;  // grow: each repetition is larger by this share
    int after = -1, until = -1;         // goals
    std::string ar, en;
    Force force;
};

struct MissionDef {
    struct Side { std::string city; Money funds = 0; int tech = 1; std::vector<int> holds; bool base() const { return !city.empty(); } };
    struct Structure { PlayerId owner = 0; BuildingType type = BuildingType::Turret; Vec2 near; int tag = -1; };

    std::string id, nameAr, nameEn, placeAr, placeEn;
    std::vector<std::string> briefAr, briefEn;
    Vec2 pin;                                // on the campaign map
    std::array<Side, 2> sides;               // the player, the Crimson Force
    Difficulty foe = Difficulty::Normal;     // its commander when the player chose the middle level
    float limit = 0, par = 0;                // seconds; no limit when 0
    Vec2 from, to;                           // theatre: outside this rectangle no city can be taken and nothing built
    bool within(Vec2 p) const { return p.x >= from.x && p.y >= from.y && p.x <= to.x && p.y <= to.y; }
    std::vector<std::string> tags;
    std::vector<Structure> structures;
    std::vector<Force> forces;
    std::vector<Goal> goals;
    std::vector<Cue> cues;
    std::array<bool, kUnitTypes> noUnit{};
    std::array<bool, kBuildingTypes> noBuilding{};
    bool noResearch = false;

    Difficulty commander(Difficulty chosen) const;
    static int scaled(int n, Difficulty chosen);  // size of an enemy force at the chosen level
    Money funds(PlayerId p, Difficulty chosen) const { return p == 0 && chosen == Difficulty::Easy ? sides[0].funds * 3 / 2 : sides[p].funds; }
};

struct Campaign {
    std::vector<MissionDef> missions;
    // Empty on success, otherwise the line and what is wrong with it.
    std::string load(std::string_view text, const GameData& data, const Map& map);
    const MissionDef* find(std::string_view id) const;
};

// How a mission stands. Part of the saved battle.
struct MissionState {
    enum class Status : uint8_t { Hidden, Open, Done, Failed };
    enum class Ending : uint8_t { None, Won, BaseLost, ForceLost, GoalFailed, TimeUp };
    struct GoalState { Status status = Status::Hidden; int have = 0, need = 1; uint32_t since = 0; };
    struct CueState { uint32_t due = 0; int fired = 0; };  // due: tick of the next time, kNever while unknown or when over
    // Troops the mission commands: they guard their post, or press an attack.
    struct Squad { PlayerId owner = 1; bool attack = false, alert = false; Vec2 post, sent; float hp = 0; uint32_t quiet = 0; std::vector<EntityId> members; };
    static constexpr uint32_t kNever = 0xFFFFFFFF;

    std::vector<GoalState> goals;
    std::vector<CueState> cues;
    std::vector<std::vector<EntityId>> tags;  // everything that ever carried the tag
    std::vector<Squad> squads;
    std::array<int, 3> kills{};               // of the player: on land, in the air, at sea
    Ending ending = Ending::None;
    int cause = -1;                           // the goal whose failure ended it
};

}  // namespace gc
