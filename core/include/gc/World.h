// The authoritative game state. Clients and the AI can only change it through execute(),
// which validates every request; everything else is read-only.
#pragma once
#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <vector>
#include "gc/Data.h"
#include "gc/Map.h"
#include "gc/Mission.h"
#include "gc/Path.h"
#include "gc/Save.h"

namespace gc {

enum class OrderType : uint8_t { Idle, Move, AttackMove, Attack, Retreat, Haul, Board, Land };  // Haul: carry oil until told otherwise; Board: go on board a ship; Land: put the troops ashore

// What an aircraft is doing. Ground units stay at None.
enum class Flight : uint8_t { None, Parked, TaxiOut, TakeOff, Air, Landing, Rollout, TaxiIn };

struct Order {
    OrderType type = OrderType::Idle;
    Vec2 goal;             // shared by the whole group, picks the flow field
    Vec2 slot;             // this unit's own place in the formation
    EntityId target = 0;
    float pace = 0;        // top speed on an attack-move, so a mixed group arrives together (0 = own speed)
    Vec2 shore{};          // Land: where the troops go once they are ashore
    MoveClass road = MoveClass::Count;  // attack-move of a mixed group: whose way all of them take, so that it stays together (Count = its own)
};

// A plan: what a group does one after another. Each stage ends when everybody is there and, if so ordered, the place is
// clear of the enemy and has been held for a while; an attack on a target ends with the target.
enum class StageType : uint8_t { Move, Attack, Defend, Recon, Count };
struct Stage {
    StageType type = StageType::Move;
    bool clear = false;    // not on to the next one before no enemy is left here
    uint8_t hold = 0;      // stay for so many times ten seconds
    Vec2 pos;
    EntityId target = 0;   // Attack: this one, or whatever is hostile there
    uint8_t timeout = 0;  // minutes, zero uses the safety deadline
    uint8_t support = 0;  // wait for this many other armed allied units within six cells
    bool operator==(const Stage& o) const { return support == o.support && timeout == o.timeout && type == o.type && clear == o.clear && hold == o.hold && pos.x == o.pos.x && pos.y == o.pos.y && target == o.target; }
};
struct Plan {
    uint16_t id = 0;
    PlayerId owner = kNeutral;
    bool home = false;     // afterwards back to the rally point; otherwise they hold the last place
    uint8_t now = 0;       // the stage they are at; behind the last one: all done
    std::vector<Stage> stages;
    Vec2 back;             // where home is, once they are on their way there
    bool paused = false;
    uint32_t pausedAt = 0;
    uint32_t since = 0, there = 0, met = 0, quiet = 0;  // when the stage began, half of them and enough of them were there (0: not yet), the last enemy was seen
    float hurt = 0, pace = 0;                           // health the target was last seen with; speed at which all of them keep up
    MoveClass road = MoveClass::Count;
};
// What a unit is doing for its plan.
enum class Duty : uint8_t { None, March, Wait, Fight, There, Count };

// Someone on board a ship. Troops leave the battlefield when they board and come back when they land.
struct Rider { UnitType type; float hp; uint8_t level = 1; };

struct Unit {
    EntityId id = 0;
    UnitType type = UnitType::Rifle;
    PlayerId owner = kNeutral;
    bool alive = false, moving = false, supplied = true;
    uint8_t level = 1;
    uint32_t struck = 0;           // when it was last hit
    bool scripted = false;         // commanded by the mission, not by the enemy commander
    Vec2 pos;
    float heading = 0, turret = 0, hp = 0, cooldown = 0;
    EntityId target = 0;
    Order order;
    float stall = 0, closest = 0;
    Money cargo = 0;       // oil on board, by value
    EntityId stop = 0;     // pumping station or refinery a hauling vehicle is heading for
    int well = -1;         // well an oil extractor works at, by number
    // Aircraft only
    Flight flight = Flight::None;
    uint8_t pad = 0, leg = 0;      // parking place at the base, and the stretch of taxiway it is on
    int8_t side = 1;               // direction along the runway: 1 east, -1 west
    bool away = false;             // flying out of its own turning circle before the next pass
    EntityId base = 0;             // air base its parking place belongs to
    float alt = 0, speed = 0;      // height above the ground, ground speed (ships gather way too)
    float ammo = 0, fuel = 0;      // whole shots left, seconds of flight left
    // Ships only
    std::vector<Rider> riders;
    uint32_t spotted = 0;          // submarine: one bit for each player whose sonar has it
    float surfaced = 0;            // submarine: seconds it stays in plain sight after firing
    // Under a plan
    uint16_t plan = 0;
    Duty duty = Duty::None;
    Vec2 hub, post;                // goal of the group and its own place in the current stage
    bool aloft() const { return alt > 0.3f; }
};

struct QueueItem { UnitType type; float progress; uint8_t level = 1; };  // the level it was paid for

struct Building {
    EntityId id = 0;
    BuildingType type = BuildingType::Hq;
    PlayerId owner = kNeutral;
    bool alive = false, repairing = false, hasRally = false;
    int cx = 0, cy = 0;                 // top-left cell
    Vec2 pos;                           // centre
    float hp = 0, progress = 0;         // progress reaches 1 when construction is done
    uint8_t level = 1;
    uint8_t paidLevel = 1;  // global research never adds to the cash recovered on sale
    float upgrade = -1;                 // 0..1 while the next level is under way: it does its work, but makes no units
    float turret = 0, cooldown = 0;
    EntityId target = 0;
    Vec2 rally;
    std::vector<QueueItem> queue;
    Money oil = 0;                      // waiting in the tank of a pumping station
    bool done() const { return progress >= 1; }
    bool upgrading() const { return upgrade >= 0; }
};

// A city can be shot up, but it never falls to ruins: `ready` goes down to World::kLeastReady and comes back when it is quiet.
struct SiteState {
    PlayerId owner = kNeutral, capturer = kNeutral;
    float progress = 0;
    bool seat = false;       // a player started here
    float ready = 1;         // how much of the city works
    uint32_t harmed = 0;     // when it was last under fire
};

struct Projectile {
    Vec2 from, to;
    EntityId target = 0, source = 0;
    PlayerId owner = kNeutral;
    Weapon weapon;
    float t = 0, duration = 0;
    bool arc = false;
    float high = 0, low = 0;            // above the ground at the start and at the target
};

enum class LedgerReason : uint8_t { StartingFunds, BaseIncome, SiteIncome, Upkeep, Construction, Production, Research, Repair, Refund, Sale, Oil, Reward, Count };
struct LedgerEntry { uint32_t tick; LedgerReason reason; Money delta, balance; };

// Every change to a balance goes through post(), so the books can always be audited.
class Ledger {
public:
    Money balance() const { return balance_; }
    bool post(uint32_t tick, LedgerReason reason, Money delta);  // refuses to go below zero
    Money total(LedgerReason r) const { return totals_[static_cast<int>(r)]; }
    Money sumOfTotals() const;
    void show(Money balance) { balance_ = balance; totals_ = {}; totals_[0] = balance; }  // on a mirror: what the server says
    const std::vector<LedgerEntry>& recent() const { return recent_; }
    void io(Archive& a);

private:
    Money balance_ = 0;
    std::array<Money, static_cast<int>(LedgerReason::Count)> totals_{};
    std::vector<LedgerEntry> recent_;
};

struct PlayerStats { int unitsBuilt = 0, unitsLost = 0, unitsKilled = 0, buildingsBuilt = 0, buildingsLost = 0, buildingsRazed = 0, sitesTaken = 0; Money oilSold = 0; };

struct Player {
    Ledger ledger;
    uint8_t team = 0;             // players of one team share what they see and do not harm each other
    int seat = -1;                // the city this player started in, by number
    Money trade = 0;              // per second once it is in full swing, for a seat far from the oil fields
    int tech = 1;                 // the player's level, 1 to kLevels
    int footing = 1;              // what makes units begins at this level instead of its first: more than 1 only in missions, so that all they allow can be made
    float research = -1;          // 0..1 while researching, otherwise negative
    bool defeated = false;
    bool unpaid = false;          // could not cover upkeep last second
    int powerMade = 0, powerUsed = 0;
    Money incomePerSecond = 0, upkeepPerSecond = 0;  // income includes oil
    Money oilPerSecond = 0;       // average over the last minute
    std::array<Money, 60> oilSold{};  // per second, the newest at (second % 60)
    PlayerStats stats;
    std::vector<uint32_t> peril;  // per well: the tick until which extractors keep away, because one was lost near it
    std::vector<uint8_t> vision;  // 0 unknown, 1 explored, 2 visible; one value per 2x2 cells
    float powerFactor() const { return powerUsed <= powerMade || powerUsed == 0 ? 1.0f : 0.35f + 0.65f * static_cast<float>(powerMade) / static_cast<float>(powerUsed); }
    bool lowPower() const { return powerUsed > powerMade; }
};

enum class CommandType : uint8_t { Stop, Move, AttackMove, Attack, Retreat, Place, Produce, CancelProduction, SetRally, Sell, Repair, Research, Haul, Board, Land, SetPlan, Upgrade, PausePlan };

struct Command {
    CommandType type = CommandType::Stop;
    std::vector<EntityId> units;
    Vec2 pos;
    EntityId target = 0;          // unit or building acted on
    uint8_t what = 0;             // UnitType or BuildingType; SetRally: 1 takes the point away; SetPlan: 1 back to the rally point afterwards; Upgrade: 1 calls it off
    int cx = 0, cy = 0;           // Produce: cx is model level (0 = latest), cy is batch size (0 = one). CancelProduction: cx filters the model. SetPlan: cx is the stage to begin with
    std::vector<Stage> stages;    // SetPlan
};

enum class Result : uint8_t { Ok, GameOver, NotYours, BadTarget, NotVisible, NoFunds, NeedsBuilding, NeedsTech, BadPlacement, TooFar, QueueFull, Busy, Unreachable, Invalid, NeedsWell, NeedsUnit, NeedsPad, WrongWeapon, NeedsCoast, NeedsShipyard, NoRoom, NotAllowed, Occupied, OnRoad, TooSteep, NoAccess, InCity, KeepWell, CityDown, NeedsHq, TopLevel };
const char* toString(Result r);

enum class EventType : uint8_t { Shot, Impact, UnitDied, BuildingDestroyed, BuildingPlaced, BuildingDone, UnitBuilt, SiteTaken, ResearchDone, UnderAttack, PlayerDefeated, GameOver, Embarked, Landed, GoalSet, GoalDone, GoalFailed, Message, Reinforced, StageDone, StageLost, PlanDone, Upgraded };  // from GoalSet on, `what` is the number of the goal, cue or stage
struct Event { EventType type; Vec2 pos, to; PlayerId owner = kNeutral; uint8_t what = 0; EntityId id = 0; float size = 0; Warhead warhead = Warhead::Bullet; float high = 0, low = 0; };  // high: above the ground; low: the same for `to`

struct Setup {
    uint64_t seed = 1;
    Money startingFunds = 5000 * kCredit;
    std::vector<std::string> startSites;  // one player per entry
    std::vector<uint8_t> teams;           // the team of each; empty: everyone alone
    const MissionDef* mission = nullptr;  // takes the place of the start sites and funds; must outlive the world
    Difficulty level = Difficulty::Normal;  // chosen by the player, for missions
    bool fair = false;  // seats far from oil live from trade, so that every city gives the same chances
};

class World {
public:
    World(const GameData& data, const Map& map, const Setup& setup);
    World(const World&) = delete;
    World& operator=(const World&) = delete;

    void tick();
    Result execute(PlayerId player, const Command& cmd);

    const GameData& data() const { return data_; }
    const Map& map() const { return map_; }
    const NavGrid& nav() const { return nav_; }
    uint32_t now() const { return tick_; }
    Money siteWorth(size_t site) const { return map_.sites[site].income(sites_[site].seat); }  // what the city pays when all of it works
    Money siteIncome(size_t site) const;                                                          // what it pays now
    bool services(size_t site) const { return sites_[site].ready >= kServices; }                  // port, airport and building land in use
    // How much of its work a building near a city gets done: less while that city is under fire, least when the enemy holds it.
    float support(PlayerId p, Vec2 at) const;
    // Under fire just now: hits or armed enemies in the streets within the last seconds.
    bool harmed(size_t site) const { return sites_[site].harmed && tick_ - sites_[site].harmed < kQuiet * kTicksPerSecond; }
    Money trade(PlayerId p) const;               // what the seat of this player earns now by trade
    // Where headquarters stand when a player starts in this city: the top-left cell. False if there is no room for a base.
    static bool startAt(const GameData& data, const Map& map, const Site& site, bool roomy, int& cx, int& cy);
    static float oilNear(const Map& map, const Site& site);  // how much the wells around are worth to a base here: Riyadh 0.7, Jeddah 0.2
    float seconds() const { return static_cast<float>(tick_) * kDt; }
    const MissionDef* mission() const { return def_; }
    const MissionState& progress() const { return mission_; }
    Difficulty level() const { return level_; }
    std::vector<Vec2> goalPlaces(size_t goal) const;
    int standing(int tag) const;                 // how many of those that carry the tag are left
    int stars() const;                           // of a mission that was won: 1 to 3
    bool over() const { return over_; }
    PlayerId winner() const { return winner_; }
    bool allied(PlayerId a, PlayerId b) const { return a == b || (a < players_.size() && b < players_.size() && players_[a].team == players_[b].team); }
    bool foe(PlayerId of, PlayerId o) const { return o != kNeutral && !allied(of, o); }
    bool won(PlayerId p) const { return over_ && winner_ != kNeutral && allied(winner_, p); }
    void concede(PlayerId p);                    // gives up; what is left of this side stands still
    int playerCount() const { return static_cast<int>(players_.size()); }
    const Player& player(PlayerId p) const { return players_[p]; }
    const std::vector<Unit>& units() const { return units_; }
    const std::vector<Building>& buildings() const { return buildings_; }
    const std::vector<SiteState>& siteStates() const { return sites_; }
    const std::vector<Plan>& plans() const { return plans_; }
    const Plan* plan(uint16_t id) const;
    Stage current(const Plan& p) const;          // what the group is at; after the last stage its way home or its guard
    static bool gathers(const BuildingDef& d, BuildingType t) { return t == BuildingType::Barracks || t == BuildingType::Factory || d.coast || d.pads > 0; }  // can have a rally point
    const std::vector<Projectile>& projectiles() const { return projectiles_; }
    const std::vector<Event>& events() const { return events_; }  // those of the last tick
    const Unit* unit(EntityId id) const;
    const Building* building(EntityId id) const;

    int visionW() const { return visionW_; }
    int visionH() const { return visionH_; }
    uint8_t vision(PlayerId p, Vec2 pos) const;
    // A submarine under water shows only to sonar. A mirror holds nothing but what is seen.
    bool sees(PlayerId p, const Unit& u) const { return mirror_ != kNeutral || allied(u.owner, p) || (vision(p, u.pos) == 2 && (!data_[u.type].dives() || u.surfaced > 0 || (u.spotted >> p & 1))); }
    bool sees(PlayerId p, const Building& b) const;

    Result canPlace(PlayerId p, BuildingType t, int cx, int cy) const;
    Result ground(BuildingType t, int cx, int cy) const;  // the site itself, whoever builds there
    // Uneven or rocky ground is levelled first, and up to half of a building may stand on ground won from the sea. 0: nothing to do, 1: as much as can be done at all.
    float earthworks(BuildingType t, int cx, int cy) const;
    Money cost(BuildingType t, int cx, int cy, int level = 1) const;       // with the levelling
    float buildTime(BuildingType t, int cx, int cy) const;  // seconds, with the levelling and the right district
    static District districtFor(BuildingType t);
    bool inDistrict(BuildingType t, int cx, int cy) const;
    // One cell, for showing the land around a new building.
    enum class Land : uint8_t { Free, Slope, Taken, No };
    Land land(int x, int y) const;
    float buildRange(PlayerId p, BuildingType around) const { return (around == BuildingType::Hq ? kBuildRange : kBuildRangeMinor) + reachOf(players_[p].tech); }
    static float reachOf(int level) { return level < 2 ? 0 : kRangePerTech + static_cast<float>(level - 2) * kRangePerLevel; }
    bool inReach(PlayerId p, Vec2 c, bool* down = nullptr) const;  // near one's own buildings or on the land of one's own city; down: that city is in no state for it
    bool allowed(BuildingType t) const { return !def_ || !def_->noBuilding[static_cast<size_t>(t)]; }
    bool allowed(UnitType t) const { return !def_ || !def_->noUnit[static_cast<size_t>(t)]; }
    bool open(Vec2 p) const { return !def_ || def_->within(p); }  // inside the theatre of the mission
    bool mayResearch() const { return !def_ || !def_->noResearch; }
    const UnitDef& def(const Unit& u) const { return data_.at(u.type, u.level); }              // the figures of its level
    const BuildingDef& def(const Building& b) const { return data_.at(b.type, b.level); }
    Result canUpgrade(PlayerId p, const Building& b) const;
    Result canResearch(PlayerId p) const;  // the next level; NeedsHq: headquarters have to reach the present one first
    Result canProduce(PlayerId p, const Building& b, UnitType t, int model = 0, int quantity = 1) const;
    bool has(PlayerId p, BuildingType t) const;  // finished building of this type
    int count(PlayerId p, BuildingType t, bool includeUnfinished) const;
    float distanceTo(const Building& b, Vec2 p) const;
    Armor armorOf(const Unit& u) const { return data_[u.type].flies() && !u.aloft() ? Armor::Light : data_[u.type].armor; }
    bool guarded(const Unit& u, Warhead w) const;  // active protection or body armour stops part of it
    int headcount(PlayerId p) const;             // units, with those on board ships
    int room(const Unit& ship) const;            // left on board
    Vec2 harbour(const Building& yard) const;    // the water in front of a shipyard
    bool pumping(const Unit& u) const;           // an oil extractor that stands at its well and draws oil
    int freePads(const Building& b) const;       // not taken by an aircraft or one in production
    Vec2 padPos(const Building& b, int pad) const;
    bool ready(const Unit& u) const;             // an aircraft with enough fuel and ammunition to take off
    // Makes this world the picture one player has of a match that runs elsewhere. It is empty until a ViewReader fills it, it is
    // not ticked, and execute() checks what can be checked here and hands the command on.
    void mirror(PlayerId me, std::function<void(const Command&)> outlet);
    PlayerId mirrored() const { return mirror_; }
    uint64_t hash() const;  // equal states give equal hashes
    void io(Archive& a);    // saves or restores everything (see Save.h)

    // Tests build specific situations with these; no command reaches them.
    EntityId spawnUnit(PlayerId owner, UnitType t, Vec2 pos, int level = 0);  // 0: the level this type begins at
    EntityId spawnBuilding(PlayerId owner, BuildingType t, int cx, int cy, bool finished, int level = 0);
    void grant(PlayerId p, int level) { players_[p].tech = std::clamp(level, 1, kLevels); }

    static constexpr int kMaxPlayers = 8;
    static constexpr Money kTrade = 130 * kCredit;  // of a seat without any oil in reach
    static constexpr Money kTradeAmidst = 100 * kCredit;  // more for a seat in the midst of its enemies
    static constexpr float kTradeSeconds = 300;     // until trade is in full swing
    static constexpr int kQueueMax = 5;
    static constexpr float kCaptureRadius = 3.5f, kCaptureSeconds = 8;
    static constexpr int kUnitCap = 120;  // units of one player, with those on board and in production
    static constexpr int kMaxUpgrades = 2;          // buildings being raised to their next level at once
    static constexpr uint32_t kMendQuiet = 20;      // seconds without a hit until units mend themselves
    static constexpr float kMendTo = 0.7f, kMendRate = 0.012f, kGuard = 0.7f, kWatch = 9;  // how far and how fast; what gets through; cells seen around a city
    static constexpr float kLeastReady = 0.1f, kServices = 0.4f, kFallen = 0.5f;  // never less; port, airport and building land work from here on; at most this after it was taken by force
    static constexpr uint32_t kQuiet = 15;              // seconds without a shot until the city starts to recover
    static constexpr float kRecovery = 120, kCityHp = 6000;  // seconds from nothing to all; damage that would shut down a middling city
    static constexpr float kLevel = 0.6f, kSteepest = 1.4f;  // difference in height that needs no work, and the most that can be levelled
    static constexpr float kRangePerTech = 4, kRangePerLevel = 1.5f;  // for the second level, and for each one after it
    static constexpr float kDistrictSpeed = 1.3f;
    static constexpr float kBuildRange = 14, kBuildRangeMinor = 12;  // with 9 the bases of Jizan and Jeddah were shut in between sea, mountains and roads
    static constexpr float kOutpostRange = 8;       // a unit this close lets a pumping station be built far from base
    static constexpr float kDockRange = 1.6f;       // how close a tanker comes to load or unload
    static constexpr Money kLoadRate = 200 * kCredit;  // per second
    static constexpr int kPerilSeconds = 300;       // how long extractors stay away from wells near which one was lost
    static constexpr float kWellStand = 0.95f;      // an extractor stands this far from the well, its mast over it
    static constexpr float kServiceSeconds = 15;    // to refuel and rearm an empty aircraft on its parking place
    static constexpr float kScrambleRange = 24;     // parked fighters take off by themselves for enemy aircraft this close
    static constexpr float kRunway = 2.65f, kRunwayRow = -1.4f, kTaxiRow = -0.6f, kPadRow = 0.45f;  // layout of an air base, from its centre
    static constexpr float kJetHeight = 4.0f, kHoverHeight = 1.9f;
    static constexpr float kHarbourRange = 6;       // a shipyard may stand this far outside a city of its owner on the coast
    static constexpr float kBoardRange = 3.2f, kBoardSeconds = 0.45f;  // how far the ramp reaches, and how long each one takes
    static constexpr float kSurfaceSeconds = 3;
    static constexpr int kStagesMax = 10, kHoldMax = 60;  // of a plan; times ten seconds

private:
    friend class ViewReader;
    struct Aim { Vec2 pos; Armor armor; float gap, high; };  // gap: distance from the shooter to the target's edge; high: its height above the ground

    Unit* mutableUnit(EntityId id) { return const_cast<Unit*>(unit(id)); }
    Building* mutableBuilding(EntityId id) { return const_cast<Building*>(building(id)); }
    void emit(Event e) { events_.push_back(e); }

    void orderGroup(PlayerId p, const std::vector<EntityId>& ids, OrderType type, Vec2 goal, EntityId target);
    void updatePower();
    void updateEconomy();
    void updateBuildings();
    void updateSites();
    void updateVision();
    void look(PlayerId p, Vec2 pos, float sight, float eye);
    void defeat(PlayerId p);
    void rebuildBuckets();
    void updateUnit(Unit& u);
    void haul(Unit& u);
    EntityId pickPump(const Unit& u) const;
    EntityId pickRefinery(const Unit& u) const;
    void extract(Unit& u);
    bool workable(const Unit& u, int well) const;
    int pickWell(const Unit& u) const;
    bool deliver(Unit& u, const Building& refinery);  // sells the load; true once the tank is empty
    bool reach(Unit& u, const Building& b);           // drives to its gate; true once there
    void headFor(Unit& u, EntityId to) { if (u.stop != to) { u.stop = to; u.stall = 0; u.closest = 1e9f; } }
    void separate();
    // Aircraft (Air.cpp)
    void updateAircraft(Unit& u);
    void flyMission(Unit& u);
    void attackRun(Unit& u, const Aim& a);
    void flyTo(Unit& u, Vec2 goal, float hold);
    void loiter(Unit& u, Vec2 centre);
    void steer(Unit& u, Vec2 at, float topSpeed, float turnRate);
    bool taxi(Unit& u, Vec2 to);
    bool takePad(Unit& u);
    void crash(Unit& u);
    // Ships (Sea.cpp)
    int beach(Vec2 near, int sea, MoveClass m, int land, int radius, const std::vector<Vec2>& taken) const;
    Result board(std::vector<EntityId> ids, EntityId ship);
    Result land(const std::vector<EntityId>& ships, Vec2 pos);
    bool dock(Unit& u);
    void updateTransports();
    void updateSonar();
    // Plans (Plan.cpp)
    Result carryOut(PlayerId player, const Command& cmd);
    Result setPlan(PlayerId owner, const Command& c, std::vector<EntityId> ids);
    void beginStage(Plan& p);
    void march(const Plan& p, Unit& u);
    void updatePlans();
    bool review(Plan& p);
    void updateProjectiles();
    void checkVictory();
    // The mission (Mission.cpp)
    void shareTrade();
    void beginMission();
    void updateMission();
    void commandSquads();
    void deploy(const Force& f, float size);
    bool settle(PlayerId owner, BuildingType t, Vec2 near, EntityId& id);

    bool aimAt(EntityId target, PlayerId by, Vec2 from, Aim& out) const;
    EntityId acquire(PlayerId owner, Vec2 pos, const Weapon& w, float extra, float eye) const;
    bool canHit(Vec2 from, float eye, const Weapon& w, const Aim& a) const;
    void fire(EntityId source, PlayerId owner, Vec2 from, float high, const Weapon& w, EntityId target, const Aim& a);
    void damageUnit(Unit& u, float amount, PlayerId by, Vec2 from, Warhead w);
    void damageBuilding(Building& b, float amount, PlayerId by);
    bool follow(Unit& u, Vec2 goal, Vec2 slot);  // true once arrived or no way through
    void drive(Unit& u, Vec2 waypoint, float stopWithin);
    void release(Building& b);

    const GameData& data_;
    const Map& map_;
    NavGrid nav_;
    PathCache paths_;
    Rng rng_;
    uint32_t tick_ = 0;
    const MissionDef* def_ = nullptr;
    MissionState mission_;
    Difficulty level_ = Difficulty::Normal;
    bool over_ = false;
    PlayerId winner_ = kNeutral;
    PlayerId mirror_ = kNeutral;
    std::function<void(const Command&)> outlet_;
    std::vector<Player> players_;
    std::vector<Unit> units_;
    std::vector<Building> buildings_;
    std::vector<SiteState> sites_;
    std::vector<Plan> plans_;
    uint16_t planIds_ = 0;
    std::vector<Projectile> projectiles_;
    std::vector<Event> events_, pending_;
    int visionW_ = 0, visionH_ = 0;
    std::vector<float> visionHeight_;
    static constexpr int kBucket = 4;               // cells per spatial bucket
    int bucketsW_ = 0, bucketsH_ = 0;
    std::vector<int> bucketHead_, bucketNext_;
};

}  // namespace gc
