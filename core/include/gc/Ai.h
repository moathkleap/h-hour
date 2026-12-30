// Computer opponent. It plays by the player's rules: it only reads what its own units can see
// (plus the public territory map), only acts through World::execute(), and gets no extra money.
// Difficulty changes how often it thinks, how large it plans and how well it handles its units.
#pragma once
#include <map>
#include <set>
#include <vector>
#include "gc/World.h"

namespace gc {

class AiPlayer {
public:
    AiPlayer(PlayerId self, Difficulty difficulty, uint64_t seed);
    void tick(World& world);

    enum class Plan : uint8_t { Gather, Stage, Assault, Fallback };
    Plan plan() const { return plan_; }
    Vec2 target() const { return target_; }
    size_t strikeSize() const { return strike_.size(); }
    bool striking(EntityId id) const { return strike_.count(id) > 0; }
    bool flanking(EntityId id) const { return flank_.count(id) > 0; }  // in the part of the wave that comes from another side
    size_t waiting(const World& w) const { return reserve(w).size(); }  // units gathered for the next attack
    int airThreat() const { return airThreat_; }
    int accepted() const { return accepted_; }
    int rejected() const { return rejected_; }
    static constexpr float kBaseArea = 30;  // cells around the enemy's home city that the first wave leaves alone
    void io(Archive& a);                // see Save.h
    bool fits(const World& w) const;    // no restored value points outside this battle

private:
    enum class Role : uint8_t { Army, Capture, Scout, Oil, Marine };  // Oil: opens a field and stays to guard it; Marine: waits for or boards a landing ship
    struct Known { Vec2 pos; uint8_t type; uint32_t seen; uint8_t level = 1; };

    struct Tuning { int interval, armyMax; float peace, firstAttack, attackStep, courage; bool saveDamaged, usesArtillery; int turrets, capturers; float upkeepShare; int pumps, rigs, bases, wing, sams, fleet; bool cunning; int top; };
    const Tuning& tuning() const;

    void observe(const World& w);
    void build(World& w);
    const Building* improve(const World& w, bool& pressing) const;  // the building to raise to its next level, or null
    void train(World& w);
    void capture(World& w);
    void drill(World& w);
    void scout(World& w);
    bool defend(World& w);
    float lateGame(const World& w) const;
    int top(const World& w) const;
    int armyLimit(const World& w) const;
    void campaign(World& w);
    Vec2 centreOf(const World& w, const std::vector<EntityId>& ids) const;
    std::vector<EntityId> guards(const World& w, std::vector<EntityId> home) const;  // who stays at home while the wave is away
    bool overrun(const World& w, const std::vector<EntityId>& force, std::vector<EntityId> here) const;  // the base is falling and the wave could still save it
    void splitOff(const World& w, const std::vector<EntityId>& wave);
    Vec2 sideTarget() const;
    void saveDamaged(World& w);
    void airForce(World& w);
    void trainAircraft(World& w);
    bool pickAirTarget(const World& w, Vec2 from, EntityId& out) const;
    // At sea (AiSea.cpp)
    void navy(World& w);
    float seaPrize(const World& w, int sea) const;        // how much of the enemy lies on it
    float fleetBudget(const World& w, int sea) const;     // how much the fleet may be worth beside the present army
    int yardSite(const World& w) const;                   // own coastal city where a shipyard is worth its price, or -1
    void trainFleet(World& w, const Building& yard, int sea);
    void sail(World& w, int sea);
    void invade(World& w, int sea);
    int landingSite(const World& w, int sea, Vec2 from) const;
    bool pickSeaTarget(const World& w, int sea, Vec2 from, float reach, bool there, Vec2& out) const;
    float knownFleetStrength(const World& w, int sea, Vec2 near, float radius) const;

    Vec2 front(const World& w) const;
    bool place(World& w, BuildingType t, Vec2 centre, int reach = 16);
    bool send(World& w, Command c);
    void order(World& w, const std::vector<EntityId>& ids, CommandType type, Vec2 pos);
    std::vector<EntityId> reserve(const World& w) const;  // army units at home
    std::vector<EntityId> strike(const World& w) const;   // the force sent on the current attack
    float strength(const World& w, const std::vector<EntityId>& ids) const;
    float knownEnemyStrength(const World& w, Vec2 near, float radius) const;
    bool pickTarget(const World& w, Vec2 from, Vec2& out) const;
    bool pickTarget(const World& w, Vec2 from, Vec2& out, bool raid) const;
    bool raiding() const { return waves_ < (plan_ == Plan::Assault ? 2 : 1); }  // planning or fighting the first attack
    const Known* onTheWay(const World& w, Vec2 to) const;
    bool shunned(const World& w, Vec2 p) const;           // far from home, where something of its own was lost lately

    PlayerId self_;
    Difficulty difficulty_;
    Rng rng_;
    Vec2 home_;
    Plan plan_ = Plan::Gather;
    Vec2 target_, staging_;
    float threshold_ = 0, committed_ = 0;  // strength wanted for the next wave; of the present one when it went in
    float planned_ = 0;              // strength of the wave when it left home
    float lesson_ = 0;               // strength of the last wave that failed at the enemy base
    std::set<EntityId> flank_;       // the part of the wave that comes from another side
    Vec2 flankStaging_;
    bool sideWaits_ = false;         // it holds there until both parts will arrive together
    Money saving_ = 0;               // price of the next building or research
    Money wingSaving_ = 0;           // price of the next aircraft, when one is due
    Money fleetSaving_ = 0;          // the same for ships
    int waves_ = 0;
    int enemyHome_ = -1;             // city the enemy held at the start, from the public territory map
    uint32_t planSince_ = 0;
    int airThreat_ = 0;              // most enemy aircraft known of at one time
    int accepted_ = 0, rejected_ = 0;
    std::map<EntityId, Role> roles_;
    std::map<EntityId, int> captureGoal_;       // unit -> site
    std::map<EntityId, Known> enemyBuildings_;  // as last seen
    std::map<EntityId, Known> enemyUnits_;
    std::map<EntityId, int> oilGoal_;           // unit -> well
    std::map<EntityId, Known> outposts_;        // its own buildings far from home; `seen` stops when one is lost
    std::set<EntityId> resting_;
    std::set<EntityId> strike_;
    Vec2 seaGoal_;
    bool sailing_ = false;           // the fleet is out to attack
    EntityId lander_ = 0;            // landing ship of the current invasion
    int landSite_ = -1;
    uint32_t landSince_ = 0;
};

}  // namespace gc
