// Headless tests for the simulation core, on the real rules and the real map.
//   gc_tests                      run everything
//   gc_tests <text>               run tests whose name contains <text>
//   gc_tests --match <seed> <a> <b> [minutes]   play AI a against AI b (0 easy, 1 normal, 2 hard, 3 idle player, 4 expert)
//   gc_tests --sea <seed> <city> <city> [level] [minutes]   what two AIs do at sea
//   gc_tests --mission <id> <level> <player> [minutes] [seed]   a campaign mission, told goal by goal (level and player: 0 easy, 1 normal, 2 hard; player 3 does nothing)
//   gc_tests --brawl <seed> <level> <minutes> <city>:<team> <city>:<team> ...   any number of AIs in teams
//   gc_tests --starts             what every city offers a player who starts there
//   gc_tests --series <first seed> <count> <a> <b> [minutes] [city of a] [city of b]   one line per match
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <set>
#include <map>
#include <string>
#include <thread>
#include "gc/Ai.h"
#include "gc/View.h"
#include "client/Presentation.h"
#include "client/Pace.h"
#include "net/Client.h"
#include "net/Server.h"
#include "gc/World.h"

using namespace gc;

namespace {

int gFailures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("    FAILED %s:%d  %s\n", __FILE__, __LINE__, #cond); ++gFailures; } } while (0)

GameData gData;
Map gMap;
Campaign gCampaign;
std::string gUnits, gBuildings, gDamage, gLevels, gMapBytes, gSites, gOil, gMissions, gRoot;

bool loadAll(const std::string& root) {
    bool a, b, c, d, e, f, g;
    gRoot = root;
    gUnits = readFile(root + "/data/rules/units.csv", a);
    gBuildings = readFile(root + "/data/rules/buildings.csv", b);
    gDamage = readFile(root + "/data/rules/damage.csv", c);
    bool h;
    gLevels = readFile(root + "/data/rules/levels.csv", h);
    gMapBytes = readFile(root + "/data/map/saudi.gcmap", d);
    gSites = readFile(root + "/data/map/sites.csv", e);
    gOil = readFile(root + "/data/map/oil.csv", f);
    gMissions = readFile(root + "/data/missions/campaign.txt", g);
    if (!(h && a && b && c && d && e && f && g)) return false;
    std::string err = gData.load(gUnits, gBuildings, gDamage, gLevels);
    if (err.empty()) err = gMap.load(gMapBytes, gSites, gOil);
    if (err.empty()) err = gCampaign.load(gMissions, gData, gMap);
    if (!err.empty()) std::printf("load: %s\n", err.c_str());
    return err.empty();
}

Setup duel(uint64_t seed = 1) { Setup s; s.seed = seed; s.startSites = {"riyadh", "tabuk"}; return s; }
Vec2 at(const char* site) { return gMap.site(site)->pos; }
void run(World& w, float seconds) { for (int i = 0; i < static_cast<int>(seconds * kTicksPerSecond); ++i) w.tick(); }

const Building* find(const World& w, PlayerId p, BuildingType t) {
    for (const Building& b : w.buildings()) if (b.alive && b.owner == p && b.type == t) return &b;
    return nullptr;
}
Command unitsTo(CommandType t, std::vector<EntityId> ids, Vec2 pos) { Command c; c.type = t; c.units = std::move(ids); c.pos = pos; return c; }
Command on(CommandType t, EntityId target, uint8_t what = 0) { Command c; c.type = t; c.target = target; c.what = what; return c; }
Command placeAt(BuildingType t, int x, int y) { Command c; c.type = CommandType::Place; c.what = static_cast<uint8_t>(t); c.cx = x; c.cy = y; return c; }

// First legal spot near headquarters.
bool placeNear(World& w, PlayerId p, BuildingType t, Result* why = nullptr) {
    const Building* hq = find(w, p, BuildingType::Hq);
    for (int r = 3; r < 15; ++r)
        for (int y = -r; y <= r; ++y)
            for (int x = -r; x <= r; ++x) {
                if (w.earthworks(t, hq->cx + x, hq->cy + y) > 0) continue;  // at the plain price
                const Result res = w.execute(p, placeAt(t, hq->cx + x, hq->cy + y));
                if (why) *why = res;
                if (res == Result::Ok) return true;
                if (res != Result::BadPlacement && res != Result::TooFar && (res < Result::Occupied || res > Result::CityDown)) return false;
            }
    return false;
}
// Finished building on clear ground near headquarters, for tests that are not about construction.
EntityId give(World& w, PlayerId p, BuildingType t) {
    const Building* hq = find(w, p, BuildingType::Hq);
    const BuildingDef& d = gData[t];
    for (int r = 6; r < 20; ++r)
        for (int y = -r; y <= r; ++y)
            for (int x = -r; x <= r; ++x) {
                bool ok = true;
                for (int j = -1; ok && j <= d.h; ++j)
                    for (int i = -1; ok && i <= d.w; ++i) {
                        const int c = gMap.index(hq->cx + x + i, hq->cy + y + j);
                        ok = !w.nav().blocked(c) && gMap.moveCost(MoveClass::Wheeled, c) != 0;
                    }
                if (ok) return w.spawnBuilding(p, t, hq->cx + x, hq->cy + y, true);
            }
    return 0;
}
void sendStartingUnitsAway(World& w, PlayerId p) {
    std::vector<EntityId> ids;
    for (const Unit& u : w.units()) if (u.alive && u.owner == p) ids.push_back(u.id);
    w.execute(p, unitsTo(CommandType::Move, ids, at("quwayiyah")));
    run(w, 14);
}

// ---------------------------------------------------------------------------------------- data

void data_rules_reject_bad_input() {
    GameData d;
    CHECK(d.load(gUnits, gBuildings, gDamage, gLevels).empty());
    std::string broken = gUnits;
    broken.replace(broken.find("mbt,"), 4, "xyz,");
    CHECK(!GameData{}.load(broken, gBuildings, gDamage, gLevels).empty());
    broken = gUnits;
    broken.replace(broken.find(",1200,"), 6, ",abc,");
    CHECK(GameData{}.load(broken, gBuildings, gDamage, gLevels) == "mbt.cost: not a number");
    CHECK(!GameData{}.load(gUnits, "", gDamage, gLevels).empty());
}

void map_matches_the_real_country() {
    const auto cellOf = [](double lon, double lat) {
        return Vec2{static_cast<float>((lon - gMap.lon0) / (gMap.lon1 - gMap.lon0) * gMap.w),
                    static_cast<float>((gMap.latTop - lat) / (gMap.latTop - gMap.latBottom) * gMap.h)};
    };
    CHECK(distance(cellOf(46.72, 24.63), at("riyadh")) < 1.5f);
    CHECK(distance(cellOf(39.22, 21.52), at("jeddah")) < 3);
    const auto metres = [](Vec2 p) { return gMap.height(p) * gMap.cellMetres / gMap.exaggeration; };
    CHECK(metres(at("riyadh")) > 500 && metres(at("riyadh")) < 750);
    CHECK(metres(at("abha")) > 1700 && metres(at("abha")) < 2700);
    CHECK(metres(at("jeddah")) < 100);
    CHECK(gMap.terrain(gMap.index(cellOf(38.0, 22.0))) == Terrain::Sea);        // Red Sea
    CHECK(gMap.terrain(gMap.index(cellOf(50.0, 20.0))) == Terrain::Sand);       // Rub' al Khali
    CHECK(gMap.terrain(gMap.index(cellOf(44.4, 33.0 - 1.0))) == Terrain::Outside);  // Iraq
    // Riyadh to Jeddah is about 845 km in a straight line.
    const float km = distance(at("riyadh"), at("jeddah")) * gMap.cellMetres / 1000;
    CHECK(km > 800 && km < 890);
}

void map_sites_reachable_and_holy_cities_closed() {
    int open = 0, closed = 0;
    for (const Site& s : gMap.sites) {
        const int c = gMap.index(s.pos);
        if (s.isProtected) {
            ++closed;
            CHECK(gMap.moveCost(MoveClass::Foot, c) == 0 && gMap.moveCost(MoveClass::Tracked, c) == 0);
            continue;
        }
        ++open;
        for (MoveClass m : {MoveClass::Foot, MoveClass::Wheeled, MoveClass::Tracked})
            CHECK(gMap.region(m, c) == gMap.region(m, gMap.index(at("riyadh"))));
    }
    CHECK(open == 31 && closed == 2);
}

void five_saudi_landmark_cities_persist_under_attack() {
    const struct LandmarkCity { const char* id; Vec2 expected; } cities[] = {
        {"riyadh", {256.5f, 175.5f}}, {"jeddah", {104.5f, 244.5f}}, {"dammam", {325.5f, 135.5f}},
        {"kharj", {269.5f, 185.5f}}, {"jizan", {172.5f, 347.5f}},
    };
    for (const LandmarkCity& city : cities) {
        const Site* site = gMap.site(city.id);
        CHECK(site && distance(site->pos, city.expected) < 0.01f);
        if (!site) continue;
        CHECK(std::find(presentation::landmarks.begin(), presentation::landmarks.end(), site->id) != presentation::landmarks.end());
        const auto firm = [](Vec2 p) {
            if (!gMap.inside(p)) return false;
            const Terrain t = gMap.terrain(gMap.index(p));
            return t != Terrain::Outside && t != Terrain::Sea && t != Terrain::Mountain;
        };
        const Vec2 location = presentation::anchor(*site, firm, [](Vec2 p) { return gMap.road(gMap.index(p)); });
        CHECK(firm(location) && distance(location, site->pos) < site->radius());
        const size_t number = static_cast<size_t>(site - gMap.sites.data());
        World w(gData, gMap, duel());
        const EntityId target = w.spawnUnit(0, UnitType::Mbt, site->pos + Vec2{0.4f, 0});
        const EntityId attacker = w.spawnUnit(1, UnitType::Mbt, site->pos + Vec2{6, 0});
        run(w, 0.5f);
        Command attack = on(CommandType::Attack, target);
        attack.units = {attacker};
        CHECK(w.execute(1, attack) == Result::Ok);
        run(w, 5);
        CHECK(w.siteStates().size() == gMap.sites.size());
        CHECK(w.siteStates()[number].ready >= World::kLeastReady && w.siteStates()[number].ready <= 1);
        CHECK(w.siteStates()[number].ready < 1);  // combat disrupts city services, never the geographic landmark
        CHECK(gMap.site(city.id) == site && gMap.site(city.id)->id == city.id);
        CHECK(!w.player(0).defeated);
    }
}

void map_rejects_damaged_files() {
    CHECK(!Map{}.load("", gSites, gOil).empty());
    CHECK(!Map{}.load(std::string_view(gMapBytes).substr(0, gMapBytes.size() - 1), gSites, gOil).empty());
    std::string bad = gMapBytes;
    bad.back() = 0x0F;
    CHECK(!Map{}.load(bad, gSites, gOil).empty());
}

// ---------------------------------------------------------------------------------------- economy

void economy_books_always_balance() {
    World w(gData, gMap, duel());
    CHECK(w.player(0).ledger.balance() == 5000 * kCredit);
    CHECK(placeNear(w, 0, BuildingType::Power));
    CHECK(w.player(0).ledger.balance() == 4500 * kCredit);
    run(w, 60);
    const Player& p = w.player(0);
    CHECK(p.ledger.sumOfTotals() == p.ledger.balance());
    // Riyadh: 6 + 1 for its airport; headquarters: 12.
    CHECK(p.incomePerSecond == 19 * kCredit);
    CHECK(p.upkeepPerSecond == 140);  // two rifle squads and a recon vehicle: 1.4 MC
    CHECK(p.ledger.balance() == 4500 * kCredit + 60 * (19 * kCredit - 140));
}

void economy_cannot_overspend() {
    Ledger l;
    CHECK(l.post(0, LedgerReason::StartingFunds, 100));
    CHECK(!l.post(0, LedgerReason::Production, -101));
    CHECK(l.balance() == 100);
    Setup s = duel();
    s.startingFunds = 550 * kCredit;
    World w(gData, gMap, s);
    CHECK(placeNear(w, 0, BuildingType::Power));
    Result why = Result::Ok;
    CHECK(!placeNear(w, 0, BuildingType::Power, &why) && why == Result::NoFunds);
}

void economy_upkeep_shortfall_weakens_the_army() {
    Setup s = duel();
    s.startingFunds = 0;
    World w(gData, gMap, s);
    for (int i = 0; i < 40; ++i) w.spawnUnit(0, UnitType::Mbt, at("riyadh") + Vec2{static_cast<float>(i % 8), static_cast<float>(i / 8)});
    run(w, 3);
    CHECK(w.player(0).unpaid);
    CHECK(w.player(0).ledger.balance() == 0);
    CHECK(!w.units()[0].supplied);
}

void economy_logistics_centres_have_diminishing_returns() {
    World w(gData, gMap, duel());
    const Money before = [&] { run(w, 1); return w.player(0).incomePerSecond; }();
    give(w, 0, BuildingType::Logistics);
    run(w, 1);
    const Money one = w.player(0).incomePerSecond;
    give(w, 0, BuildingType::Logistics);
    run(w, 1);
    const Money two = w.player(0).incomePerSecond;
    CHECK(one - before == 5 * kCredit);
    CHECK(two - one == 375);
}

// ---------------------------------------------------------------------------------------- base

void base_construction_requirements_and_time() {
    World w(gData, gMap, duel());
    Result why = Result::Ok;
    CHECK(!placeNear(w, 0, BuildingType::Barracks, &why) && why == Result::NeedsBuilding);
    CHECK(placeNear(w, 0, BuildingType::Power));
    const EntityId id = find(w, 0, BuildingType::Power)->id;
    run(w, 6);
    CHECK(!w.building(id)->done() && w.building(id)->hp < gData[BuildingType::Power].hp);
    CHECK(!placeNear(w, 0, BuildingType::Barracks, &why) && why == Result::NeedsBuilding);  // unfinished does not count
    run(w, 6.2f);
    CHECK(w.building(id)->done() && w.building(id)->hp > gData[BuildingType::Power].hp * 0.99f);
    CHECK(placeNear(w, 0, BuildingType::Barracks));
    CHECK(placeNear(w, 0, BuildingType::Power));
    for (int i = 0; i < 3; ++i) CHECK(placeNear(w, 0, BuildingType::Power));
    int sites = 0;
    for (const Building& b : w.buildings()) sites += b.alive && !b.done() && b.owner == 0;
    CHECK(sites == 5);
    run(w, 16);
    for (const Building& b : w.buildings()) if (b.alive && b.owner == 0) CHECK(b.done());
}

void base_placement_rules() {
    World w(gData, gMap, duel());
    const Building hq = *find(w, 0, BuildingType::Hq);
    CHECK(w.execute(0, placeAt(BuildingType::Power, hq.cx, hq.cy)) == Result::Occupied);
    CHECK(w.execute(0, placeAt(BuildingType::Power, hq.cx + 4, hq.cy)) == Result::Occupied);  // must leave a lane
    CHECK(w.execute(0, placeAt(BuildingType::Power, -5, 3)) == Result::BadPlacement);
    CHECK(w.execute(0, placeAt(BuildingType::Power, 1000000, 3)) == Result::BadPlacement);
    // Nothing is built on top of a city's houses, and there is still room for a base around them.
    int free = 0;
    for (int y = hq.cy - 14; y <= hq.cy + 14; ++y)
        for (int x = hq.cx - 14; x <= hq.cx + 14; ++x) {
            if (w.canPlace(0, BuildingType::Power, x, y) != Result::Ok) continue;
            ++free;
            for (const Site& s : gMap.sites) CHECK(distance(s.pos, {static_cast<float>(x) + 1, static_cast<float>(y) + 1}) >= s.radius() + 1);
        }
    CHECK(free > 60);
    CHECK(w.execute(0, placeAt(BuildingType::Hq, hq.cx + 6, hq.cy)) == Result::Invalid);
    CHECK(w.execute(0, placeAt(BuildingType::Count, hq.cx + 6, hq.cy)) == Result::Invalid);
    int far = 0;
    for (int x = 40; x < 60; ++x) far += w.execute(0, placeAt(BuildingType::Power, hq.cx + x, hq.cy)) == Result::TooFar;
    CHECK(far > 5);
}

void base_low_power_slows_production() {
    World w(gData, gMap, duel());
    const EntityId factory = give(w, 0, BuildingType::Factory);
    run(w, 1);
    CHECK(!w.player(0).lowPower());
    for (int i = 0; i < 2; ++i) give(w, 0, BuildingType::Research);
    run(w, 1);
    CHECK(w.player(0).lowPower());
    CHECK(w.execute(0, on(CommandType::Produce, factory, static_cast<uint8_t>(UnitType::Recon))) == Result::Ok);
    run(w, 10);  // enough at full power (9 s)
    CHECK(w.building(factory)->queue.size() == 1);
    run(w, 10);
    CHECK(w.building(factory)->queue.empty());
}

void base_production_cancel_sell_and_queue_limit() {
    World w(gData, gMap, duel());
    const EntityId barracks = give(w, 0, BuildingType::Barracks);
    const uint8_t rifle = static_cast<uint8_t>(UnitType::Rifle);
    const Money start = w.player(0).ledger.balance();
    for (int i = 0; i < 5; ++i) CHECK(w.execute(0, on(CommandType::Produce, barracks, rifle)) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Produce, barracks, rifle)) == Result::QueueFull);
    CHECK(w.player(0).ledger.balance() == start - 500 * kCredit);
    CHECK(w.execute(0, on(CommandType::CancelProduction, barracks, rifle)) == Result::Ok);
    CHECK(w.player(0).ledger.balance() == start - 400 * kCredit);
    CHECK(w.execute(0, on(CommandType::Sell, barracks)) == Result::Ok);
    CHECK(w.player(0).ledger.balance() == start + 250 * kCredit);  // queue refunded, half the building
    CHECK(!w.building(barracks));
    CHECK(w.execute(0, on(CommandType::Sell, barracks)) == Result::BadTarget);  // cannot be sold twice
    CHECK(w.execute(0, on(CommandType::Sell, find(w, 0, BuildingType::Hq)->id)) == Result::BadTarget);
}

void base_technology_unlocks_tanks() {
    Setup s = duel();
    s.startingFunds = 9000 * kCredit;
    World w(gData, gMap, s);
    for (int i = 0; i < 2; ++i) give(w, 0, BuildingType::Power);
    const EntityId factory = give(w, 0, BuildingType::Factory), lab = give(w, 0, BuildingType::Research);
    const Command tank = on(CommandType::Produce, factory, static_cast<uint8_t>(UnitType::Mbt));
    run(w, 1);
    CHECK(w.execute(0, tank) == Result::NeedsTech);
    CHECK(w.execute(0, on(CommandType::Research, lab)) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Research, lab)) == Result::Busy);
    run(w, 46);
    CHECK(w.player(0).tech == 2);
    for (const Building& b : w.buildings()) if (b.alive) CHECK(b.level == (b.owner == 0 ? 2 : 1));
    CHECK(w.canResearch(0) == Result::NoFunds);
    Command old = on(CommandType::Produce, factory, static_cast<uint8_t>(UnitType::Ifv));
    old.cx = 3;
    CHECK(w.execute(0, old) == Result::NeedsTech);
    old.cx = 1;
    const auto cash = w.player(0).ledger.balance();
    CHECK(w.execute(0, old) == Result::Ok);
    CHECK(w.building(factory)->queue.back().level == 1);
    CHECK(w.player(0).ledger.balance() == cash - gData[UnitType::Ifv].cost);
    CHECK(w.execute(0, on(CommandType::CancelProduction, factory, old.what)) == Result::Ok);
    CHECK(w.player(0).ledger.balance() == cash);
    CHECK(w.building(factory)->level == 2 && !w.building(factory)->upgrading());
    CHECK(w.execute(0, tank) == Result::Ok);
    run(w, 23);
    int tanks = 0;
    for (const Unit& u : w.units()) tanks += u.alive && u.owner == 0 && u.type == UnitType::Mbt;
    CHECK(tanks == 1);
}

// ---------------------------------------------------------------------------------------- authority

void security_forged_commands_are_refused() {
    World w(gData, gMap, duel());
    EntityId mine = 0, theirs = 0;
    for (const Unit& u : w.units()) (u.owner == 0 ? mine : theirs) = u.id;
    const Building* theirHq = find(w, 1, BuildingType::Hq);
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    CHECK(w.execute(0, unitsTo(CommandType::Move, {theirs}, at("riyadh"))) == Result::NotYours);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {0u, 0xFFFFFFFFu, 12345u}, at("riyadh"))) == Result::NotYours);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {mine}, {nan, 3})) == Result::Invalid);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {mine}, {inf, 3})) == Result::Invalid);
    CHECK(w.execute(0, unitsTo(CommandType::AttackMove, {mine}, {-1, 3})) == Result::Invalid);
    CHECK(w.execute(9, unitsTo(CommandType::Move, {mine}, at("riyadh"))) == Result::Invalid);
    CHECK(w.execute(0, on(CommandType::Sell, theirHq->id)) == Result::NotYours);
    CHECK(w.execute(0, on(CommandType::Produce, theirHq->id, 0)) == Result::NotYours);
    CHECK(w.execute(0, on(CommandType::Produce, find(w, 0, BuildingType::Hq)->id, 200)) == Result::Invalid);
    Command c = unitsTo(CommandType::Attack, {mine}, {});
    c.target = theirHq->id;
    CHECK(w.execute(0, c) == Result::NotVisible);  // no attacking what has not been scouted
    c.target = mine;
    CHECK(w.execute(0, c) == Result::BadTarget);
    CHECK(w.execute(0, on(static_cast<CommandType>(77), theirHq->id)) != Result::Ok);
    CHECK(w.player(0).ledger.balance() == 5000 * kCredit);
}

void security_stale_ids_do_not_reach_new_units() {
    World w(gData, gMap, duel());
    const EntityId old = w.spawnUnit(1, UnitType::Rifle, at("hail"));
    const EntityId killer = w.spawnUnit(0, UnitType::Mbt, at("hail") + Vec2{3, 0});
    run(w, 25);
    CHECK(!w.unit(old) && w.unit(killer));
    const EntityId fresh = w.spawnUnit(1, UnitType::Rifle, at("abha"));
    CHECK((fresh & 0xFFFF) == (old & 0xFFFF) && fresh != old);  // same slot, different id
    CHECK(!w.unit(old));
}

// ---------------------------------------------------------------------------------------- movement

void move_across_the_country_by_road() {
    World w(gData, gMap, duel());
    const EntityId id = w.spawnUnit(0, UnitType::Recon, at("riyadh"));
    CHECK(w.execute(0, unitsTo(CommandType::Move, {id}, at("jeddah"))) == Result::Ok);
    int onRoad = 0, ticks = 0;
    while (w.unit(id)->order.type != OrderType::Idle && ticks < 200 * kTicksPerSecond) {
        w.tick();
        ++ticks;
        const int c = gMap.index(w.unit(id)->pos);
        onRoad += gMap.road(c);
        if (!gMap.moveCost(MoveClass::Wheeled, c)) { CHECK(!"stood on impassable ground"); break; }
    }
    CHECK(distance(w.unit(id)->pos, at("jeddah")) < 2);
    CHECK(onRoad > ticks * 6 / 10);
    std::printf("    Riyadh to Jeddah in %.0f s, %d%% on roads\n", static_cast<float>(ticks) * kDt, onRoad * 100 / ticks);
}

void move_mountains_stop_vehicles_but_not_infantry() {
    int mountain = -1;
    for (int c = 0; c < static_cast<int>(gMap.cells.size()); ++c)
        if (gMap.terrain(c) == Terrain::Mountain && !gMap.road(c)) mountain = c;
    CHECK(mountain >= 0);
    CHECK(gMap.moveCost(MoveClass::Tracked, mountain) == 0 && gMap.moveCost(MoveClass::Wheeled, mountain) == 0);
    CHECK(gMap.moveCost(MoveClass::Foot, mountain) > 10);
}

void move_whole_map_search_is_quick() {
    const NavGrid nav(gMap);
    const auto t0 = std::chrono::steady_clock::now();
    FlowField f(nav, MoveClass::Foot, gMap.index(at("qurayyat")));
    CHECK(f.reach(gMap.index(at("najran"))));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("    %.1f ms\n", ms);
    CHECK(ms < 30);
    // Following the field reaches the goal and the cost never rises on the way.
    int c = gMap.index(at("najran")), steps = 0;
    while (c != f.goal() && steps < 5000) { const int n = f.next(c); if (n == c) break; c = n; ++steps; }
    CHECK(c == f.goal());
}

void move_large_group_arrives_without_overlap() {
    World w(gData, gMap, duel());
    std::vector<EntityId> ids;
    for (int i = 0; i < 40; ++i)
        ids.push_back(w.spawnUnit(0, i % 2 ? UnitType::Ifv : UnitType::Recon, at("riyadh") + Vec2{static_cast<float>(i % 8) - 4, static_cast<float>(i / 8) + 1}));
    const Vec2 goal = at("buraydah");
    CHECK(w.execute(0, unitsTo(CommandType::Move, ids, goal)) == Result::Ok);
    run(w, 60);
    int arrived = 0, overlapping = 0;
    for (EntityId a : ids) {
        arrived += distance(w.unit(a)->pos, goal) < 8;
        for (EntityId b : ids) overlapping += a < b && distance(w.unit(a)->pos, w.unit(b)->pos) < 0.5f;
    }
    CHECK(arrived == 40);
    CHECK(overlapping == 0);
}

void move_to_water_goes_to_the_shore() {
    World w(gData, gMap, duel());
    const EntityId id = w.spawnUnit(0, UnitType::Ifv, at("jeddah"));
    CHECK(w.execute(0, unitsTo(CommandType::Move, {id}, at("jeddah") + Vec2{-12, 0})) == Result::Ok);
    run(w, 20);
    CHECK(w.unit(id)->order.type == OrderType::Idle);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {id}, {60, 300})) == Result::Unreachable);  // middle of the Red Sea
}

// ---------------------------------------------------------------------------------------- combat

// Two forces attack-move into each other on open ground. Returns the winner's surviving share (negative: b won).
float battle(UnitType a, int na, UnitType b, int nb) {
    World w(gData, gMap, duel());
    const Vec2 field = at("hafar") + Vec2{-14, 14};
    std::vector<EntityId> A, B;
    for (int i = 0; i < na; ++i) A.push_back(w.spawnUnit(0, a, field + Vec2{-9, static_cast<float>(i) * 1.2f - static_cast<float>(na) * 0.6f}));
    for (int i = 0; i < nb; ++i) B.push_back(w.spawnUnit(1, b, field + Vec2{9, static_cast<float>(i) * 1.2f - static_cast<float>(nb) * 0.6f}));
    w.execute(0, unitsTo(CommandType::AttackMove, A, field));
    w.execute(1, unitsTo(CommandType::AttackMove, B, field));
    const auto left = [&](const std::vector<EntityId>& ids) { int n = 0; for (EntityId i : ids) n += w.unit(i) != nullptr; return n; };
    for (int s = 0; s < 120 && left(A) && left(B); ++s) run(w, 1);
    const int la = left(A), lb = left(B);
    return la && !lb ? static_cast<float>(la) / static_cast<float>(na) : lb && !la ? -static_cast<float>(lb) / static_cast<float>(nb) : 0;
}

void combat_every_unit_has_a_counter() {
    // Forces of equal cost.
    CHECK(battle(UnitType::AntiTank, 14, UnitType::Mbt, 3) > 0);
    CHECK(battle(UnitType::Mbt, 5, UnitType::Ifv, 9) > 0);
    CHECK(battle(UnitType::Ifv, 4, UnitType::AntiTank, 10) > 0);
    CHECK(battle(UnitType::Ifv, 4, UnitType::Recon, 7) > 0);
    CHECK(battle(UnitType::Rifle, 10, UnitType::AntiTank, 4) > 0);
}

void combat_ridge_blocks_direct_fire() {
    // Find a ridge: two reachable points five cells apart with higher ground between them.
    for (int y = 60; y < 340; ++y)
        for (int x = 20; x < 420; ++x) {
            const Vec2 a = gMap.centre(gMap.index(x, y)), b = a + Vec2{5, 0};
            const float ha = gMap.height(a), hb = gMap.height(b), mid = gMap.height(a + Vec2{2.5f, 0});
            if (mid < ha + 1.2f || mid < hb + 1.2f) continue;
            if (!gMap.moveCost(MoveClass::Foot, gMap.index(a)) || !gMap.moveCost(MoveClass::Foot, gMap.index(b))) continue;
            CHECK(!gMap.lineOfSight(a, 0.35f, b, 0.5f));
            World w(gData, gMap, duel());
            const EntityId shooter = w.spawnUnit(0, UnitType::AntiTank, a), target = w.spawnUnit(1, UnitType::AntiTank, b);
            run(w, 8);
            CHECK(w.unit(shooter) && w.unit(shooter)->hp == gData[UnitType::AntiTank].hp);
            CHECK(w.unit(target) && w.unit(target)->hp == gData[UnitType::AntiTank].hp);
            return;
        }
    CHECK(!"no ridge found on the map");
}

void combat_artillery_needs_a_spotter_and_has_a_minimum_range() {
    World w(gData, gMap, duel());
    const Vec2 p = at("hafar") + Vec2{-14, 14};
    const EntityId gun = w.spawnUnit(0, UnitType::Artillery, p);
    const EntityId far = w.spawnUnit(1, UnitType::AntiTank, p + Vec2{13, 0});
    run(w, 10);
    CHECK(w.unit(gun)->cooldown == 0);  // out of its own sight, so it never fired
    w.spawnUnit(0, UnitType::Rifle, p + Vec2{6, 0});
    run(w, 25);
    CHECK(!w.unit(far) || w.unit(far)->hp < gData[UnitType::AntiTank].hp);
    World c(gData, gMap, duel());
    const EntityId close = c.spawnUnit(0, UnitType::Artillery, p);
    c.spawnUnit(1, UnitType::Rifle, p + Vec2{3, 0});
    run(c, 5);
    CHECK(c.unit(close) && c.unit(close)->cooldown == 0);
}

void combat_turret_defends_only_with_power() {
    for (bool powered : {true, false}) {
        World w(gData, gMap, duel());
        const EntityId t = give(w, 0, BuildingType::Turret);
        if (!powered) for (int i = 0; i < 2; ++i) give(w, 0, BuildingType::Factory);
        sendStartingUnitsAway(w, 0);
        const EntityId e = w.spawnUnit(1, UnitType::Ifv, w.building(t)->pos + Vec2{0, 7});
        run(w, 14);
        if (powered) CHECK(!w.unit(e));
        else CHECK(w.unit(e) && w.unit(e)->hp == gData[UnitType::Ifv].hp);
    }
}

void combat_repair_centre_heals_for_money() {
    World w(gData, gMap, duel());
    const EntityId r = give(w, 0, BuildingType::Repair);
    const EntityId u = w.spawnUnit(0, UnitType::Ifv, w.building(r)->pos + Vec2{0, 3});
    const EntityId e = w.spawnUnit(1, UnitType::Ifv, w.building(r)->pos + Vec2{0, 7});
    run(w, 4);
    const float hurt = w.unit(u) ? w.unit(u)->hp : 0;
    CHECK(hurt > 0 && hurt < gData[UnitType::Ifv].hp);
    for (int i = 0; i < 6; ++i) w.spawnUnit(0, UnitType::Mbt, w.building(r)->pos + Vec2{static_cast<float>(i) - 3, 4});
    run(w, 40);
    CHECK(!w.unit(e));
    CHECK(w.unit(u) && w.unit(u)->hp == gData[UnitType::Ifv].hp);
    CHECK(w.player(0).ledger.total(LedgerReason::Repair) < 0);
}

// ---------------------------------------------------------------------------------------- territory and vision

void sites_change_hands_and_can_be_contested() {
    World w(gData, gMap, duel());
    const size_t hail = static_cast<size_t>(gMap.site("hail") - gMap.sites.data());
    CHECK(w.siteStates()[hail].owner == kNeutral);
    w.spawnUnit(0, UnitType::Rifle, at("hail"));
    run(w, 7);
    CHECK(w.siteStates()[hail].owner == kNeutral);
    run(w, 1.5f);
    CHECK(w.siteStates()[hail].owner == 0);
    run(w, 1);
    CHECK(w.player(0).incomePerSecond == 23 * kCredit);
    const size_t holy = static_cast<size_t>(gMap.site("makkah") - gMap.sites.data());
    CHECK(w.siteStates()[holy].owner == kNeutral);
}

void vision_hides_distant_enemies_and_remembers_ground() {
    World w(gData, gMap, duel());
    const Unit* enemy = nullptr;
    for (const Unit& u : w.units()) if (u.owner == 1) enemy = &u;
    CHECK(!w.sees(0, *enemy) && !w.sees(0, *find(w, 1, BuildingType::Hq)));
    CHECK(w.vision(0, at("abha")) == 0);
    const EntityId id = w.spawnUnit(0, UnitType::Recon, at("abha"));
    run(w, 1);
    CHECK(w.vision(0, at("abha")) == 2);
    w.execute(0, unitsTo(CommandType::Move, {id}, at("bisha")));
    run(w, 40);
    CHECK(w.vision(0, at("abha")) == 1);
}

// ---------------------------------------------------------------------------------------- plans

Stage stageTo(StageType t, Vec2 pos, bool clear = false, int hold = 0, EntityId target = 0) { Stage s; s.type = t; s.pos = pos; s.clear = clear; s.hold = static_cast<uint8_t>(hold); s.target = target; return s; }
Command planOf(std::vector<EntityId> ids, std::vector<Stage> stages, bool home = false) { Command c; c.type = CommandType::SetPlan; c.units = std::move(ids); c.stages = std::move(stages); c.what = home; return c; }
std::vector<EntityId> squad(World& w, PlayerId p, Vec2 pos, std::initializer_list<std::pair<UnitType, int>> kinds) {
    std::vector<EntityId> ids;
    for (const auto& [t, n] : kinds) for (int i = 0; i < n; ++i) { const int k = static_cast<int>(ids.size()); ids.push_back(w.spawnUnit(p, t, pos + Vec2{static_cast<float>(k % 6) - 2.5f, static_cast<float>(k / 6)})); }
    return ids;
}
Vec2 centreOf(const World& w, const std::vector<EntityId>& ids) { Vec2 c{}; float n = 0; for (EntityId id : ids) if (const Unit* u = w.unit(id)) { c = c + u->pos; ++n; } return c * (1 / std::max(1.0f, n)); }
int planNow(const World& w, EntityId id) { const Unit* u = w.unit(id); const Plan* p = u ? w.plan(u->plan) : nullptr; return p ? p->now : -1; }
// Runs until the plan of this unit has come to a stage, and says how many seconds that took; -1 if it never did.
float runTo(World& w, EntityId id, int stage, float most) {
    for (float t = 0; t < most; t += kDt) { if (planNow(w, id) == stage) return t; w.tick(); }
    return -1;
}

void rally_point_is_shared_by_many_buildings_and_aircraft_fly_there() {
    Setup s = duel();
    s.startingFunds = 50000 * kCredit;
    World w(gData, gMap, s);
    w.grant(0, 2);
    const EntityId barracks = give(w, 0, BuildingType::Barracks), factory = give(w, 0, BuildingType::Factory), base = give(w, 0, BuildingType::AirBase), power = give(w, 0, BuildingType::Power);
    give(w, 0, BuildingType::Power);
    sendStartingUnitsAway(w, 0);
    const Vec2 meet = find(w, 0, BuildingType::Hq)->pos + Vec2{-14, 10};
    Command c = on(CommandType::SetRally, 0);
    c.units = {barracks, factory, base, power};
    c.pos = meet;
    CHECK(w.execute(0, c) == Result::Ok);
    for (EntityId id : {barracks, factory, base}) CHECK(w.building(id)->hasRally && distance(w.building(id)->rally, meet) < 0.01f);
    CHECK(!w.building(power)->hasRally);
    CHECK(w.execute(1, c) == Result::NotYours);
    c.units = {power};
    CHECK(w.execute(0, c) == Result::BadTarget);
    CHECK(w.execute(0, on(CommandType::Produce, barracks, static_cast<uint8_t>(UnitType::Rifle))) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Produce, factory, static_cast<uint8_t>(UnitType::Recon))) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Produce, base, static_cast<uint8_t>(UnitType::Helicopter))) == Result::Ok);
    std::map<UnitType, EntityId> made;
    bool flew = false;
    for (int i = 0; i < 90 * kTicksPerSecond; ++i) {
        w.tick();
        for (const Event& e : w.events()) if (e.type == EventType::UnitBuilt && e.owner == 0) made[static_cast<UnitType>(e.what)] = e.id;
        if (made.count(UnitType::Helicopter)) { const Unit* u = w.unit(made[UnitType::Helicopter]); flew = flew || (u->aloft() && distance(u->pos, meet) < 3); }
    }
    CHECK(made.size() == 3 && flew);
    for (UnitType t : {UnitType::Rifle, UnitType::Recon}) CHECK(distance(w.unit(made[t])->pos, meet) < 4);
    // Moved in the middle of the match, and taken away again.
    c.units = {barracks, factory};
    c.pos = meet + Vec2{4, 4};
    CHECK(w.execute(0, c) == Result::Ok && distance(w.building(factory)->rally, c.pos) < 0.01f && distance(w.building(base)->rally, meet) < 0.01f);
    c.what = 1;
    CHECK(w.execute(0, c) == Result::Ok && !w.building(factory)->hasRally && w.building(base)->hasRally);
}

void plan_pause_deadline_and_rally_roundtrip() {
    World a(gData, gMap, duel()), b(gData, gMap, duel()), m(gData, gMap, duel());
    const EntityId barracks = give(a, 0, BuildingType::Barracks);
    const Vec2 dest = at("riyadh") + Vec2{0, 8};
    Command rally = unitsTo(CommandType::SetRally, {barracks}, dest);
    CHECK(a.execute(0, rally) == Result::Ok);
    rally.pos = at("makkah");
    CHECK(a.execute(0, rally) == Result::Invalid);
    a.grant(0, 2);
    CHECK(a.execute(0, on(CommandType::Upgrade, barracks)) == Result::Ok);
    const auto ids = squad(a, 0, dest, {{UnitType::Ifv, 3}});
    Stage slow = stageTo(StageType::Defend, dest, false, 18);
    slow.timeout = 1;
    slow.support = 3;
    CHECK(a.execute(0, planOf(ids, {slow, stageTo(StageType::Move, dest + Vec2{5, 0})})) == Result::Ok);
    run(a, 6);
    Command pause = on(CommandType::PausePlan, a.unit(ids[0])->plan, 1);
    CHECK(a.execute(1, pause) == Result::NotYours);
    CHECK(a.execute(0, pause) == Result::Ok);
    run(a, 70);
    AiPlayer x(1, Difficulty::Expert, 1), y(1, Difficulty::Easy, 3);
    std::string client;
    CHECK(loadBattle(saveBattle(a, x, ""), b, y, client));
    ViewWriter writer(0);
    ViewReader reader;
    m.mirror(0, [](const Command&) {});
    CHECK(reader.apply(writer.tick(b), m));
    for (const World* w : {&a, &b, &m}) {
        const Plan* g = w->plan(static_cast<uint16_t>(pause.target));
        CHECK(g && g->paused && g->now == 0 && g->stages[0].timeout == 1 && g->stages[0].support == 3);
        const Building* house = w->building(barracks);
        CHECK(house && house->level == 2 && house->hasRally && distance(house->rally, dest) < 0.1f);
    }
    pause.what = 0;
    CHECK(b.execute(0, pause) == Result::Ok);
    bool lost = false;
    for (int i = 0; i < 57 * kTicksPerSecond; ++i) {
        b.tick();
        for (const Event& e : b.events()) if (e.type == EventType::StageLost) { lost = true; CHECK(i >= 53 * kTicksPerSecond); }
    }
    CHECK(lost && !b.plans().empty() && b.plans().front().now >= 1);
    CHECK(b.execute(0, unitsTo(CommandType::Stop, ids, {})) == Result::Ok);
    run(b, 2);
    CHECK(b.plans().empty());
}

void plan_waits_for_allied_reinforcements() {
    Setup setup = duel();
    setup.startSites.push_back("hail");
    setup.teams = {0, 1, 0};
    World w(gData, gMap, setup);
    const Vec2 atPost = at("quwayiyah");
    const auto group = squad(w, 0, atPost, {{UnitType::Rifle, 3}});
    Stage wait = stageTo(StageType::Defend, atPost);
    wait.support = 2;
    CHECK(w.execute(0, planOf(group, {wait, stageTo(StageType::Move, atPost + Vec2{10, 0})})) == Result::Ok);
    w.spawnUnit(2, UnitType::Rifle, atPost + Vec2{2, 0});
    run(w, 12);
    CHECK(w.plans().size() == 1 && w.plans().front().now == 0);
    w.spawnUnit(2, UnitType::Rifle, atPost + Vec2{0, 2});
    run(w, 3);
    CHECK(!w.plans().empty() && w.plans().front().now == 1);
}

void expert_scouts_and_pays_for_expansion() {
    World w(gData, gMap, duel());
    AiPlayer expert(0, Difficulty::Expert, 37);
    give(w, 0, BuildingType::Barracks);
    const Money initial = w.player(0).ledger.balance();
    bool routed = false;
    for (int i = 0; i < 210 * kTicksPerSecond; ++i) {
        expert.tick(w);
        for (const Plan& p : w.plans()) routed |= p.owner == 0 && p.stages.size() == 2 && p.home;
        w.tick();
    }
    const Ledger& book = w.player(0).ledger;
    CHECK(routed && expert.accepted() > 0 && find(w, 0, BuildingType::Barracks)->hasRally);
    CHECK(book.total(LedgerReason::StartingFunds) == initial && book.total(LedgerReason::Reward) == 0);
    CHECK(book.total(LedgerReason::Construction) < 0 && book.total(LedgerReason::Production) < 0 && book.sumOfTotals() == book.balance());
}

void plan_goes_through_its_stages_and_comes_home() {
    World w(gData, gMap, duel());
    const Vec2 from = at("riyadh") + Vec2{0, 8};
    const std::vector<EntityId> ids = squad(w, 0, from, {{UnitType::Ifv, 4}, {UnitType::Rifle, 4}, {UnitType::Artillery, 1}, {UnitType::AntiAir, 1}});
    const Vec2 a = from + Vec2{-12, 8}, b = from + Vec2{-22, 2}, c = from + Vec2{-22, -10}, d = from + Vec2{-10, -14};
    CHECK(w.execute(0, planOf(ids, {stageTo(StageType::Move, a), stageTo(StageType::Defend, b, false, 2), stageTo(StageType::Recon, c), stageTo(StageType::Attack, d), stageTo(StageType::Move, a)}, true)) == Result::Ok);
    std::vector<int> done;
    int finished = 0;
    const Vec2 places[] = {a, b, c, d, a};
    float arrived = 0, left = 0;
    for (int i = 0; i < 400 * kTicksPerSecond && !finished; ++i) {
        w.tick();
        const Plan* p = w.plan(w.unit(ids[0])->plan);
        if (p && p->now == 1 && p->met && arrived <= 0) arrived = w.seconds();
        for (const Event& e : w.events()) {
            if (e.type == EventType::StageDone) { done.push_back(e.what); CHECK(distance(centreOf(w, ids), places[e.what]) < 7); if (e.what == 1) left = w.seconds(); }
            finished += e.type == EventType::PlanDone;
        }
    }
    CHECK((done == std::vector<int>{0, 1, 2, 3, 4}) && finished == 1);
    CHECK(left - arrived > 19 && left - arrived < 24);  // twenty seconds on guard
    CHECK(w.plans().empty() && w.unit(ids[0])->plan == 0);
    CHECK(distance(centreOf(w, ids), find(w, 0, BuildingType::Hq)->pos) < 9);
}

void plan_waits_until_the_target_is_destroyed() {
    World w(gData, gMap, duel());
    const Vec2 post = at("riyadh") + Vec2{-30, 10};
    const EntityId target = w.spawnBuilding(1, BuildingType::Barracks, static_cast<int>(post.x), static_cast<int>(post.y), true);
    const std::vector<EntityId> ids = squad(w, 0, post + Vec2{12, 0}, {{UnitType::Mbt, 4}, {UnitType::Ifv, 3}});
    run(w, 1);
    const Vec2 next = post + Vec2{12, 8};
    CHECK(w.execute(0, planOf(ids, {stageTo(StageType::Attack, w.building(target)->pos, false, 0, target), stageTo(StageType::Move, next)})) == Result::Ok);
    bool early = false;
    float fell = -1, on = -1;
    for (int i = 0; i < 200 * kTicksPerSecond && on < 0; ++i) {
        w.tick();
        if (!w.building(target) && fell < 0) fell = w.seconds();
        if (planNow(w, ids[0]) == 1) { on = w.seconds(); early = w.building(target) != nullptr; }
    }
    CHECK(fell > 0 && on >= fell && on - fell < 3 && !early);
    run(w, 30);
    CHECK(distance(centreOf(w, ids), next) < 4);
    const Plan* p = w.plan(w.unit(ids[0])->plan);
    CHECK(p && p->now == 2);  // holds the last place
    // A place is attacked until nobody hostile is left there.
    const std::vector<EntityId> few = squad(w, 1, post + Vec2{0, 3}, {{UnitType::Rifle, 3}, {UnitType::Tanker, 1}});
    CHECK(w.execute(0, planOf(ids, {stageTo(StageType::Attack, post + Vec2{0, 3}), stageTo(StageType::Move, next)})) == Result::Ok);
    CHECK(runTo(w, ids[0], 1, 120) > 0);
    for (EntityId id : few) CHECK(!w.unit(id));
}

void plan_is_not_stopped_by_one_small_enemy() {
    World w(gData, gMap, duel());
    const Vec2 from = at("riyadh") + Vec2{0, 8}, goal = from + Vec2{-34, 6};
    const std::vector<EntityId> ids = squad(w, 0, from, {{UnitType::Mbt, 6}, {UnitType::Ifv, 6}});
    const EntityId lone = w.spawnUnit(1, UnitType::Rifle, from + Vec2{-17, 3});
    CHECK(w.execute(0, planOf(ids, {stageTo(StageType::Move, goal)})) == Result::Ok);
    int most = 0;
    float took = -1;
    for (int i = 0; i < 90 * kTicksPerSecond && took < 0; ++i) {
        w.tick();
        int fighting = 0;
        for (EntityId id : ids) fighting += w.unit(id) && w.unit(id)->duty == Duty::Fight;
        most = std::max(most, fighting);
        if (planNow(w, ids[0]) == 1) took = w.seconds();
    }
    CHECK(!w.unit(lone));              // answered
    CHECK(most >= 1 && most <= 3);     // by as many as it takes
    CHECK(took > 0 && took < 40);      // and the others went on
    run(w, 15);
    for (EntityId id : ids) CHECK(w.unit(id) && distance(w.unit(id)->pos, goal) < 7);  // whoever fought came after them

    // A real force on the way is another matter: the group fights it, then goes on.
    const std::vector<EntityId> foe = squad(w, 1, from + Vec2{-17, 3}, {{UnitType::Ifv, 4}, {UnitType::AntiTank, 2}});
    CHECK(w.execute(0, planOf(ids, {stageTo(StageType::Move, from)})) == Result::Ok);
    CHECK(runTo(w, ids[0], 1, 150) > 0 || runTo(w, ids[5], 1, 1) >= 0);
    int left = 0;
    for (EntityId id : foe) left += w.unit(id) != nullptr;
    CHECK(left == 0);
}

void plan_defenders_answer_and_return_to_their_post() {
    World w(gData, gMap, duel());
    const Vec2 post = at("riyadh") + Vec2{-20, 14};
    const std::vector<EntityId> ids = squad(w, 0, post, {{UnitType::Mbt, 3}, {UnitType::Ifv, 3}, {UnitType::AntiAir, 1}});
    CHECK(w.execute(0, planOf(ids, {stageTo(StageType::Defend, post)})) == Result::Ok);
    run(w, 10);
    CHECK(planNow(w, ids[0]) == 1);  // nothing after it: they stay
    const std::vector<EntityId> foe = squad(w, 1, post + Vec2{-11, 0}, {{UnitType::Ifv, 2}});
    run(w, 45);
    for (EntityId id : foe) CHECK(!w.unit(id));
    for (EntityId id : ids) CHECK(w.unit(id) && distance(w.unit(id)->pos, post) < 6);
    CHECK(planNow(w, ids[0]) == 1);
}

void plan_can_be_changed_and_called_off_and_groups_are_separate() {
    World w(gData, gMap, duel());
    const Vec2 from = at("riyadh") + Vec2{0, 8};
    const std::vector<EntityId> a = squad(w, 0, from, {{UnitType::Ifv, 4}}), b = squad(w, 0, from + Vec2{0, 4}, {{UnitType::Ifv, 4}});
    const Stage one = stageTo(StageType::Move, from + Vec2{-12, 6}), two = stageTo(StageType::Move, from + Vec2{-24, 6}), other = stageTo(StageType::Move, from + Vec2{-12, 14});
    CHECK(w.execute(0, planOf(a, {one, two})) == Result::Ok);
    CHECK(w.execute(0, planOf(b, {other})) == Result::Ok);
    CHECK(w.plans().size() == 2 && w.unit(a[0])->plan != w.unit(b[0])->plan);
    CHECK(runTo(w, a[0], 1, 60) > 0);
    const uint16_t id = w.unit(a[0])->plan;
    CHECK(w.execute(0, planOf(a, {one, two, other})) == Result::Ok);  // one more stage: goes on where it is
    CHECK(w.unit(a[0])->plan == id && planNow(w, a[0]) == 1);
    Command c = planOf(a, {one, other});                              // the present stage changed: begins the new one
    c.cx = 1;
    CHECK(w.execute(0, c) == Result::Ok);
    CHECK(w.unit(a[0])->plan == id && planNow(w, a[0]) == 1 && distance(w.unit(a[0])->hub, other.pos) < 1);
    CHECK(runTo(w, a[0], 2, 60) > 0);
    CHECK(w.execute(0, planOf(a, {one, other, two})) == Result::Ok);  // added after the end
    CHECK(planNow(w, a[0]) == 2);
    CHECK(runTo(w, a[0], 3, 60) > 0);
    // An ordinary order takes one of them out, Stop ends the plan of the others.
    CHECK(w.execute(0, unitsTo(CommandType::Move, {a[0]}, from)) == Result::Ok);
    CHECK(w.unit(a[0])->plan == 0 && w.unit(a[1])->plan == id);
    CHECK(w.execute(0, unitsTo(CommandType::Stop, a, {})) == Result::Ok);
    run(w, 2);
    CHECK(!w.plan(id) && w.unit(b[0])->plan != 0);
}

void plan_brings_aircraft_over_the_troops() {
    Setup s = duel();
    s.startingFunds = 50000 * kCredit;
    World w(gData, gMap, s);
    w.grant(0, 2);
    const EntityId base = give(w, 0, BuildingType::AirBase);
    give(w, 0, BuildingType::Power);
    std::vector<EntityId> planes;
    for (UnitType t : {UnitType::Helicopter, UnitType::Helicopter}) {
        CHECK(w.execute(0, on(CommandType::Produce, base, static_cast<uint8_t>(t))) == Result::Ok);
        for (int i = 0; i < 60 * kTicksPerSecond && planes.size() < (planes.empty() ? 1u : 2u); ++i) { w.tick(); bool made = false; for (const Event& e : w.events()) if (e.type == EventType::UnitBuilt && e.owner == 0) { planes.push_back(e.id); made = true; } if (made) break; }
    }
    CHECK(planes.size() == 2);
    const Vec2 post = at("riyadh") + Vec2{-32, 10};
    const EntityId target = w.spawnBuilding(1, BuildingType::Factory, static_cast<int>(post.x), static_cast<int>(post.y), true);
    std::vector<EntityId> ids = squad(w, 0, at("riyadh") + Vec2{-8, 10}, {{UnitType::Ifv, 4}});
    const EntityId scout = w.spawnUnit(0, UnitType::Recon, post + Vec2{8, 0});
    run(w, 1);
    ids.insert(ids.end(), planes.begin(), planes.end());
    CHECK(w.execute(0, planOf(ids, {stageTo(StageType::Attack, w.building(target)->pos, false, 0, target)}, true)) == Result::Ok);
    w.execute(0, unitsTo(CommandType::Move, {scout}, post + Vec2{9, 0}));
    int shots = 0;
    bool home = false;
    for (int i = 0; i < 240 * kTicksPerSecond && !home; ++i) {
        w.tick();
        for (const Event& e : w.events()) { shots += e.type == EventType::Shot && (e.id == planes[0] || e.id == planes[1]); home = home || e.type == EventType::PlanDone; }
    }
    CHECK(shots > 3 && home && !w.building(target));
    run(w, 40);
    for (EntityId id : planes) CHECK(w.unit(id) && w.unit(id)->flight == Flight::Parked);

    // On their own they carry out a plan as well.
    CHECK(w.execute(0, planOf(planes, {stageTo(StageType::Recon, post), stageTo(StageType::Move, post + Vec2{10, -12})}, true)) == Result::Ok);
    home = false;
    for (int i = 0; i < 200 * kTicksPerSecond && !home; ++i) { w.tick(); for (const Event& e : w.events()) home = home || e.type == EventType::PlanDone; }
    CHECK(home);
}

void plan_forged_ones_are_refused() {
    World w(gData, gMap, duel());
    std::vector<EntityId> mine, theirs;
    for (const Unit& u : w.units()) (u.owner == 0 ? mine : theirs).push_back(u.id);
    const Vec2 ok = at("riyadh") + Vec2{-8, 8};
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(w.execute(0, planOf(theirs, {stageTo(StageType::Move, ok)})) == Result::NotYours);
    CHECK(w.execute(0, planOf(mine, {})) == Result::Invalid);
    CHECK(w.execute(0, planOf(mine, std::vector<Stage>(World::kStagesMax + 1, stageTo(StageType::Move, ok)))) == Result::Invalid);
    CHECK(w.execute(0, planOf(mine, {stageTo(StageType::Move, {nan, 3})})) == Result::Invalid);
    CHECK(w.execute(0, planOf(mine, {stageTo(StageType::Move, {-4, 3})})) == Result::Invalid);
    CHECK(w.execute(0, planOf(mine, {stageTo(static_cast<StageType>(9), ok)})) == Result::Invalid);
    CHECK(w.execute(0, planOf(mine, {stageTo(StageType::Defend, ok, false, 200)})) == Result::Invalid);
    const EntityId far = find(w, 1, BuildingType::Hq)->id;
    CHECK(w.execute(0, planOf(mine, {stageTo(StageType::Attack, at("tabuk"), false, 0, far)})) == Result::NotVisible);
    CHECK(w.execute(0, planOf(mine, {stageTo(StageType::Attack, ok, false, 0, mine[0])})) == Result::BadTarget);
    CHECK(w.plans().empty());
    // A message with too many stages does not pass the door.
    Command c = planOf(mine, std::vector<Stage>(World::kStagesMax + 1, stageTo(StageType::Move, ok)));
    Archive out;
    net::io(out, c);
    Archive in(out.bytes());
    Command back;
    net::io(in, back);
    CHECK(!in.ok());
    c.stages.resize(3);
    Archive out2;
    net::io(out2, c);
    Archive in2(out2.bytes());
    net::io(in2, back);
    CHECK(in2.finished() && back.stages.size() == 3 && back.stages[0] == c.stages[0]);
}

void plan_saved_half_way_goes_on_exactly_and_shows_only_to_its_owner() {
    World a(gData, gMap, duel()), b(gData, gMap, duel());
    const Vec2 from = at("riyadh") + Vec2{0, 8};
    const std::vector<EntityId> ids = squad(a, 0, from, {{UnitType::Ifv, 5}, {UnitType::Artillery, 1}});
    squad(a, 1, from + Vec2{-24, 6}, {{UnitType::Ifv, 3}});
    CHECK(a.execute(0, planOf(ids, {stageTo(StageType::Move, from + Vec2{-10, 6}), stageTo(StageType::Attack, from + Vec2{-24, 6}), stageTo(StageType::Defend, from, false, 1)}, true)) == Result::Ok);
    CHECK(runTo(a, ids[0], 1, 60) > 0);
    run(a, 4);
    AiPlayer x(1, Difficulty::Easy, 1), y(1, Difficulty::Easy, 1);
    std::string client;
    CHECK(loadBattle(saveBattle(a, x, ""), b, y, client));
    CHECK(b.hash() == a.hash() && b.plans().size() == 1 && b.plans()[0].stages.size() == 3);
    bool same = true;
    for (int i = 0; i < 120 * kTicksPerSecond && same; ++i) { a.tick(); b.tick(); same = a.hash() == b.hash(); }
    CHECK(same);

    // Over the wire: the owner sees the plan and what his units do for it, the other player nothing of it.
    World w(gData, gMap, duel()), mine(gData, gMap, duel()), theirs(gData, gMap, duel());
    mine.mirror(0, [](const Command&) {});
    theirs.mirror(1, [](const Command&) {});
    ViewWriter toMe(0), toThem(1);
    ViewReader me, them;
    const std::vector<EntityId> group = squad(w, 0, from, {{UnitType::Ifv, 4}});
    CHECK(w.execute(0, planOf(group, {stageTo(StageType::Move, from + Vec2{-10, 6}), stageTo(StageType::Recon, from)})) == Result::Ok);
    bool told = false;
    for (int i = 0; i < 40 * kTicksPerSecond; ++i) {
        w.tick();
        CHECK(me.apply(toMe.tick(w), mine) && them.apply(toThem.tick(w), theirs));
        for (const Event& e : theirs.events()) CHECK(e.type != EventType::StageDone);
        for (const Event& e : mine.events()) told = told || e.type == EventType::StageDone;
        CHECK(theirs.plans().empty());
    }
    CHECK(told && mine.plans().size() == 1 && mine.plans()[0].stages.size() == 2 && mine.plans()[0].now == w.plans()[0].now);
    CHECK(mine.unit(group[0])->plan == w.unit(group[0])->plan && mine.unit(group[0])->duty == w.unit(group[0])->duty);
    w.execute(0, unitsTo(CommandType::Stop, group, {}));
    for (int i = 0; i < 40; ++i) { w.tick(); CHECK(me.apply(toMe.tick(w), mine)); }
    CHECK(mine.plans().empty());
}

void plan_many_groups_in_a_large_battle_fit_the_tick_budget() {
    Setup s = duel();
    s.startingFunds = 200000 * kCredit;
    World w(gData, gMap, s);
    std::vector<std::vector<EntityId>> groups[2];
    const Vec2 field = at("buraydah");
    for (int side = 0; side < 2; ++side)
        for (int g = 0; g < 4; ++g) {
            const Vec2 from = (side ? at("hail") : at("riyadh")) + Vec2{static_cast<float>(g * 7) - 10, side ? -6.0f : 5.0f};
            groups[side].push_back(squad(w, static_cast<PlayerId>(side), from, {{UnitType::Mbt, 7}, {UnitType::Ifv, 7}, {UnitType::Rifle, 6}, {UnitType::AntiTank, 3}, {UnitType::Artillery, 3}, {UnitType::AntiAir, 2}}));
            const float off = static_cast<float>(g) * 5 - 7;
            CHECK(w.execute(static_cast<PlayerId>(side), planOf(groups[side].back(), {stageTo(StageType::Move, field + Vec2{off, side ? -16.0f : 16.0f}), stageTo(StageType::Attack, field + Vec2{off, 0}), stageTo(StageType::Defend, field + Vec2{off, 0}, false, 2), stageTo(StageType::Attack, field + Vec2{off, side ? 14.0f : -14.0f}), stageTo(StageType::Recon, field)}, true)) == Result::Ok);
        }
    std::vector<double> ms;
    int done = 0, killed = 0;
    for (int i = 0; i < 240 * kTicksPerSecond; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        w.tick();
        ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        for (const Event& e : w.events()) { done += e.type == EventType::StageDone; killed += e.type == EventType::UnitDied; }
    }
    std::sort(ms.begin(), ms.end());
    double mean = 0;
    for (double m : ms) mean += m / static_cast<double>(ms.size());
    std::printf("    224 units in 8 plans: %d stages done, %d units lost, mean %.2f ms, 99th percentile %.2f ms, worst %.2f ms (budget 50 ms)\n", done, killed, mean, ms[ms.size() * 99 / 100], ms.back());
    CHECK(done >= 8 && killed > 40);
    CHECK(ms[ms.size() * 99 / 100] < 25);
    // Nobody stands about with work left to do: whoever is under a plan has a duty.
    for (const Unit& u : w.units()) if (u.alive && u.plan) CHECK(u.duty != Duty::None && w.plan(u.plan) && w.plan(u.plan)->owner == u.owner);
}

// ---------------------------------------------------------------------------------------- matches

void victory_when_headquarters_falls() {
    World w(gData, gMap, duel());
    const Building hq = *find(w, 1, BuildingType::Hq);
    std::vector<EntityId> ids;
    for (int i = 0; i < 16; ++i) ids.push_back(w.spawnUnit(0, UnitType::Mbt, hq.pos + Vec2{static_cast<float>(i % 8) * 1.2f - 4, 5.0f + static_cast<float>(i / 8) * 1.3f}));
    run(w, 1);
    Command c = unitsTo(CommandType::Attack, ids, {});
    c.target = hq.id;
    CHECK(w.execute(0, c) == Result::Ok);
    for (int i = 0; i < 60 && !w.over(); ++i) run(w, 1);
    CHECK(w.over() && w.winner() == 0 && w.player(1).defeated);
    CHECK(w.execute(0, c) == Result::GameOver);
    const uint64_t h = w.hash();
    run(w, 2);
    CHECK(w.hash() == h);  // nothing moves after the end
}

struct MatchResult { bool over; PlayerId winner; float minutes; double worstMs, meanMs; int peak; };
struct Sample { long long income[2] = {}, oil[2] = {}; int sites[2] = {}, kills[2] = {}, plant[2][4] = {}, tech[2] = {}, raised[2] = {}; };  // plant: refineries, stations, extractors, tankers; raised: levels its buildings have gained; state of both sides at one moment
MatchResult play(uint64_t seed, Difficulty a, Difficulty b, float minutes, bool verbose, const std::vector<std::string>& cities = {}, std::vector<Sample>* every5 = nullptr) {
    Setup setup = duel(seed);
    if (cities.size() == 2) setup.startSites = cities;
    World w(gData, gMap, setup);
    // Keep the old benchmark argument 3 for an idle seat.
    const auto level = [](Difficulty d) { return static_cast<int>(d) == 4 ? Difficulty::Expert : std::min(d, Difficulty::Hard); };
    AiPlayer ai0(0, level(a), seed * 2 + 1), ai1(1, level(b), seed * 2 + 2);
    MatchResult r{};
    double total = 0;
    const int ticks = static_cast<int>(minutes * 60 * kTicksPerSecond);
    int i = 0;
    AiPlayer::Plan last[2] = {};
    int built[2] = {}, lost[2] = {}, bombs[2] = {}, razedByAir[2] = {}, sams[2] = {}, bases[2] = {};  // aircraft and air defence
    std::set<EntityId> struck;
    for (; i < ticks && !w.over(); ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        if (static_cast<int>(a) != 3) ai0.tick(w);
        if (static_cast<int>(b) != 3) ai1.tick(w);
        w.tick();
        for (const Event& e : w.events()) {
            if (e.type == EventType::UnitBuilt && gData.units[e.what].flies()) ++built[e.owner];
            if (e.type == EventType::UnitDied && gData.units[e.what].flies()) ++lost[e.owner];
            if (e.type == EventType::Shot && e.warhead == Warhead::Bomb) ++bombs[e.owner];
            if (e.type == EventType::Impact && e.warhead == Warhead::Bomb) struck.insert(e.id);
            if (e.type == EventType::BuildingDestroyed && struck.count(e.id)) ++razedByAir[1 - e.owner];
            if (e.type == EventType::BuildingDone && static_cast<BuildingType>(e.what) == BuildingType::Sam) ++sams[e.owner];
            if (e.type == EventType::BuildingDone && static_cast<BuildingType>(e.what) == BuildingType::AirBase) ++bases[e.owner];
        }
        for (int p = 0; verbose && p < 2; ++p) {
            const AiPlayer& ai = p ? ai1 : ai0;
            if (ai.plan() == last[p]) continue;
            last[p] = ai.plan();
            const Site* nearest = nullptr;
            for (const Site& s : gMap.sites) if (!nearest || distance(s.pos, ai.target()) < distance(nearest->pos, ai.target())) nearest = &s;
            const char* names[] = {"gather", "stage", "ASSAULT", "fall back"};
            std::printf("      %5.1fm P%d %-9s %2zu units, target near %s\n", w.seconds() / 60, p, names[static_cast<int>(ai.plan())], ai.strikeSize(), nearest->id.c_str());
        }
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        total += ms;
        if (every5 && i && i % (5 * 60 * kTicksPerSecond) == 0) {
            Sample s;
            for (PlayerId p = 0; p < 2; ++p) {
                s.income[p] = static_cast<long long>(w.player(p).incomePerSecond / kCredit);
                s.oil[p] = static_cast<long long>(w.player(p).oilPerSecond / kCredit);
                s.kills[p] = w.player(p).stats.unitsKilled;
                for (const SiteState& state : w.siteStates()) s.sites[p] += state.owner == p;
                s.tech[p] = w.player(p).tech;
                for (const Building& b : w.buildings()) if (b.alive && b.owner == p) s.raised[p] += b.level - gData[b.type].level;
                s.plant[p][0] = w.count(p, BuildingType::Refinery, false);
                s.plant[p][1] = w.count(p, BuildingType::OilPump, false);
                for (const Unit& u : w.units()) if (u.alive && u.owner == p) { s.plant[p][2] += u.type == UnitType::Extractor; s.plant[p][3] += u.type == UnitType::Tanker; }
            }
            every5->push_back(s);
        }
        r.worstMs = std::max(r.worstMs, ms);
        int alive = 0;
        for (const Unit& u : w.units()) alive += u.alive;
        r.peak = std::max(r.peak, alive);
        for (PlayerId p = 0; p < 2; ++p)
            if (w.player(p).ledger.balance() < 0 || w.player(p).ledger.sumOfTotals() != w.player(p).ledger.balance()) { CHECK(!"books do not balance"); return r; }
        if (verbose && i % (60 * kTicksPerSecond) == 0) {
            std::printf("%4.0fm", w.seconds() / 60);
            for (PlayerId p = 0; p < 2; ++p) {
                const Player& pl = w.player(p);
                int n = 0, sites = 0, blds = 0;
                int foot = 0, wheels = 0, air = 0, sea = 0;
                for (const Unit& u : w.units()) {
                    if (!u.alive || u.owner != p) continue;
                    ++n;
                    const UnitDef& d = gData[u.type];
                    ++(d.flies() ? air : d.floats() ? sea : d.armor == Armor::Infantry ? foot : wheels);
                }
                for (const Building& bl : w.buildings()) blds += bl.alive && bl.owner == p;
                for (const SiteState& s : w.siteStates()) sites += s.owner == p;
                std::printf(" | P%d MC%6lld +%3lld-%2lld units%3d (foot%2d wheels%2d air%2d sea%2d ready%2zu) bld%2d sites%2d T%d K%3d plan%d", p, static_cast<long long>(pl.ledger.balance() / kCredit),
                            static_cast<long long>(pl.incomePerSecond / kCredit), static_cast<long long>(pl.upkeepPerSecond / kCredit), n, foot, wheels, air, sea, (p ? ai1 : ai0).waiting(w), blds, sites, pl.tech,
                            pl.stats.unitsKilled, static_cast<int>((p ? ai1 : ai0).plan()));
            }
            std::printf("\n");
        }
    }
    r.over = w.over();
    r.winner = w.winner();
    r.minutes = w.seconds() / 60;
    r.meanMs = total / std::max(1, i);
    for (int p = 0; verbose && p < 2; ++p) std::printf("AIR P%d: bases %d, aircraft built %d lost %d, bombs %d, buildings lost after bombing %d, missile sites %d\n", p, bases[p], built[p], lost[p], bombs[p], razedByAir[p], sams[p]);
    if (verbose) std::printf("commands ok/refused: P0 %d/%d  P1 %d/%d\n", ai0.accepted(), ai0.rejected(), ai1.accepted(), ai1.rejected());
    return r;
}

void ai_builds_expands_and_fights() {
    World w(gData, gMap, duel(5));
    AiPlayer a(0, Difficulty::Normal, 1), b(1, Difficulty::Normal, 2);
    int kills = 0;
    for (int i = 0; i < 12 * 60 * kTicksPerSecond && !w.over(); ++i) { a.tick(w); b.tick(w); w.tick(); }
    for (PlayerId p = 0; p < 2; ++p) {
        CHECK(w.player(p).stats.buildingsBuilt >= 5);
        CHECK(w.player(p).stats.sitesTaken >= 4);
        CHECK(w.player(p).stats.unitsBuilt >= 15);
        kills += w.player(p).stats.unitsKilled;
    }
    CHECK(kills > 5);
}

void ai_drives_a_lone_raider_out_of_its_city() {
    World w(gData, gMap, duel(5));
    AiPlayer ai(1, Difficulty::Easy, 3);
    for (int i = 0; i < 200 * kTicksPerSecond; ++i) { ai.tick(w); w.tick(); }
    const EntityId raider = w.spawnUnit(0, UnitType::Recon, at("tabuk"));
    for (int i = 0; i < 40 * kTicksPerSecond; ++i) { ai.tick(w); w.tick(); }
    const Unit* u = w.unit(raider);
    CHECK(!u || u->hp < gData[UnitType::Recon].hp * 0.5f);
    for (size_t i = 0; i < gMap.sites.size(); ++i) if (gMap.sites[i].id == "tabuk") CHECK(w.siteStates()[i].owner == 1);
}

void ai_is_deterministic() {
    uint64_t h[3];
    for (int k = 0; k < 3; ++k) {
        const uint64_t seed = k == 2 ? 8 : 7;
        World w(gData, gMap, duel(seed));
        AiPlayer a(0, Difficulty::Hard, seed), b(1, Difficulty::Hard, seed + 1);
        for (int i = 0; i < 5 * 60 * kTicksPerSecond; ++i) { a.tick(w); b.tick(w); w.tick(); }
        h[k] = w.hash();
    }
    CHECK(h[0] == h[1]);
    CHECK(h[0] != h[2]);
}

void performance_240_units_fit_the_tick_budget() {
    Setup s = duel();
    s.startingFunds = 100000 * kCredit;
    World w(gData, gMap, s);
    std::vector<EntityId> A, B;
    for (int i = 0; i < 120; ++i) {
        const UnitType t = static_cast<UnitType>(i % kUnitTypes);
        A.push_back(w.spawnUnit(0, t, at("riyadh") + Vec2{static_cast<float>(i % 12) - 6, static_cast<float>(i / 12) + 4}));
        B.push_back(w.spawnUnit(1, t, at("hail") + Vec2{static_cast<float>(i % 12) - 6, static_cast<float>(i / 12) - 4}));
    }
    w.execute(0, unitsTo(CommandType::AttackMove, A, at("buraydah")));
    w.execute(1, unitsTo(CommandType::AttackMove, B, at("buraydah")));
    std::vector<double> ms;
    for (int i = 0; i < 60 * kTicksPerSecond; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        w.tick();
        ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    }
    std::sort(ms.begin(), ms.end());
    double mean = 0;
    for (double m : ms) mean += m / static_cast<double>(ms.size());
    std::printf("    mean %.2f ms, 99th percentile %.2f ms, worst %.2f ms (budget 50 ms)\n", mean, ms[ms.size() * 99 / 100], ms.back());
    CHECK(ms[ms.size() * 99 / 100] < 25);
}

// ---------------------------------------------------------------------------------------- oil

const Well& nearestWell(Vec2 to, size_t skip = 0) {
    std::vector<const Well*> k;
    for (const Well& x : gMap.wells) k.push_back(&x);
    std::sort(k.begin(), k.end(), [&](const Well* a, const Well* b) { return distance(a->pos(), to) < distance(b->pos(), to); });
    return *k[skip];
}

void oil_wells_stand_on_real_fields_and_can_be_reached() {
    const auto cellOf = [](double lat, double lon) {
        return Vec2{static_cast<float>((lon - gMap.lon0) / (gMap.lon1 - gMap.lon0) * gMap.w), static_cast<float>((gMap.latTop - lat) / (gMap.latTop - gMap.latBottom) * gMap.h)};
    };
    const std::pair<const char*, Vec2> real[] = {{"ghawar", cellOf(25.213, 49.2558)}, {"khurais", cellOf(25.0694, 48.195)}, {"abqaiq", cellOf(26.1687, 49.7841)}, {"shaybah", cellOf(22.5104, 53.952)}, {"midyan", cellOf(28.1693, 34.8673)}, {"jalamid", cellOf(31.3912, 40.0981)}, {"shaur", cellOf(27.5144, 35.5100)}};
    for (const auto& [id, pos] : real) {
        const OilField* f = gMap.field(id);
        CHECK(f != nullptr);
        float nearest = 1e9f, furthest = 0;
        for (const Well& k : gMap.wells)
            if (f && &gMap.fields[static_cast<size_t>(k.field)] == f) { nearest = std::min(nearest, distance(k.pos(), pos)); furthest = std::max(furthest, distance(k.pos(), pos)); }
        CHECK(nearest < 10 && furthest < 19);  // Shaur lies offshore, its closest well stands on the coast
    }
    CHECK(gMap.fields.size() == 13 && gMap.wells.size() >= 40);
    const int mainland = gMap.region(MoveClass::Wheeled, gMap.index(at("riyadh")));
    for (const Well& k : gMap.wells) {
        CHECK(gMap.region(MoveClass::Wheeled, gMap.index(k.cx, k.cy)) == mainland);
        for (const Site& s : gMap.sites) CHECK(distance(s.pos, k.pos()) > 4);
        for (const Well& o : gMap.wells) CHECK(&o == &k || distance(o.pos(), k.pos()) >= 5);
        CHECK(gMap.wellAt(k.cx, k.cy) >= 0 && gMap.wellAt(k.cx + 1, k.cy) < 0);
    }
    std::string bad = gOil;
    bad.replace(bad.find(",307,"), 5, ",907,");
    CHECK(!Map{}.load(gMapBytes, gSites, bad).empty());
}

// ---------------------------------------------------------------- saving

void a_loaded_battle_goes_on_exactly_as_it_would_have() {
    for (int minutes : {1, 9}) {
        World a(gData, gMap, duel());
        AiPlayer x(0, Difficulty::Hard, 5), y(1, Difficulty::Normal, 6);
        const auto play = [](World& w, AiPlayer& p, AiPlayer& q, int seconds) { for (int i = 0; i < seconds * kTicksPerSecond; ++i) { p.tick(w); q.tick(w); w.tick(); } };
        play(a, x, y, minutes * 60);
        // Two files, because one holds a single opponent; the world is the same in both.
        const std::string one = saveBattle(a, x, "camera"), two = saveBattle(a, y, "");
        World b(gData, gMap, duel()), spare(gData, gMap, duel());
        AiPlayer u(0, Difficulty::Easy, 1), v(1, Difficulty::Easy, 1);
        std::string client;
        CHECK(loadBattle(one, b, u, client) && client == "camera");
        CHECK(loadBattle(two, spare, v, client) && client.empty());
        CHECK(a.hash() == b.hash());
        CHECK(saveBattle(b, u, "camera") == one);  // nothing is lost on the way
        play(a, x, y, 150);
        play(b, u, v, 150);
        CHECK(a.hash() == b.hash());
        CHECK(saveBattle(a, x, "") == saveBattle(b, u, ""));
    }
}

void a_damaged_save_is_refused_and_a_forged_one_cannot_crash() {
    World a(gData, gMap, duel());
    AiPlayer x(1, Difficulty::Hard, 5);
    for (int i = 0; i < 200 * kTicksPerSecond; ++i) { x.tick(a); a.tick(); }
    const std::string good = saveBattle(a, x, "");
    const auto opens = [](const std::string& bytes, bool play) {
        World w(gData, gMap, duel());
        AiPlayer p(1, Difficulty::Easy, 1);
        std::string client;
        if (!loadBattle(bytes, w, p, client)) return false;
        for (int i = 0; play && i < 30; ++i) { p.tick(w); w.tick(); }
        return true;
    };
    CHECK(opens(good, true));
    CHECK(!opens("", false));
    CHECK(!opens(good.substr(0, good.size() / 2), false));
    CHECK(!opens(good + "x", false));
    std::string other = good;
    other[good.size() / 3] = static_cast<char>(other[good.size() / 3] ^ 4);
    CHECK(!opens(other, false));
    // The same damage with a corrected checksum: either refused or still playable.
    Rng rng;
    const auto seal = [](std::string& s) {
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 16; i < s.size(); ++i) h = (h ^ static_cast<unsigned char>(s[i])) * 1099511628211ull;
        std::memcpy(s.data() + 8, &h, sizeof h);
    };
    seal(other = good);
    CHECK(other == good);
    int refused = 0;
    const size_t vision = static_cast<size_t>(a.visionW() * a.visionH());  // the bulk of the file, and harmless
    for (int i = 0; i < 160; ++i) {
        std::string s = good;
        for (int k = 0; k < 2; ++k) {
            size_t at = 16 + rng.next() % (s.size() - 16);
            if (at < 2 * vision) at = good.size() - 1 - rng.next() % (good.size() - 2 * vision - 4000);
            s[at] = static_cast<char>(rng.next());
        }
        seal(s);
        refused += !opens(s, true);
    }
    CHECK(refused > 20);
}

void oil_pump_needs_a_well_and_someone_there() {
    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power);
    run(w, 1);
    const Well& k = nearestWell(find(w, 0, BuildingType::Hq)->pos);
    const Building* hq = find(w, 0, BuildingType::Hq);
    CHECK(w.execute(0, placeAt(BuildingType::OilPump, hq->cx + 7, hq->cy)) == Result::NeedsWell);
    CHECK(w.execute(0, placeAt(BuildingType::OilPump, k.cx, k.cy)) == Result::NeedsUnit);
    w.spawnUnit(1, UnitType::Rifle, k.pos() + Vec2{3, 3});
    CHECK(w.execute(0, placeAt(BuildingType::OilPump, k.cx, k.cy)) == Result::NeedsUnit);     // an enemy does not help
    w.spawnUnit(0, UnitType::Rifle, k.pos() + Vec2{-3, 3});
    CHECK(w.execute(0, placeAt(BuildingType::OilPump, k.cx, k.cy)) == Result::Ok);
    CHECK(w.execute(0, placeAt(BuildingType::OilPump, k.cx, k.cy)) == Result::Occupied);  // one station per well
    run(w, 13);
    CHECK(w.has(0, BuildingType::OilPump));
    // The station is a foothold: a refinery can go up beside it, but not on another well.
    CHECK(w.canPlace(0, BuildingType::Refinery, k.cx, k.cy + 4) == Result::Ok || w.canPlace(0, BuildingType::Refinery, k.cx - 6, k.cy) == Result::Ok);
    const Well& other = nearestWell(k.pos(), 1);
    w.spawnUnit(0, UnitType::Rifle, other.pos() + Vec2{3, 3});
    CHECK(w.canPlace(0, BuildingType::Turret, other.cx, other.cy) != Result::Ok);
    CHECK(w.canPlace(0, BuildingType::OilPump, other.cx, other.cy) == Result::Ok);
}

void a_unit_leaves_the_spot_that_is_built_on() {
    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power);
    run(w, 1);
    const Well& k = nearestWell(find(w, 0, BuildingType::Hq)->pos);
    const EntityId a = w.spawnUnit(0, UnitType::Recon, k.pos()), b = w.spawnUnit(0, UnitType::Rifle, k.pos() + Vec2{0.4f, 0.4f});
    CHECK(w.execute(0, placeAt(BuildingType::OilPump, k.cx, k.cy)) == Result::Ok);
    run(w, 4);
    for (EntityId id : {a, b}) {
        const Unit* u = w.unit(id);
        CHECK(u && w.nav().passable(gData[u->type].move, u->pos));
        CHECK(u && distance(u->pos, k.pos()) < 4);
    }
}

struct OilBase { EntityId pump, refinery, tanker; Vec2 dock; };
OilBase oilBase(World& w, int gap = 5) {
    give(w, 0, BuildingType::Power);
    give(w, 0, BuildingType::Power);
    const Well& k = nearestWell(find(w, 0, BuildingType::Hq)->pos);
    OilBase o{};
    o.pump = w.spawnBuilding(0, BuildingType::OilPump, k.cx, k.cy, true);
    o.refinery = w.spawnBuilding(0, BuildingType::Refinery, k.cx - 1, k.cy + gap, true);
    o.dock = k.pos() + Vec2{4, 3};
    o.tanker = w.spawnUnit(0, UnitType::Tanker, o.dock);
    return o;
}

void oil_becomes_money_only_through_the_refinery() {
    World w(gData, gMap, duel());
    const OilBase o = oilBase(w);
    const Player& me = w.player(0);
    run(w, 20);
    const float yield = nearestWell(find(w, 0, BuildingType::Hq)->pos).yield;
    const Money drawn = w.building(o.pump)->oil;
    CHECK(std::llabs(drawn - std::llround(static_cast<double>(gData[BuildingType::OilPump].pump) * static_cast<double>(yield)) * 20) <= 20 * kCredit);
    CHECK(me.ledger.total(LedgerReason::Oil) == 0);                                           // oil in the tank is not money yet
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {o.tanker}, {})) == Result::Ok);
    run(w, 100);
    const Money sold = me.ledger.total(LedgerReason::Oil);
    CHECK(sold > 600 * kCredit && sold == me.stats.oilSold);
    CHECK(me.oilPerSecond > 7 * kCredit && me.oilPerSecond < 24 * kCredit);
    CHECK(me.ledger.sumOfTotals() == me.ledger.balance());
    // Nothing is lost on the way: drawn = sold + on board + in the tank.
    const Money total = sold + w.unit(o.tanker)->cargo + w.building(o.pump)->oil;
    CHECK(std::llabs(total - std::llround(static_cast<double>(gData[BuildingType::OilPump].pump) * static_cast<double>(yield)) * 120) <= 30 * kCredit);
    // Without a tanker the tank fills up and stops there.
    w.execute(0, unitsTo(CommandType::Stop, {o.tanker}, {}));
    run(w, 80);
    CHECK(w.building(o.pump)->oil == gData[BuildingType::OilPump].store);
}

void oil_tanker_obeys_orders_and_resumes() {
    World w(gData, gMap, duel());
    const OilBase o = oilBase(w);
    run(w, 15);
    w.execute(0, unitsTo(CommandType::Haul, {o.tanker}, {}));
    run(w, 6);
    CHECK(w.unit(o.tanker)->cargo > 0);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {o.tanker}, o.dock + Vec2{8, 0})) == Result::Ok);
    run(w, 14);
    CHECK(w.unit(o.tanker)->order.type == OrderType::Idle && distance(w.unit(o.tanker)->pos, o.dock) > 4);  // stays where it was sent
    Command c = unitsTo(CommandType::Haul, {o.tanker}, {});
    c.target = o.refinery;
    CHECK(w.execute(0, c) == Result::Ok);
    run(w, 20);
    CHECK(w.player(0).ledger.total(LedgerReason::Oil) > 0);
    // Forged targets: the enemy headquarters, a unit that carries nothing, a foreign tanker.
    c.target = find(w, 1, BuildingType::Hq)->id;
    CHECK(w.execute(0, c) == Result::BadTarget);
    CHECK(w.execute(1, unitsTo(CommandType::Haul, {o.tanker}, {})) == Result::NotYours);
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {w.spawnUnit(0, UnitType::Mbt, o.dock)}, {})) == Result::NotYours);
    c.type = CommandType::Attack;
    CHECK(w.execute(0, c) == Result::NotYours);  // it has no weapon
    // A lost refinery leaves the tanker waiting, not lost or stuck; a new one puts it back to work.
    w.execute(0, on(CommandType::Sell, o.refinery));
    run(w, 60);
    const Money before = w.player(0).ledger.total(LedgerReason::Oil);
    const Well& k = nearestWell(find(w, 0, BuildingType::Hq)->pos);
    w.spawnBuilding(0, BuildingType::Refinery, k.cx - 1, k.cy + 5, true);
    run(w, 30);
    CHECK(w.player(0).ledger.total(LedgerReason::Oil) > before);
}

// ---------------------------------------------------------------- the oil extractor

const Unit* machine(const World& w, PlayerId p, size_t n = 0) {
    for (const Unit& u : w.units()) if (u.alive && u.owner == p && u.type == UnitType::Extractor && n-- == 0) return &u;
    return nullptr;
}

void extractor_earns_money_with_nothing_but_a_refinery() {
    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power);
    const EntityId r = give(w, 0, BuildingType::Refinery);  // at the base, no pumping station anywhere
    w.execute(0, on(CommandType::Produce, r, static_cast<uint8_t>(UnitType::Extractor)));
    CHECK(w.player(0).ledger.total(LedgerReason::Production) == -gData[UnitType::Extractor].cost);
    run(w, 15);
    const Unit* u = machine(w, 0);
    CHECK(u && u->order.type == OrderType::Haul);
    if (!u) return;
    const EntityId id = u->id;
    float first = 0;
    int drawing = 0;
    for (int i = 0; i < 300 * kTicksPerSecond; ++i) {
        w.tick();
        drawing += w.pumping(*w.unit(id));
        if (!first && w.player(0).stats.oilSold >= gData[UnitType::Extractor].cargo) first = w.seconds();
    }
    const Player& me = w.player(0);
    const Money sold = me.ledger.total(LedgerReason::Oil);
    const Well& k = gMap.wells[static_cast<size_t>(w.unit(id)->well)];
    std::printf("    first load sold after %.0f s, %lld MC in 5 minutes, %.1f a second, %.0f cells from the refinery\n", static_cast<double>(first), static_cast<long long>(sold / kCredit), static_cast<double>(sold) / kCredit / 300, static_cast<double>(distance(k.pos(), w.building(r)->pos)));
    CHECK(first > 0 && first < 100 && sold > 3500 * kCredit && sold == me.stats.oilSold);
    CHECK(me.ledger.sumOfTotals() == me.ledger.balance());
    // It cannot have sold more than its pump can draw in the time it stood at the well.
    CHECK(static_cast<double>(sold) <= static_cast<double>(gData[UnitType::Extractor].pump) * static_cast<double>(k.yield) * drawing / kTicksPerSecond * 1.01);
}

void extractor_goes_to_the_well_it_is_sent_to() {
    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power);
    const EntityId r = give(w, 0, BuildingType::Refinery);
    const Vec2 home = w.building(r)->pos;
    const EntityId a = w.spawnUnit(0, UnitType::Extractor, home + Vec2{0, 3}), b = w.spawnUnit(0, UnitType::Extractor, home + Vec2{2, 3}), t = w.spawnUnit(0, UnitType::Tanker, home + Vec2{-2, 3});
    const Well& k = nearestWell(home, 3);
    const int well = gMap.wellAt(k.cx, k.cy);
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {a, b, t}, k.pos() + Vec2{0.4f, -0.3f})) == Result::Ok);
    CHECK(w.unit(a)->well == well && w.unit(t)->order.type == OrderType::Idle);  // the tanker has no pump
    run(w, 3);
    CHECK(w.unit(b)->well >= 0 && w.unit(b)->well != well);                      // the second one finds a well of its own
    const Money full = gData[UnitType::Extractor].cargo;
    bool drew = false, sold = false, again = false;
    for (int i = 0; i < 240 * kTicksPerSecond && !again; ++i) {
        w.tick();
        const Unit& u = *w.unit(a);
        if (w.pumping(u)) { again = sold; drew = drew || u.cargo > full / 2; CHECK(distance(u.pos, k.pos()) < World::kDockRange); }
        sold = sold || (drew && u.cargo == 0);
    }
    CHECK(drew && sold && again && w.unit(a)->well == well);                     // and comes back to the same place
    // Sending the other one there swaps them; a station on the well sends it away for good.
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {b}, k.pos())) == Result::Ok && w.unit(b)->well == well);
    run(w, 3);
    CHECK(w.unit(a)->well != well);
    w.spawnBuilding(0, BuildingType::OilPump, k.cx, k.cy, true);
    run(w, 3);
    CHECK(w.unit(b)->well != well && w.unit(b)->well >= 0 && w.nav().passable(MoveClass::Wheeled, w.unit(b)->pos));
    // Forged or mistaken orders
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {a}, k.pos())) == Result::BadTarget);            // built over
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {a}, home + Vec2{0, 5})) == Result::NeedsWell);  // no well here
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {t}, nearestWell(home).pos())) == Result::BadTarget);
    CHECK(w.execute(1, unitsTo(CommandType::Haul, {a}, nearestWell(home).pos())) == Result::NotYours);
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {a}, {-5, 1e9f})) == Result::Invalid);
    Command c = unitsTo(CommandType::Haul, {a}, {});
    for (const Building& x : w.buildings()) if (x.alive && x.type == BuildingType::OilPump) c.target = x.id;
    CHECK(w.execute(0, c) == Result::BadTarget);                                                   // a station fills tankers only
    // Moved away it stays there until it is told to go on.
    CHECK(w.execute(0, unitsTo(CommandType::Move, {a}, home + Vec2{0, 6})) == Result::Ok);
    run(w, 40);
    CHECK(w.unit(a)->order.type == OrderType::Idle);
    CHECK(w.execute(0, unitsTo(CommandType::Haul, {a}, {})) == Result::Ok);
    run(w, 3);
    CHECK(w.unit(a)->well >= 0);
}

void extractor_keeps_away_from_danger_and_waits_without_a_refinery() {
    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power);
    const Vec2 home = find(w, 0, BuildingType::Hq)->pos;
    const EntityId a = w.spawnUnit(0, UnitType::Extractor, home + Vec2{0, 5});
    w.execute(0, unitsTo(CommandType::Haul, {a}, {}));
    run(w, 2);
    const int liked = w.unit(a)->well;
    CHECK(liked >= 0);
    // An enemy tank there, seen by a scout: the machine takes another well. Unseen it would not know.
    const Vec2 at = gMap.wells[static_cast<size_t>(liked)].pos();
    const EntityId tank = w.spawnUnit(1, UnitType::Mbt, at + Vec2{4, 0});
    run(w, 1);
    w.execute(0, unitsTo(CommandType::Stop, {a}, {}));
    w.execute(0, unitsTo(CommandType::Haul, {a}, {}));
    run(w, 2);
    CHECK(w.unit(a)->well == liked);
    const EntityId eye = w.spawnUnit(0, UnitType::Recon, at + Vec2{-4, 0});
    run(w, 1);
    CHECK(w.unit(tank) && w.unit(eye) && w.sees(0, *w.unit(tank)));
    const EntityId b = w.spawnUnit(0, UnitType::Extractor, home + Vec2{2, 5});
    w.execute(0, unitsTo(CommandType::Stop, {a}, {}));
    w.execute(0, unitsTo(CommandType::Haul, {b}, {}));
    run(w, 2);
    CHECK(w.unit(b)->well >= 0 && distance(gMap.wells[static_cast<size_t>(w.unit(b)->well)].pos(), at) > 5);
    // No refinery: it fills up and waits, then a new refinery sets it going.
    for (int i = 0; i < 90 && w.unit(b)->cargo < gData[UnitType::Extractor].cargo; ++i) run(w, 1);
    CHECK(w.unit(b)->cargo == gData[UnitType::Extractor].cargo && w.player(0).stats.oilSold == 0);
    give(w, 0, BuildingType::Refinery);
    run(w, 50);
    CHECK(w.player(0).stats.oilSold > 0);
}

void extractors_stay_away_from_a_well_where_one_was_lost() {
    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power);
    const Vec2 home = find(w, 0, BuildingType::Hq)->pos;
    const auto fresh = [&] {
        const EntityId id = w.spawnUnit(0, UnitType::Extractor, home + Vec2{0, 5});
        w.execute(0, unitsTo(CommandType::Haul, {id}, {}));
        run(w, 2);
        return id;
    };
    const EntityId a = fresh();
    const int liked = w.unit(a)->well;
    CHECK(liked >= 0);
    const Vec2 at = gMap.wells[static_cast<size_t>(liked)].pos();
    w.spawnUnit(1, UnitType::Mbt, at + Vec2{3, 0});  // nobody has seen it
    for (int i = 0; i < 120 && w.unit(a); ++i) run(w, 1);
    CHECK(!w.unit(a));
    const EntityId b = fresh();
    CHECK(w.unit(b)->well >= 0 && distance(gMap.wells[static_cast<size_t>(w.unit(b)->well)].pos(), at) > 5);
    // A machine that is sent there on purpose goes there.
    w.execute(0, unitsTo(CommandType::Haul, {b}, at));
    run(w, 3);
    CHECK(w.unit(b)->well == liked);
    // It dies there too, and after some minutes the well is tried again.
    for (int i = 0; i < 120 && w.unit(b); ++i) run(w, 1);
    CHECK(!w.unit(b));
    CHECK(w.player(0).peril[static_cast<size_t>(liked)] > w.now() && w.player(1).peril[static_cast<size_t>(liked)] == 0);
    run(w, World::kPerilSeconds + 1);
    CHECK(w.unit(fresh())->well == liked);
}

void battles_saved_by_older_versions_still_open() {
    for (const char* name : {"battle5", "battle6", "battle7", "battle8", "battle9"}) {  // written by the versions before the extractor, before attacks from two sides, before plans, before the state of the cities and before the levels
        bool ok = false;
        const std::string old = readFile(gRoot + "/tests/data/" + name + ".gcsave", ok);
        CHECK(ok);
        World w(gData, gMap, duel());
        AiPlayer p(1, Difficulty::Easy, 1);
        std::string client;
        CHECK(loadBattle(old, w, p, client));
        if (std::string(name) != "battle9") CHECK(std::all_of(w.siteStates().begin(), w.siteStates().end(), [](const SiteState& s) { return s.ready == 1; }));
        for (const Building& b : w.buildings()) if (b.alive) CHECK(b.level >= gData[b.type].level && !b.upgrading() && b.hp <= w.def(b).hp + 0.01f);
        CHECK(w.seconds() > 300 && w.count(0, BuildingType::Refinery, false) >= 1);
        const Money sold = w.player(0).stats.oilSold;
        for (int i = 0; i < 60 * kTicksPerSecond; ++i) { p.tick(w); w.tick(); }
        CHECK(w.player(0).stats.oilSold > sold);
        // Saved again it is a file of today.
        World v(gData, gMap, duel());
        AiPlayer q(1, Difficulty::Easy, 1);
        CHECK(loadBattle(saveBattle(w, p, client), v, q, client) && v.hash() == w.hash());
        for (int i = 0; i < 30 * kTicksPerSecond; ++i) { p.tick(w); w.tick(); q.tick(v); v.tick(); }
        CHECK(v.hash() == w.hash());
    }
}

void oil_refinery_brings_a_tanker_and_builds_more() {
    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power);
    const Well& k = nearestWell(find(w, 0, BuildingType::Hq)->pos);
    w.spawnBuilding(0, BuildingType::OilPump, k.cx, k.cy, true);
    const EntityId r = w.spawnBuilding(0, BuildingType::Refinery, k.cx - 1, k.cy + 5, false);
    const auto tankers = [&] { int n = 0; for (const Unit& u : w.units()) n += u.alive && u.owner == 0 && u.type == UnitType::Tanker && u.order.type == OrderType::Haul; return n; };
    run(w, 19);
    CHECK(tankers() == 0);
    run(w, 2);
    CHECK(w.building(r)->done() && tankers() == 1);
    CHECK(machine(w, 0) && machine(w, 0)->order.type == OrderType::Haul && !machine(w, 0, 1));  // and one extractor
    CHECK(w.execute(0, on(CommandType::Produce, r, static_cast<uint8_t>(UnitType::Tanker))) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Produce, r, static_cast<uint8_t>(UnitType::Mbt))) == Result::NeedsBuilding);
    run(w, 12);
    CHECK(tankers() == 2);
    // Losing a loaded tanker loses the load.
    const Money sold = w.player(0).ledger.total(LedgerReason::Oil);
    CHECK(sold >= 0 && w.player(0).ledger.sumOfTotals() == w.player(0).ledger.balance());
}

void oil_low_power_slows_the_pumps() {
    Money drawn[2];
    for (int i = 0; i < 2; ++i) {
        World w(gData, gMap, duel());
        const Well& k = nearestWell(find(w, 0, BuildingType::Hq)->pos);
        const EntityId p = w.spawnBuilding(0, BuildingType::OilPump, k.cx, k.cy, true);
        if (i) for (int n = 0; n < 4; ++n) give(w, 0, BuildingType::Research);  // far more than headquarters supplies
        run(w, 20);
        drawn[i] = w.building(p)->oil;
    }
    CHECK(drawn[1] > 0 && drawn[1] < drawn[0] * 8 / 10);
}

void ai_lives_from_oil() {
    World w(gData, gMap, duel(5));
    AiPlayer a(0, Difficulty::Normal, 1), b(1, Difficulty::Hard, 2);
    for (int i = 0; i < 480 * kTicksPerSecond; ++i) { a.tick(w); b.tick(w); w.tick(); }
    for (PlayerId p : {PlayerId{0}, PlayerId{1}}) {
        const Player& me = w.player(p);
        std::printf("    P%d after 8 min: %d stations, %d refineries, oil sold %lld MC, cities brought %lld MC\n", p, w.count(p, BuildingType::OilPump, false), w.count(p, BuildingType::Refinery, false),
                    static_cast<long long>(me.ledger.total(LedgerReason::Oil) / kCredit), static_cast<long long>(me.ledger.total(LedgerReason::SiteIncome) / kCredit));
        CHECK(w.count(p, BuildingType::Refinery, false) >= 1 && me.ledger.total(LedgerReason::Oil) > 1500 * kCredit);
    }
}

// ---------------------------------------------------------------------------------------- aircraft

// A finished air base for the player, with this many aircraft of the type parked on it.
EntityId airBase(World& w, PlayerId p, UnitType t, int n, std::vector<EntityId>& planes) {
    const EntityId id = give(w, p, BuildingType::AirBase);
    CHECK(id != 0);
    for (int i = 0; i < n; ++i) planes.push_back(w.spawnUnit(p, t, w.building(id)->pos + Vec2{static_cast<float>(i) * 2 - 3, 6}));
    w.execute(p, unitsTo(CommandType::Retreat, planes, {}));
    for (int i = 0; i < 60 * kTicksPerSecond; ++i) {
        w.tick();
        if (std::all_of(planes.begin(), planes.end(), [&](EntityId u) { return w.unit(u) && w.unit(u)->flight == Flight::Parked; })) break;
    }
    run(w, 1);
    return id;
}
int parked(const World& w, const std::vector<EntityId>& ids) {
    int n = 0;
    for (EntityId id : ids) n += w.unit(id) && w.unit(id)->flight == Flight::Parked;
    return n;
}
Command strikeAt(const std::vector<EntityId>& ids, EntityId target) { Command c; c.type = CommandType::Attack; c.units = ids; c.target = target; return c; }

void air_base_builds_and_parks_aircraft() {
    World w(gData, gMap, [] { Setup s = duel(); s.startingFunds = 30000 * kCredit; return s; }());
    give(w, 0, BuildingType::Power); give(w, 0, BuildingType::Power); give(w, 0, BuildingType::Power);
    Result why{};
    CHECK(!placeNear(w, 0, BuildingType::AirBase, &why) && why == Result::NeedsTech);
    w.grant(0, 2);
    CHECK(!placeNear(w, 0, BuildingType::AirBase, &why) && why == Result::NeedsBuilding);  // no radar, no air base
    give(w, 0, BuildingType::Radar);
    CHECK(placeNear(w, 0, BuildingType::AirBase));
    run(w, gData[BuildingType::AirBase].buildTime + 1);
    const Building* base = find(w, 0, BuildingType::AirBase);
    CHECK(base && base->done() && w.freePads(*base) == 4);
    const EntityId id = base->id;
    CHECK(w.execute(0, on(CommandType::Produce, id, static_cast<uint8_t>(UnitType::Bomber))) == Result::NeedsTech);
    CHECK(w.execute(0, on(CommandType::Produce, id, static_cast<uint8_t>(UnitType::Mbt))) == Result::NeedsBuilding);
    const Money before = w.player(0).ledger.total(LedgerReason::Production);
    for (int i = 0; i < 4; ++i) CHECK(w.execute(0, on(CommandType::Produce, id, static_cast<uint8_t>(i % 2 ? UnitType::Fighter : UnitType::Helicopter))) == Result::Ok);
    CHECK(before - w.player(0).ledger.total(LedgerReason::Production) == 2 * (gData[UnitType::Fighter].cost + gData[UnitType::Helicopter].cost));
    CHECK(w.execute(0, on(CommandType::Produce, id, static_cast<uint8_t>(UnitType::Fighter))) == Result::NeedsPad);  // all four places are spoken for
    run(w, 90);
    std::vector<Vec2> places;
    for (const Unit& u : w.units())
        if (u.alive && u.owner == 0 && gData[u.type].flies()) {
            CHECK(u.flight == Flight::Parked && u.base == id && u.alt == 0);
            for (Vec2 p : places) CHECK(distance(p, u.pos) > 1);
            places.push_back(u.pos);
        }
    CHECK(places.size() == 4);
    CHECK(w.execute(0, on(CommandType::Produce, id, static_cast<uint8_t>(UnitType::Fighter))) == Result::NeedsPad);
}

void air_strike_takes_off_bombs_returns_and_rearms() {
    World w(gData, gMap, duel());
    std::vector<EntityId> planes;
    const EntityId base = airBase(w, 0, UnitType::Bomber, 2, planes);
    CHECK(parked(w, planes) == 2);
    const Vec2 home = w.building(base)->pos;
    const EntityId target = w.spawnBuilding(1, BuildingType::Refinery, static_cast<int>(home.x) - 45, static_cast<int>(home.y) + 6, true);
    const Vec2 there = w.building(target)->pos;
    w.spawnUnit(0, UnitType::Recon, there + Vec2{0, 5});  // someone has to see it
    run(w, 1);
    CHECK(w.execute(0, strikeAt(planes, target)) == Result::Ok);
    bool seen[8] = {}, over = false;
    float least = 99, longest = 0;
    int bombs = 0;
    for (int i = 0; i < 90 * kTicksPerSecond; ++i) {
        const Vec2 was = w.unit(planes[0])->pos;
        w.tick();
        const Unit* u = w.unit(planes[0]);
        if (!u) break;
        seen[static_cast<size_t>(u->flight)] = true;
        longest = std::max(longest, distance(was, u->pos));
        if (u->flight == Flight::Air) over = over || distance(u->pos, there) < 4;
        least = std::min(least, u->ammo);
        for (const Event& e : w.events()) bombs += e.type == EventType::Shot && e.warhead == Warhead::Bomb;
        if (i > 200 && parked(w, planes) == 2) { std::printf("    sortie of 45 cells took %.1f s\n", i * static_cast<double>(kDt)); break; }
    }
    for (Flight f : {Flight::TaxiOut, Flight::TakeOff, Flight::Air, Flight::Landing, Flight::Rollout, Flight::TaxiIn, Flight::Parked}) CHECK(seen[static_cast<size_t>(f)]);
    CHECK(over && bombs == 4 && least < 1);
    CHECK(longest < gData[UnitType::Bomber].speed * kDt * 1.2f);  // no jumps
    const float left = w.building(target) ? w.building(target)->hp : 0;
    std::printf("    4 bombs left the refinery with %.0f of %.0f\n", static_cast<double>(left), static_cast<double>(gData[BuildingType::Refinery].hp));
    CHECK(left < gData[BuildingType::Refinery].hp * 0.35f);
    CHECK(parked(w, planes) == 2);
    const float empty = w.unit(planes[0])->ammo;
    run(w, World::kServiceSeconds + 1);
    CHECK(empty < 1 && w.unit(planes[0])->ammo > 1.99f && w.unit(planes[0])->fuel > gData[UnitType::Bomber].fuel * 0.99f);
}

void air_never_crosses_the_holy_cities() {
    World w(gData, gMap, duel());
    for (UnitType t : {UnitType::Fighter, UnitType::Helicopter}) {
        int crossed = 0, inside = 0;
        std::vector<EntityId> planes;
        const Vec2 c = at("makkah");
        for (int i = 0; i < 6; ++i) {
            const Vec2 out = direction(static_cast<float>(i) * 1.05f) * 16;
            if (!gMap.inside(c + out) || !gMap.moveCost(MoveClass::Air, gMap.index(c + out)) || !gMap.inside(c - out) || !gMap.moveCost(MoveClass::Air, gMap.index(c - out))) continue;
            const EntityId id = w.spawnUnit(0, t, c + out);
            CHECK(w.execute(0, unitsTo(CommandType::Move, {id}, c - out)) == Result::Ok);
            planes.push_back(id);
        }
        for (int i = 0; i < 16 * kTicksPerSecond; ++i) {
            w.tick();
            for (EntityId id : planes) if (const Unit* u = w.unit(id)) inside += gMap.terrain(gMap.index(u->pos)) == Terrain::Protected || gMap.terrain(gMap.index(u->pos)) == Terrain::Outside;
        }
        for (EntityId id : planes) crossed += w.unit(id) && distance(w.unit(id)->pos, w.unit(id)->order.slot) < 7;
        CHECK(planes.size() >= 4 && crossed == static_cast<int>(planes.size()) && inside == 0);
    }
}

void air_defence_hits_aircraft_and_nothing_else() {
    // How long each weapon needs for a helicopter that hovers over it, and that tanks cannot reach it at all.
    const auto downed = [](UnitType t, int n) {
        World w(gData, gMap, duel());
        const Vec2 spot = at("quwayiyah") + Vec2{3, 6};
        const EntityId heli = w.spawnUnit(1, UnitType::Helicopter, spot);
        for (int i = 0; i < n; ++i) w.spawnUnit(0, t, spot + Vec2{4, static_cast<float>(i) * 1.5f});
        for (int i = 0; i < 40 * kTicksPerSecond; ++i) { w.execute(1, unitsTo(CommandType::Move, {heli}, spot)); w.tick(); if (!w.unit(heli)) return static_cast<float>(i) * kDt; }
        return 99.0f;
    };
    const float aa = downed(UnitType::AntiAir, 1), ifv = downed(UnitType::Ifv, 1), rifles = downed(UnitType::Rifle, 1);
    std::printf("    a helicopter falls to one air defence vehicle in %.1f s, one IFV in %.1f s, one rifle squad in %.1f s\n", static_cast<double>(aa), static_cast<double>(ifv), static_cast<double>(rifles));
    CHECK(aa < 9 && ifv > aa * 2 && ifv < 40 && rifles > ifv);
    CHECK(downed(UnitType::Mbt, 3) > 90 && downed(UnitType::AntiTank, 3) > 90 && downed(UnitType::Artillery, 2) > 90);

    World w(gData, gMap, duel());
    give(w, 0, BuildingType::Power); give(w, 0, BuildingType::Power);
    const EntityId site = give(w, 0, BuildingType::Sam);
    const Vec2 p = w.building(site)->pos;
    const EntityId tank = w.spawnUnit(1, UnitType::Mbt, p + Vec2{-3, 7}), jet = w.spawnUnit(1, UnitType::Fighter, p + Vec2{8, 6});
    const EntityId squad = w.spawnUnit(0, UnitType::AntiAir, p + Vec2{2, 8}), own = w.spawnUnit(0, UnitType::Mbt, p + Vec2{4, 8});
    w.tick();
    CHECK(w.execute(0, strikeAt({squad}, tank)) == Result::WrongWeapon);
    CHECK(w.execute(0, strikeAt({own}, jet)) == Result::WrongWeapon);
    CHECK(w.execute(0, strikeAt({own, squad}, jet)) == Result::Ok);
    w.execute(1, unitsTo(CommandType::Move, {jet}, p));
    int shots = 0;
    for (int i = 0; i < 12 * kTicksPerSecond; ++i) { w.tick(); for (const Event& e : w.events()) shots += e.type == EventType::Shot && e.id == site; }
    CHECK(!w.unit(jet) && shots >= 1);

    // Without power the missiles stay silent.
    World d(gData, gMap, duel());
    const EntityId dark = give(d, 0, BuildingType::Sam);
    for (int i = 0; i < 4; ++i) give(d, 0, BuildingType::Research);
    const EntityId raider = d.spawnUnit(1, UnitType::Helicopter, d.building(dark)->pos + Vec2{0, 6});
    d.execute(1, unitsTo(CommandType::Move, {raider}, d.building(dark)->pos + Vec2{0, 6}));
    run(d, 10);
    CHECK(d.player(0).lowPower() && d.unit(raider) && d.unit(raider)->hp > gData[UnitType::Helicopter].hp * 0.5f);
}

void air_parked_aircraft_are_targets_for_ground_troops() {
    World w(gData, gMap, duel());
    std::vector<EntityId> planes;
    airBase(w, 0, UnitType::Bomber, 1, planes);
    const Unit* u = w.unit(planes[0]);
    CHECK(u && w.armorOf(*u) == Armor::Light);
    const EntityId tank = w.spawnUnit(1, UnitType::Mbt, u->pos + Vec2{0, 5});
    const EntityId aa = w.spawnUnit(1, UnitType::AntiAir, u->pos + Vec2{1.5f, 5});
    run(w, 0.5f);  // what a side sees is renewed several times a second, not on every tick
    CHECK(w.execute(1, strikeAt({aa}, planes[0])) == Result::WrongWeapon);
    CHECK(w.execute(1, strikeAt({tank}, planes[0])) == Result::Ok);
    run(w, 24);
    CHECK(!w.unit(planes[0]) && w.unit(aa)->cooldown == 0);
}

void air_helicopter_hovers_and_kills_tanks() {
    World w(gData, gMap, duel());
    std::vector<EntityId> planes;
    const EntityId base = airBase(w, 0, UnitType::Helicopter, 2, planes);
    const Vec2 spot = w.building(base)->pos + Vec2{-14, 10};
    const EntityId tank = w.spawnUnit(1, UnitType::Mbt, spot);
    w.spawnUnit(0, UnitType::Recon, spot + Vec2{0, 9});
    run(w, 1);
    CHECK(w.execute(0, strikeAt(planes, tank)) == Result::Ok);
    float still = 99;
    int shots = 0;
    for (int i = 0; i < 40 * kTicksPerSecond && w.unit(tank); ++i) {
        w.tick();
        for (const Event& e : w.events()) if (e.type == EventType::Shot && e.warhead == Warhead::Missile) { ++shots; still = std::min(still, w.unit(planes[0])->speed); }
    }
    std::printf("    two helicopters needed %d missiles for a battle tank\n", shots);
    CHECK(!w.unit(tank) && shots >= 5 && shots <= 12 && still < 0.5f);
    run(w, 25);
    CHECK(parked(w, planes) == 2);  // back by themselves
}

void air_fighters_scramble_against_raiders() {
    World w(gData, gMap, duel());
    std::vector<EntityId> planes;
    const EntityId base = airBase(w, 0, UnitType::Fighter, 2, planes);
    const EntityId raider = w.spawnUnit(1, UnitType::Helicopter, w.building(base)->pos + Vec2{-9, 9});
    w.execute(1, unitsTo(CommandType::Move, {raider}, w.building(base)->pos + Vec2{-9, 9}));
    int i = 0;
    for (; i < 60 * kTicksPerSecond && w.unit(raider); ++i) w.tick();
    std::printf("    the raider was shot down after %.1f s\n", i * static_cast<double>(kDt));
    CHECK(!w.unit(raider) && i < 30 * kTicksPerSecond);
    run(w, 40);
    CHECK(parked(w, planes) == 2);
    CHECK(w.unit(planes[0]) && w.unit(planes[0])->ammo > 5.9f);
}

void air_without_a_base_ends_when_the_fuel_does() {
    World w(gData, gMap, duel());
    std::vector<EntityId> planes;
    const EntityId base = airBase(w, 0, UnitType::Fighter, 1, planes);
    CHECK(w.execute(0, on(CommandType::Sell, base)) == Result::Ok);
    run(w, 5);
    const Unit* u = w.unit(planes[0]);
    CHECK(u && u->aloft() && u->base == 0);
    CHECK(w.execute(0, unitsTo(CommandType::Retreat, planes, {})) == Result::NeedsPad);
    run(w, 40);
    CHECK(w.unit(planes[0]) != nullptr);
    // A new base in time saves it.
    World s(gData, gMap, duel());
    std::vector<EntityId> lucky;
    const EntityId old = airBase(s, 0, UnitType::Fighter, 1, lucky);
    s.execute(0, on(CommandType::Sell, old));
    run(s, 30);
    give(s, 0, BuildingType::AirBase);
    run(s, 100);
    CHECK(parked(s, lucky) == 1);
    const int lost = w.player(0).stats.unitsLost;
    run(w, gData[UnitType::Fighter].fuel);
    CHECK(!w.unit(planes[0]) && w.player(0).stats.unitsLost == lost + 1);
}

void air_patrol_comes_home_before_the_fuel_ends() {
    World w(gData, gMap, duel());
    std::vector<EntityId> planes;
    airBase(w, 0, UnitType::Fighter, 3, planes);
    const Vec2 far = at("riyadh") + Vec2{-95, 25};
    CHECK(w.execute(0, unitsTo(CommandType::AttackMove, planes, far)) == Result::Ok);
    float least = 1e9f;
    int over = 0;
    for (int i = 0; i < 150 * kTicksPerSecond; ++i) {
        w.tick();
        for (EntityId id : planes) if (const Unit* u = w.unit(id)) { least = std::min(least, u->fuel); over += distance(u->pos, far) < 9; }
    }
    std::printf("    patrol 98 cells out: %.0f s on station each, landed with %.0f s of fuel\n", over * static_cast<double>(kDt) / 3, static_cast<double>(least));
    CHECK(parked(w, planes) == 3 && over > 3 * 20 * kTicksPerSecond && least > 2);
}

void air_aircraft_do_not_hold_cities() {
    World w(gData, gMap, duel());
    const Vec2 city = at("quwayiyah");
    const EntityId heli = w.spawnUnit(0, UnitType::Helicopter, city);
    w.execute(0, unitsTo(CommandType::Move, {heli}, city));
    run(w, 15);
    const size_t i = static_cast<size_t>(gMap.site("quwayiyah") - gMap.sites.data());
    CHECK(w.unit(heli) && w.siteStates()[i].owner == kNeutral && w.siteStates()[i].progress == 0);
}

void levels_specialists_leave_the_production_line() {
    for (int i = static_cast<int>(UnitType::Scout); i < kUnitTypes; ++i) {
        const UnitType type = static_cast<UnitType>(i);
        Setup setup = duel();
        setup.startingFunds = 80000 * kCredit;
        World w(gData, gMap, setup), mirror(gData, gMap, setup);
        const UnitDef& unit = gData[type];
        w.grant(0, unit.tech);
        // A shipyard must touch the sea to pass save validation and launch its vessel.
        const EntityId house = unit.floats() ? w.spawnBuilding(0, unit.producer, 330, 139, true, unit.tech)
                                             : w.spawnBuilding(0, unit.producer, 246, 189, true, unit.tech);
        CHECK(w.execute(0, on(CommandType::Produce, house, static_cast<uint8_t>(type))) == Result::Ok);
        CHECK(w.player(0).ledger.balance() == setup.startingFunds - unit.cost);
        run(w, 2);
        AiPlayer ai(1, Difficulty::Expert, 19);
        World restored(gData, gMap, setup);
        std::string client;
        CHECK(loadBattle(saveBattle(w, ai, ""), restored, ai, client) && restored.hash() == w.hash());
        const Building* producer = restored.building(house);
        CHECK(producer && !producer->queue.empty() && producer->queue.front().type == type);
        run(restored, 100);
        EntityId made = 0;
        for (const Unit& u : restored.units()) if (u.alive && u.owner == 0 && u.type == type && u.level == unit.tech) made = u.id;
        CHECK(made && restored.player(0).ledger.total(LedgerReason::Upkeep) < 0);
        mirror.mirror(0, [](const Command&) {});
        ViewWriter out(0);
        ViewReader in;
        CHECK(in.apply(out.tick(restored), mirror));
        CHECK(mirror.unit(made) && mirror.unit(made)->type == type && mirror.unit(made)->level == unit.tech);
    }
}

void victory_survives_loss_of_industry_army_and_income() {
    // Take away the HQ stipend only in this scenario, so that the last income can actually vanish.
    std::string csv = gBuildings;
    const auto stipend = csv.find(",50,14,12,");
    CHECK(stipend != std::string::npos);
    if (stipend == std::string::npos) return;
    csv.replace(stipend, 10, ",50,14,0,");
    GameData rules;
    CHECK(rules.load(gUnits, csv, gDamage, gLevels).empty());
    Setup setup = duel();
    setup.startingFunds = 0;
    World w(rules, gMap, setup);
    const Vec2 field = at("quwayiyah");
    for (BuildingType t : {BuildingType::OilPump, BuildingType::Factory, BuildingType::Barracks, BuildingType::Turret, BuildingType::Power}) {
        const EntityId b = w.spawnBuilding(1, t, int(field.x), int(field.y), true);
        const auto force = squad(w, 0, field + Vec2{4, 5}, {{UnitType::Mbt, 8}});
        run(w, 0.25f);
        if (w.building(b)) CHECK(w.execute(0, strikeAt(force, b)) == Result::Ok);
        run(w, 20);
        CHECK(!w.building(b) && !w.player(1).defeated && !w.over());
    }
    // Draw the three starting units away from HQ and let the waiting force engage them.
    std::vector<EntityId> enemy;
    for (const Unit& u : w.units()) if (u.alive && u.owner == 1) enemy.push_back(u.id);
    CHECK(w.execute(1, unitsTo(CommandType::Move, enemy, field)) == Result::Ok);
    for (int i = 0; i < 500 && w.headcount(1); ++i) run(w, 1);
    CHECK(!w.headcount(1) && !w.over());
    const Vec2 hq = find(w, 1, BuildingType::Hq)->pos, city = at("tabuk");
    const Vec2 away = city + (city - hq) * (2.8f / distance(city, hq));
    w.spawnUnit(0, UnitType::Tanker, away);
    run(w, 90);
    CHECK(w.player(1).incomePerSecond == 0 && w.player(1).upkeepPerSecond == 0);
    CHECK(!w.player(1).defeated && !w.over() && find(w, 1, BuildingType::Hq));
}

void levels_presentation_and_reserve() {
    using namespace presentation;
    const int expected[] = {0, 0, 0, 1, 1, 2, 2, 3};
    for (int i = 1; i <= kLevels; ++i) CHECK(tier(i) == expected[i]);
    CHECK(threat(0, true, true) == 3 && threat(1, false, false) == 1 && threat(8, false, false) == 3);
    CHECK(!repeatAlarm(29.99f, 30) && repeatAlarm(30, 30) && !repeatAlarm(31, 60));
    CHECK(!show(1, 1) && show(1, 2) && !show(2, 3));
    CHECK(music(0, true, 0, false) > music(0, false, 0, false));
    CHECK(music(0, false, 3, false) == 1 && music(1, true, 3, true) == 0);
    Unit u{};
    u.alive = true;
    u.owner = 0;
    CHECK(reserve(u, gData[UnitType::Rifle], 0, u.pos));
    CHECK(!reserve(u, gData[UnitType::Rifle], 1, u.pos));
    u.plan = 1;
    CHECK(!reserve(u, gData[UnitType::Rifle], 0, u.pos));
}

void air_lift_preserves_cargo_levels() {
    World w(gData, gMap, duel());
    const Vec2 start = at("quwayiyah");
    const EntityId lift = w.spawnUnit(0, UnitType::Lift, start);
    const EntityId squad = w.spawnUnit(0, UnitType::Sentinel, start + Vec2{2, 0}, 7);
    Command board = unitsTo(CommandType::Board, {squad}, {});
    board.target = lift;
    CHECK(w.execute(0, board) == Result::Ok);
    run(w, 12);
    CHECK(w.unit(lift) && !w.unit(squad) && w.room(*w.unit(lift)) == 5);
    World copy(gData, gMap, duel()), mirror(gData, gMap, duel());
    AiPlayer ai(1, Difficulty::Expert, 4);
    std::string client;
    CHECK(loadBattle(saveBattle(w, ai, "lift"), copy, ai, client));
    mirror.mirror(0, [](const Command&) {});
    ViewWriter writer(0);
    ViewReader reader;
    CHECK(reader.apply(writer.tick(copy), mirror));
    CHECK(mirror.unit(lift) && mirror.unit(lift)->riders.size() == 1 && mirror.unit(lift)->riders.front().level == 7);
    const Vec2 end = start + Vec2{22, 2};
    CHECK(copy.execute(0, unitsTo(CommandType::Land, {lift}, end)) == Result::Ok);
    run(copy, 25);
    bool arrived = false;
    for (const Unit& u : copy.units()) arrived |= u.alive && u.type == UnitType::Sentinel && u.level == 7 && distance(u.pos, end) < 6;
    CHECK(arrived && copy.unit(lift) && copy.unit(lift)->riders.empty());
}

void levels_interception_and_jamming() {
    const auto loss = [&](BuildingType defence, int level) {
        World w(gData, gMap, duel());
        const Vec2 p = at("quwayiyah");
        for (int i = 0; i < 4; ++i) give(w, 1, BuildingType::Power);
        w.spawnBuilding(1, defence, int(p.x) - 4, int(p.y) - 2, true, level);
        const EntityId target = w.spawnBuilding(1, BuildingType::Factory, int(p.x), int(p.y), true);
        const EntityId gun = w.spawnUnit(0, UnitType::Lance, p + Vec2{17, 0}, 7);
        w.spawnUnit(0, UnitType::Scout, p + Vec2{9, 0});
        const float hp = w.building(target)->hp;
        run(w, 1);
        CHECK(w.execute(0, strikeAt({gun}, target)) == Result::Ok);
        run(w, 6);
        return hp - w.building(target)->hp;
    };
    const float plain = loss(BuildingType::Radar, 4);
    CHECK(plain > 0);
    CHECK(std::abs(loss(BuildingType::Radar, 5) - plain * 0.75f) < 1);
    CHECK(loss(BuildingType::Sam, 6) == 0);
}

void air_saved_sorties_go_on_exactly() {
    World w(gData, gMap, duel(3));
    AiPlayer ai(1, Difficulty::Normal, 5);
    std::vector<EntityId> planes;
    const EntityId base = airBase(w, 0, UnitType::Bomber, 2, planes);
    const Vec2 home = w.building(base)->pos;
    const EntityId target = w.spawnBuilding(1, BuildingType::Refinery, static_cast<int>(home.x) - 30, static_cast<int>(home.y) + 6, true);
    w.spawnUnit(0, UnitType::Recon, w.building(target)->pos + Vec2{0, 5});
    planes.push_back(w.spawnUnit(0, UnitType::Helicopter, home + Vec2{0, 8}));
    run(w, 1);
    w.execute(0, strikeAt(planes, target));
    unsigned phases = 0;
    for (int leg = 0; leg < 14; ++leg) {  // saved again and again on the way, in every phase of the flight
        for (int i = 0; i < 53; ++i) { ai.tick(w); w.tick(); }
        for (EntityId id : planes) if (const Unit* u = w.unit(id)) phases |= 1u << static_cast<unsigned>(u->flight);
        World r(gData, gMap, duel());
        AiPlayer other(1, Difficulty::Easy, 1);
        std::string client;
        CHECK(loadBattle(saveBattle(w, ai, "x"), r, other, client));
        CHECK(r.hash() == w.hash());
        World v(gData, gMap, duel());
        AiPlayer mine(1, Difficulty::Easy, 1);
        CHECK(loadBattle(saveBattle(w, ai, "x"), v, mine, client));
        for (int i = 0; i < 80; ++i) { other.tick(r); r.tick(); mine.tick(v); v.tick(); }
        CHECK(r.hash() == v.hash());
    }
    int kinds = 0;
    for (unsigned p = phases; p; p &= p - 1) ++kinds;
    CHECK(kinds >= 5);
}

// ---------------------------------------------------------------- balance between the two starting places

size_t siteIndex(const char* id) { return static_cast<size_t>(gMap.site(id) - gMap.sites.data()); }

void balance_start_cities_pay_alike_whoever_holds_them() {
    World w(gData, gMap, duel());
    const size_t riyadh = siteIndex("riyadh"), tabuk = siteIndex("tabuk"), hail = siteIndex("hail");
    CHECK(gMap.sites[riyadh].tier != gMap.sites[tabuk].tier);
    CHECK(w.siteIncome(riyadh) == w.siteIncome(tabuk));
    CHECK(w.siteIncome(hail) == 4 * kCredit);
    run(w, 5);
    CHECK(w.player(0).incomePerSecond == w.player(1).incomePerSecond);
    Setup s = duel();
    s.startSites = {"riyadh", "hail"};
    World other(gData, gMap, s);
    CHECK(other.siteIncome(hail) == 6 * kCredit && other.siteIncome(tabuk) < w.siteIncome(tabuk));
    AiPlayer ai(1, Difficulty::Easy, 1), back(1, Difficulty::Easy, 1);
    std::string client;
    World loaded(gData, gMap, s);
    CHECK(loadBattle(saveBattle(w, ai, ""), loaded, back, client));
    CHECK(loaded.siteIncome(tabuk) == w.siteIncome(tabuk));  // the city stays a seat of government in a saved battle
}

void balance_both_sides_find_as_much_oil_near_home() {
    World w(gData, gMap, duel());
    float worth[2] = {};
    for (const Building& b : w.buildings()) {
        // What an extractor earns a second at a well with a refinery at home: filling the tank, the way there and back, selling.
        const UnitDef& d = gData[UnitType::Extractor];
        std::vector<std::pair<float, float>> near;  // way, income
        for (const Well& k : gMap.wells) {
            const float way = distance(k.pos(), b.pos), load = static_cast<float>(d.cargo / kCredit);
            near.push_back({way, load / (load / (static_cast<float>(d.pump) / static_cast<float>(kCredit) * k.yield) + 2 * way / d.speed + 2)});
        }
        std::sort(near.begin(), near.end());
        CHECK(near[7].first < 50);                  // as many as the strongest opponent wants
        for (int i = 0; i < 8; ++i) worth[b.owner] += near[static_cast<size_t>(i)].second;
    }
    std::printf("  the eight nearest wells are worth %.0f and %.0f a second\n", static_cast<double>(worth[0]), static_cast<double>(worth[1]));
    CHECK(worth[0] > worth[1] * 0.9f && worth[1] > worth[0] * 0.9f);
}

void balance_the_first_wave_leaves_the_enemy_base_alone() {
    World w(gData, gMap, duel(5));
    AiPlayer ai[2] = {{0, Difficulty::Normal, 1}, {1, Difficulty::Normal, 2}};
    const Vec2 home[2] = {at("riyadh"), at("tabuk")};
    bool attacked[2] = {}, turret[2] = {};
    for (int i = 0; i < 10 * 60 * kTicksPerSecond && !(attacked[0] && attacked[1]); ++i) {
        ai[0].tick(w); ai[1].tick(w); w.tick();
        for (int p = 0; p < 2; ++p) {
            if (attacked[p] || ai[p].plan() != AiPlayer::Plan::Assault) continue;
            attacked[p] = true;
            CHECK(distance(ai[p].target(), home[1 - p]) >= AiPlayer::kBaseArea);
        }
        for (const Building& b : w.buildings()) {
            if (!b.alive || b.type != BuildingType::Turret || turret[b.owner]) continue;
            turret[b.owner] = true;  // the first one stands on the side the enemy comes from
            Vec2 hq;
            for (const Building& h : w.buildings()) if (h.alive && h.owner == b.owner && h.type == BuildingType::Hq) hq = h.pos;
            CHECK(dot(b.pos - hq, home[1 - b.owner] - hq) > 0);
        }
    }
    CHECK(attacked[0] && attacked[1] && turret[0] && turret[1]);
}

void ai_attacks_a_player_who_never_leaves_the_base() {
    World w(gData, gMap, duel(5));
    AiPlayer ai(1, Difficulty::Normal, 4);
    for (int i = 0; i < 30 * 60 * kTicksPerSecond && !w.over(); ++i) { ai.tick(w); w.tick(); }
    CHECK(w.over() && w.winner() == 1);
}

// The hard opponent with an army from the start, against a player who holds nothing but the base: the first wave goes there.
struct Onslaught {
    World w;
    AiPlayer ai;
    Vec2 home, base;
    explicit Onslaught(uint64_t seed, int army = 40) : w(gData, gMap, duel(seed)), ai(1, Difficulty::Hard, seed), home(find(w, 1, BuildingType::Hq)->pos), base(find(w, 0, BuildingType::Hq)->pos) {
        const UnitType mix[] = {UnitType::Ifv, UnitType::Mbt, UnitType::AntiTank, UnitType::Ifv};
        for (int i = 0; i < army; ++i) w.spawnUnit(1, mix[i % 4], home + Vec2{static_cast<float>(i % 8 - 4), static_cast<float>(i / 8 + 4)});
    }
    void step() { ai.tick(w); w.tick(); }
    bool until(AiPlayer::Plan plan, float minutes) {
        while (ai.plan() != plan && !w.over() && w.seconds() < minutes * 60) step();
        return ai.plan() == plan;
    }
    std::vector<const Unit*> wave(bool side) const {
        std::vector<const Unit*> v;
        for (const Unit& u : w.units()) if (u.alive && ai.striking(u.id) && ai.flanking(u.id) == side) v.push_back(&u);
        return v;
    }
    float worth() const { float v = 0; for (const bool side : {false, true}) for (const Unit* u : wave(side)) v += static_cast<float>(gData[u->type].cost) / kCredit; return v; }
};
Vec2 middle(const std::vector<const Unit*>& v) { Vec2 c; for (const Unit* u : v) c = c + u->pos * (1.0f / static_cast<float>(v.size())); return c; }
float nearest(const std::vector<const Unit*>& v, Vec2 p) { float d = 1e9f; for (const Unit* u : v) d = std::min(d, distance(u->pos, p)); return d; }

void ai_hard_attack_comes_from_two_sides_at_once() {
    Onslaught o(5);
    CHECK(o.until(AiPlayer::Plan::Stage, 9));
    CHECK(distance(o.ai.target(), o.base) < AiPlayer::kBaseArea);
    int guards = 0;
    for (const Unit& u : o.w.units()) guards += u.alive && u.owner == 1 && gData[u.type].weapon.armed() && gData[u.type].walks() && !o.ai.striking(u.id) && distance(u.pos, o.home) < 30;
    CHECK(guards >= 4);  // the base is not left empty
    CHECK(o.wave(true).size() >= 5 && o.wave(false).size() > o.wave(true).size());
    CHECK(o.until(AiPlayer::Plan::Assault, 14));
    float first[2] = {};
    for (int i = 0; i < 180 * kTicksPerSecond && (first[0] == 0 || first[1] == 0); ++i) {
        o.step();
        const auto body = o.wave(false), side = o.wave(true);
        if (body.empty() || side.empty()) break;
        if (first[0] == 0 && first[1] == 0) {
            const Vec2 a = middle(body) - o.ai.target(), b = middle(side) - o.ai.target();
            CHECK(dot(a, b) / (length(a) * length(b)) < std::cos(40 * kPi / 180));
        }
        for (const bool k : {false, true}) if (first[k] == 0 && nearest(k ? side : body, o.base) < 25) first[k] = o.w.seconds();
    }
    CHECK(first[0] > 0 && first[1] > 0 && std::abs(first[0] - first[1]) < 20);  // both arrive, and at about the same time
}

void ai_hard_wave_shot_up_on_the_way_turns_back() {
    Onslaught o(5);
    CHECK(o.until(AiPlayer::Plan::Stage, 9));
    const float left = o.worth();
    run(o.w, 45);
    // Soldiers and tanks take the same road.
    const auto body = o.wave(false);
    const Vec2 road = middle(body);
    int close = 0;
    for (const Unit* u : body) close += distance(u->pos, road) < 20;
    CHECK(close * 10 >= static_cast<int>(body.size()) * 9);
    for (int i = 0; i < 24; ++i) o.w.spawnUnit(0, UnitType::Mbt, road + direction(static_cast<float>(i) * kPi / 12) * 6.0f);
    float before = left;
    while (o.ai.plan() == AiPlayer::Plan::Stage && o.w.seconds() < 16 * 60) { before = o.worth(); o.step(); }
    CHECK(before > 0 && before < left * 0.6f);
    CHECK(o.ai.plan() == AiPlayer::Plan::Fallback);
}

void ai_hard_attacks_again_only_with_more() {
    Onslaught o(5);
    for (int i = 0; i < 80; ++i) o.w.spawnUnit(0, UnitType::Mbt, o.base + direction(static_cast<float>(i) * kPi / 20) * (8.0f + static_cast<float>(i / 40) * 3));
    CHECK(o.until(AiPlayer::Plan::Assault, 14));
    const float first = o.worth();
    CHECK(o.until(AiPlayer::Plan::Fallback, 20));
    // Attacks on other places may come before the next one on the base.
    float next = 0;
    size_t army = 0;
    while (next == 0 && !o.w.over() && o.w.seconds() < 30 * 60) {
        if (!o.until(AiPlayer::Plan::Stage, 30)) break;
        if (distance(o.ai.target(), o.base) < AiPlayer::kBaseArea) { next = o.worth(); army = o.ai.strikeSize() + o.ai.waiting(o.w); }
        else while (o.ai.plan() == AiPlayer::Plan::Stage || o.ai.plan() == AiPlayer::Plan::Assault) o.step();
    }
    CHECK(next > 0 && (next >= first * 1.2f || army >= 39));  // stronger, or everything it can keep
}

// ---------------------------------------------------------------------------------------- ships

constexpr const char* kCoast[] = {"jeddah", "jizan", "qunfudhah", "wajh", "duba", "haql", "umluj", "yanbu", "dammam", "jubail", "khafji"};
const Vec2 kOffJeddah{92, 245};  // open water

// A yard on the shore of a city that belongs to the player.
bool placeYard(World& w, PlayerId p, const char* city, int* spots = nullptr) {
    const Vec2 c = at(city);
    int n = 0, bx = 0, by = 0;
    for (int y = static_cast<int>(c.y) - 14; y <= static_cast<int>(c.y) + 14; ++y)
        for (int x = static_cast<int>(c.x) - 14; x <= static_cast<int>(c.x) + 14; ++x)
            if (w.canPlace(p, BuildingType::Shipyard, x, y) == Result::Ok) { if (!n++) { bx = x; by = y; } }
    if (spots) *spots = n;
    return n && w.execute(p, placeAt(BuildingType::Shipyard, bx, by)) == Result::Ok;
}
Setup coast(const char* a, const char* b = "riyadh", Money funds = 90000 * kCredit) { Setup s = duel(); s.startSites = {a, b}; s.startingFunds = funds; return s; }

void sea_has_two_waters_and_eleven_cities_on_them() {
    int n = 0;
    for (const Site& s : gMap.sites) n += s.sea != 0;
    CHECK(n == 11);
    const int red = gMap.site("jeddah")->sea, gulf = gMap.site("dammam")->sea;
    CHECK(red && gulf && red != gulf);
    for (const char* s : {"jizan", "qunfudhah", "wajh", "duba", "haql", "umluj", "yanbu"}) CHECK(gMap.site(s)->sea == red);
    for (const char* s : {"jubail", "khafji"}) CHECK(gMap.site(s)->sea == gulf);
    CHECK(gMap.site("riyadh")->sea == 0 && gMap.site("makkah")->sea == 0);
    CHECK(gMap.surface(kOffJeddah) == 0 && gMap.height(kOffJeddah) < 0);
    CHECK(gMap.moveCost(MoveClass::Ship, gMap.index(kOffJeddah)) == 10);
    CHECK(gMap.moveCost(MoveClass::Ship, gMap.index(at("jeddah"))) == 0 && gMap.moveCost(MoveClass::Foot, gMap.index(kOffJeddah)) == 0);
}

void ship_yard_stands_on_the_shore_of_every_coastal_city() {
    for (const char* city : kCoast) {
        World w(gData, gMap, coast("riyadh", "tabuk"));
        w.spawnUnit(0, UnitType::Rifle, at(city));
        run(w, 10);  // the city is taken
        w.grant(0, 2);
        CHECK(!placeYard(w, 0, city));  // no factory yet
        give(w, 0, BuildingType::Power);
        give(w, 0, BuildingType::Factory);
        int spots = 0;
        const bool ok = placeYard(w, 0, city, &spots);
        if (!ok || spots < 4) std::printf("    %s: %d places\n", city, spots);
        CHECK(ok && spots >= 4);
        const Building* y = find(w, 0, BuildingType::Shipyard);
        if (!y) continue;
        const Vec2 out = w.harbour(*y);
        CHECK(gMap.region(MoveClass::Ship, gMap.index(out)) == gMap.site(city)->sea && w.distanceTo(*y, out) < 3);
        run(w, 27);
        CHECK(y->done());
    }
    World w(gData, gMap, coast("jeddah"));
    w.grant(0, 2);
    give(w, 0, BuildingType::Factory);
    CHECK(w.canPlace(0, BuildingType::Shipyard, 90, 243) == Result::NeedsCoast);  // open sea
    const Building* hq = find(w, 0, BuildingType::Hq);
    bool dry = false;
    for (int x = -12; x <= 12; ++x) dry = dry || w.canPlace(0, BuildingType::Shipyard, hq->cx + x, hq->cy + 7) == Result::NeedsCoast;
    CHECK(dry);
    // Another player's city gives no right to its shore.
    for (int y = -14; y <= 14; ++y) for (int x = -14; x <= 14; ++x)
        CHECK(w.canPlace(0, BuildingType::Shipyard, static_cast<int>(at("dammam").x) + x, static_cast<int>(at("dammam").y) + y) != Result::Ok);
}

void ship_yard_builds_repairs_and_calls_ships_home() {
    World w(gData, gMap, coast("jeddah"));
    w.grant(0, 2);
    give(w, 0, BuildingType::Power); give(w, 0, BuildingType::Power); give(w, 0, BuildingType::Factory);
    const EntityId early = w.spawnUnit(0, UnitType::Frigate, kOffJeddah);
    CHECK(w.execute(0, unitsTo(CommandType::Retreat, {early}, {})) == Result::NeedsShipyard);
    CHECK(placeYard(w, 0, "jeddah"));
    run(w, 27);
    const Building* y = find(w, 0, BuildingType::Shipyard);
    const EntityId yard = y->id;
    CHECK(w.execute(0, on(CommandType::Produce, yard, static_cast<uint8_t>(UnitType::Destroyer))) == Result::NeedsTech);
    CHECK(w.execute(0, on(CommandType::Produce, yard, static_cast<uint8_t>(UnitType::Mbt))) == Result::NeedsBuilding);
    CHECK(w.execute(0, on(CommandType::Produce, yard, static_cast<uint8_t>(UnitType::PatrolBoat))) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Produce, yard, static_cast<uint8_t>(UnitType::Frigate))) == Result::Ok);
    Command rally = on(CommandType::SetRally, yard);
    rally.pos = kOffJeddah;
    CHECK(w.execute(0, rally) == Result::Ok);
    run(w, 50);
    int ships = 0;
    for (const Unit& u : w.units()) {
        if (!u.alive || !gData[u.type].floats()) continue;
        ++ships;
        CHECK(gMap.terrain(gMap.index(u.pos)) == Terrain::Sea && distance(u.pos, kOffJeddah) < 6);
    }
    CHECK(ships == 3);
    // Hurt by an enemy, it is called home and repaired there for money.
    const EntityId foe = w.spawnUnit(1, UnitType::Destroyer, kOffJeddah + Vec2{-12, 0});
    run(w, 14);
    EntityId lame = 0;  // whichever ship it chose
    for (const Unit& u : w.units()) if (u.alive && u.owner == 0 && gData[u.type].floats() && u.hp < w.def(u).hp) lame = u.id;
    CHECK(lame);
    if (!lame) return;
    const float hurt = w.unit(lame)->hp;
    CHECK(w.execute(0, unitsTo(CommandType::Retreat, {lame}, {})) == Result::Ok);
    run(w, 40);
    CHECK(w.unit(lame) && w.distanceTo(*w.building(yard), w.unit(lame)->pos) < 5 && w.unit(lame)->hp > hurt);
    CHECK(-w.player(0).ledger.total(LedgerReason::Repair) > 0);
    (void)foe;
}

void ship_sails_only_where_there_is_water() {
    World w(gData, gMap, coast("jeddah"));
    const EntityId id = w.spawnUnit(0, UnitType::PatrolBoat, kOffJeddah);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {id}, at("riyadh"))) == Result::Unreachable);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {id}, {330, 120})) == Result::Unreachable);  // the Gulf is another sea
    CHECK(w.execute(0, unitsTo(CommandType::Move, {id}, at("jizan"))) == Result::Ok);  // stops off the shore
    bool wet = true;
    for (int s = 0; s < 70; ++s) { run(w, 1); wet = wet && gMap.terrain(gMap.index(w.unit(id)->pos)) == Terrain::Sea; }
    CHECK(wet);
    CHECK(distance(w.unit(id)->pos, at("jizan")) < 6);
    // A mixed group: everyone goes as near as they can.
    const EntityId tank = w.spawnUnit(0, UnitType::Mbt, at("jeddah") + Vec2{3, 0}), ship = w.spawnUnit(0, UnitType::Destroyer, kOffJeddah);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {tank, ship}, {96, 252})) == Result::Ok);
    run(w, 20);
    CHECK(gMap.terrain(gMap.index(w.unit(tank)->pos)) != Terrain::Sea && gMap.terrain(gMap.index(w.unit(ship)->pos)) == Terrain::Sea);
    CHECK(distance(w.unit(ship)->pos, {96, 252}) < 2);
}

void ship_guns_reach_the_shore_and_the_shore_fires_back() {
    World w(gData, gMap, coast("riyadh", "tabuk"));
    const Vec2 jeddah = at("jeddah");
    const EntityId ship = w.spawnUnit(0, UnitType::Destroyer, kOffJeddah + Vec2{3, 0});
    const EntityId scout = w.spawnUnit(0, UnitType::PatrolBoat, kOffJeddah + Vec2{5, 8});
    const EntityId turret = w.spawnBuilding(1, BuildingType::Turret, static_cast<int>(jeddah.x) - 2, static_cast<int>(jeddah.y) + 5, true);
    CHECK(w.execute(0, on(CommandType::Attack, turret)) != Result::Ok);  // no units named
    run(w, 1);
    Command c = on(CommandType::Attack, turret);
    c.units = {ship};
    CHECK(w.execute(0, c) == Result::Ok);
    run(w, 60);
    CHECK(!w.building(turret));
    CHECK(w.unit(ship) && gMap.terrain(gMap.index(w.unit(ship)->pos)) == Terrain::Sea);
    // Tanks on the beach hit a ship that comes close, submarines they cannot touch.
    const float ship0 = w.unit(ship)->hp;
    const int beach = w.nav().nearestPassable(MoveClass::Tracked, w.unit(ship)->pos, 0, 20);
    Vec2 near = gMap.centre(beach);
    const EntityId tank = w.spawnUnit(1, UnitType::Mbt, near);
    c = unitsTo(CommandType::Move, {ship}, near);
    CHECK(w.execute(0, c) == Result::Ok);
    run(w, 12);
    CHECK(!w.unit(ship) || w.unit(ship)->hp < ship0);
    CHECK(!gData.harms(gData[UnitType::Mbt].weapon, Armor::Submarine) && !gData.harms(gData[UnitType::Submarine].weapon, Armor::Heavy) && !gData.harms(gData[UnitType::Submarine].weapon, Armor::Building));
    (void)scout; (void)tank;
}

void ship_submarine_is_hidden_until_sonar_or_its_own_shot() {
    World w(gData, gMap, coast("riyadh", "tabuk"));
    const EntityId sub = w.spawnUnit(1, UnitType::Submarine, kOffJeddah);
    const EntityId lander = w.spawnUnit(0, UnitType::LandingShip, kOffJeddah + Vec2{6, 0});  // sees that far, has no sonar
    w.execute(1, unitsTo(CommandType::Stop, {sub}, {}));
    w.tick(); w.tick(); w.tick(); w.tick(); w.tick();
    CHECK(w.vision(0, w.unit(sub)->pos) == 2 && !w.sees(0, *w.unit(sub)) && w.sees(1, *w.unit(sub)));
    Command c = on(CommandType::Attack, sub);
    const EntityId frigate = w.spawnUnit(0, UnitType::Frigate, kOffJeddah + Vec2{20, 0});  // too far to hear it
    c.units = {frigate};
    CHECK(w.execute(0, c) == Result::NotVisible);
    bool shown = false;
    for (int i = 0; i < 10 * kTicksPerSecond && !shown; ++i) { w.tick(); shown = w.unit(sub) && w.sees(0, *w.unit(sub)); }
    CHECK(shown);  // the torpedo gave it away
    CHECK(w.unit(sub)->surfaced > 0);
    run(w, World::kSurfaceSeconds + 0.5f);
    CHECK(!w.unit(lander) || w.unit(lander)->hp < gData[UnitType::LandingShip].hp);
    CHECK(!w.sees(0, *w.unit(sub)));  // and it is gone again
    // Frigates hunt it down.
    const EntityId second = w.spawnUnit(0, UnitType::Frigate, kOffJeddah + Vec2{20, 3});
    w.execute(0, unitsTo(CommandType::AttackMove, {frigate, second}, kOffJeddah));
    run(w, 45);
    CHECK(!w.unit(sub));
    // A helicopter dips its sonar too; a jet hears nothing.
    CHECK(gData[UnitType::Helicopter].sonar > 0 && gData[UnitType::Fighter].sonar == 0);
    CHECK(gData.harms(gData[UnitType::Helicopter].weapon, Armor::Submarine));
}

void ship_carries_troops_across_the_sea() {
    World w(gData, gMap, coast("jeddah", "riyadh"));
    const Vec2 quay = gMap.centre(w.nav().nearestPassable(MoveClass::Tracked, kOffJeddah, 0, 30));
    const EntityId ship = w.spawnUnit(0, UnitType::LandingShip, kOffJeddah);
    std::vector<EntityId> troops{w.spawnUnit(0, UnitType::Mbt, quay + Vec2{3, 0}), w.spawnUnit(0, UnitType::Ifv, quay + Vec2{4, 1})};
    for (int i = 0; i < 5; ++i) troops.push_back(w.spawnUnit(0, UnitType::Rifle, quay + Vec2{5, static_cast<float>(i) - 2}));  // 3 + 2 + 5: two more than there is room for
    const int before = w.headcount(0);
    Command c = on(CommandType::Board, ship);
    c.units = troops;
    CHECK(w.execute(0, c) == Result::Ok);
    run(w, 30);
    const Unit* s = w.unit(ship);
    CHECK(w.room(*s) == 0 && w.headcount(0) == before);
    int ashore = 0;
    for (EntityId id : troops) ashore += w.unit(id) != nullptr;
    CHECK(ashore == 2);
    for (EntityId id : troops) if (w.unit(id)) { c.units = {id}; CHECK(w.execute(0, c) == Result::NoRoom); }
    // Down the coast to Al Qunfudhah, where the infantry takes the city.
    c = unitsTo(CommandType::Land, {ship}, at("qunfudhah"));
    CHECK(w.execute(0, c) == Result::Ok);
    run(w, 5);
    CHECK(w.room(*w.unit(ship)) == 0);  // nobody steps off before it gets there
    run(w, 55);
    CHECK(w.unit(ship)->riders.empty() && w.headcount(0) == before);
    int landed = 0;
    for (const Unit& u : w.units()) landed += u.alive && u.owner == 0 && gData[u.type].walks() && distance(u.pos, at("qunfudhah")) < 12;
    CHECK(landed == static_cast<int>(troops.size()) - 2);
    run(w, 15);
    CHECK(w.siteStates()[static_cast<size_t>(gMap.site("qunfudhah") - gMap.sites.data())].owner == 0);
    CHECK(w.execute(0, c) == Result::NotYours);  // nobody left on board
}

void ship_that_sinks_takes_its_troops_along() {
    World w(gData, gMap, coast("jeddah", "tabuk"));
    const Vec2 quay = gMap.centre(w.nav().nearestPassable(MoveClass::Tracked, kOffJeddah, 0, 30));
    const EntityId ship = w.spawnUnit(0, UnitType::LandingShip, kOffJeddah);
    std::vector<EntityId> troops;
    for (int i = 0; i < 4; ++i) troops.push_back(w.spawnUnit(0, UnitType::Rifle, quay + Vec2{3, static_cast<float>(i)}));
    Command c = on(CommandType::Board, ship);
    c.units = troops;
    CHECK(w.execute(0, c) == Result::Ok);
    run(w, 25);
    CHECK(w.unit(ship)->riders.size() == 4);
    CHECK(w.execute(1, c) == Result::NotYours);
    Command stolen = c;
    stolen.units = {w.spawnUnit(1, UnitType::Rifle, quay + Vec2{6, 0})};
    CHECK(w.execute(1, stolen) == Result::BadTarget);  // not their ship
    w.execute(0, unitsTo(CommandType::Move, {ship}, kOffJeddah));
    run(w, 6);
    const int lost = w.player(0).stats.unitsLost;
    for (int i = 0; i < 3; ++i) w.spawnUnit(1, UnitType::Submarine, kOffJeddah + Vec2{-6, static_cast<float>(i) * 3 - 3});
    run(w, 20);
    CHECK(!w.unit(ship) && w.player(0).stats.unitsLost == lost + 5);
}

void ship_does_not_hold_a_city() {
    World w(gData, gMap, coast("riyadh", "tabuk"));
    const Vec2 haql = at("haql");
    const int cell = w.nav().nearestPassable(MoveClass::Ship, haql, 0, 4);
    CHECK(cell >= 0 && distance(gMap.centre(cell), haql) < World::kCaptureRadius);
    w.spawnUnit(0, UnitType::PatrolBoat, gMap.centre(cell));
    run(w, 15);
    CHECK(w.siteStates()[static_cast<size_t>(gMap.site("haql") - gMap.sites.data())].owner == kNeutral);
}

// What happened at sea in a match between two computer players.
struct SeaLog { int yards[2] = {}, ships[2][kUnitTypes] = {}, sunk[2] = {}, landed[2] = {}, taken[2] = {}; };
SeaLog seaWar(uint64_t seed, const char* a, const char* b, Difficulty da, Difficulty db, float minutes, bool print) {
    Setup s = duel(seed);
    s.startSites = {a, b};
    World w(gData, gMap, s);
    AiPlayer one(0, da, seed * 2 + 1), two(1, db, seed * 2 + 2);
    SeaLog log;
    std::set<EntityId> marines;
    for (int i = 0; i < static_cast<int>(minutes * 60 * kTicksPerSecond) && !w.over(); ++i) {
        one.tick(w); two.tick(w);
        w.tick();
        for (const Event& e : w.events()) {
            if (e.owner > 1) continue;
            if (e.type == EventType::BuildingDone && gData.buildings[e.what].coast) { ++log.yards[e.owner]; if (print) std::printf("  %5.1f P%d yard at %.0f,%.0f\n", w.seconds() / 60, e.owner, e.pos.x, e.pos.y); }
            if (e.type == EventType::UnitBuilt && gData.units[e.what].floats()) { ++log.ships[e.owner][e.what]; if (print) std::printf("  %5.1f P%d %s\n", w.seconds() / 60, e.owner, gData.units[e.what].id.c_str()); }
            if (e.type == EventType::UnitDied && gData.units[e.what].floats()) { ++log.sunk[e.owner]; if (print) std::printf("  %5.1f P%d lost a %s at %.0f,%.0f\n", w.seconds() / 60, e.owner, gData.units[e.what].id.c_str(), e.pos.x, e.pos.y); }
            if (e.type == EventType::Landed) { ++log.landed[e.owner]; marines.insert(e.id); if (print) std::printf("  %5.1f P%d landed a %s at %.0f,%.0f\n", w.seconds() / 60, e.owner, gData.units[e.what].id.c_str(), e.pos.x, e.pos.y); }
            if (e.type == EventType::SiteTaken) {
                bool sea = false;
                for (const Unit& u : w.units()) sea = sea || (u.alive && marines.count(u.id) && distance(u.pos, e.pos) < 4);
                log.taken[e.owner] += sea;
                if (print && gMap.sites[e.what].sea) std::printf("  %5.1f P%d took %s%s\n", w.seconds() / 60, e.owner, gMap.sites[e.what].id.c_str(), sea ? " from the sea" : "");
            }
        }
    }
    if (print) std::printf("  %s after %.1f min, winner %d\n", w.over() ? "over" : "open", w.seconds() / 60, w.over() ? w.winner() : -1);
    return log;
}

void ship_battle_saved_at_sea_goes_on_exactly() {
    World a(gData, gMap, coast("jeddah", "tabuk"));
    AiPlayer ai(1, Difficulty::Normal, 5);
    const Vec2 quay = gMap.centre(a.nav().nearestPassable(MoveClass::Tracked, kOffJeddah, 0, 30));
    const EntityId ship = a.spawnUnit(0, UnitType::LandingShip, kOffJeddah);
    Command c = on(CommandType::Board, ship);
    for (int i = 0; i < 4; ++i) c.units.push_back(a.spawnUnit(0, UnitType::Rifle, quay + Vec2{3, static_cast<float>(i)}));
    a.execute(0, c);
    a.spawnUnit(0, UnitType::Frigate, kOffJeddah + Vec2{0, 6});
    a.spawnUnit(1, UnitType::Submarine, kOffJeddah + Vec2{-7, 3});
    a.spawnUnit(1, UnitType::Destroyer, kOffJeddah + Vec2{-14, 0});
    run(a, 12);
    std::string client = "x";
    const std::string bytes = saveBattle(a, ai, client);
    World b(gData, gMap, coast("jeddah", "tabuk"));
    AiPlayer other(1, Difficulty::Easy, 1);
    CHECK(loadBattle(bytes, b, other, client));
    CHECK(a.hash() == b.hash());
    for (World* w : {&a, &b}) { w->execute(0, unitsTo(CommandType::Land, {ship}, at("qunfudhah"))); run(*w, 30); }
    CHECK(a.hash() == b.hash());
}

// Two computer players on the coast fight for the sea with everything there is; on easy nobody goes there.
void ai_hard_builds_behind_its_headquarters() {
    World w(gData, gMap, duel(5));
    AiPlayer ai[2] = {{0, Difficulty::Hard, 1}, {1, Difficulty::Hard, 2}};
    const Vec2 hq[2] = {find(w, 0, BuildingType::Hq)->pos, find(w, 1, BuildingType::Hq)->pos};
    for (int i = 0; i < 6 * 60 * kTicksPerSecond; ++i) { ai[0].tick(w); ai[1].tick(w); w.tick(); }
    for (int p = 0; p < 2; ++p) {
        float ahead = 0;
        int n = 0;
        for (const Building& b : w.buildings()) {
            if (!b.alive || b.owner != p || distance(b.pos, hq[p]) > 25) continue;
            const float side = dot(b.pos - hq[p], hq[1 - p] - hq[p]) / distance(hq[0], hq[1]);
            if (b.type == BuildingType::Turret) CHECK(side > 0);
            else if (b.type == BuildingType::Power || b.type == BuildingType::Factory || b.type == BuildingType::Barracks) { ahead += side; ++n; }
        }
        CHECK(n >= 4 && ahead / static_cast<float>(n) < -2);
    }
}

void ai_hard_fleet_gathers_before_it_answers() {
    World w(gData, gMap, coast("riyadh", "jeddah"));
    w.grant(1, 2);
    give(w, 1, BuildingType::Power); give(w, 1, BuildingType::Factory);
    CHECK(placeYard(w, 1, "jeddah"));
    run(w, gData[BuildingType::Shipyard].buildTime + 2);
    AiPlayer ai(1, Difficulty::Hard, 1);
    std::vector<EntityId> fleet;
    const Vec2 harbour = w.harbour(*find(w, 1, BuildingType::Shipyard)), far = at("wajh") + Vec2{-12, 0};
    for (int i = 0; i < 2; ++i) fleet.push_back(w.spawnUnit(1, UnitType::Frigate, harbour + Vec2{-2.0f * static_cast<float>(i), 0}));
    for (int i = 0; i < 6; ++i) fleet.push_back(w.spawnUnit(1, UnitType::Frigate, far + Vec2{0, 2.0f * static_cast<float>(i)}));
    const Vec2 foe = harbour + Vec2{-20, 0};
    for (int i = 0; i < 4; ++i) w.spawnUnit(0, UnitType::Destroyer, foe + Vec2{0, 2.5f * static_cast<float>(i)});
    const auto sent = [&] { int n = 0; for (EntityId id : fleet) if (const Unit* u = w.unit(id)) n += u->order.type == OrderType::AttackMove && distance(u->order.goal, harbour) > 12; return n; };
    for (int i = 0; i < 4 * kTicksPerSecond; ++i) { ai.tick(w); w.tick(); }
    CHECK(sent() == 0);  // two against four: the others come home first
}

void ai_goes_to_sea() {
    const SeaLog log = seaWar(25, "riyadh", "tabuk", Difficulty::Hard, Difficulty::Hard, 22, false);
    const auto count = [&](int p, UnitType t) { return log.ships[p][static_cast<size_t>(t)]; };
    for (int p : {0, 1}) {
        CHECK(log.yards[p] >= 1);
        CHECK(count(p, UnitType::PatrolBoat) + count(p, UnitType::Frigate) + count(p, UnitType::Destroyer) + count(p, UnitType::Submarine) >= 3);
        CHECK(count(p, UnitType::LandingShip) >= 1);
        CHECK(log.landed[p] >= 4);
    }
    CHECK(log.taken[0] + log.taken[1] >= 2);
    CHECK(log.sunk[0] + log.sunk[1] >= 2);
    const SeaLog calm = seaWar(11, "jeddah", "tabuk", Difficulty::Easy, Difficulty::Easy, 12, false);
    CHECK(calm.yards[0] + calm.yards[1] == 0);
}

// Orders to the fleet, troops on the way to a ship and landings under way survive saving.
void ai_saved_naval_war_goes_on_exactly() {
    Setup s = duel(11);
    s.startSites = {"jeddah", "tabuk"};
    World a(gData, gMap, s), b(gData, gMap, s);
    AiPlayer one(0, Difficulty::Hard, 23), two(1, Difficulty::Hard, 24), other(0, Difficulty::Easy, 1), another(1, Difficulty::Easy, 1);
    const auto on = [](World& w, AiPlayer& x, AiPlayer& y, int seconds) { for (int i = 0; i < seconds * kTicksPerSecond; ++i) { x.tick(w); y.tick(w); w.tick(); } };
    on(a, one, two, 7 * 60);
    int ships = 0, aboard = 0;
    for (int i = 0; i < 420 && !(ships >= 3 && aboard); ++i) {  // wait until there is a fleet and one of its ships carries troops
        on(a, one, two, 1);
        ships = aboard = 0;
        for (const Unit& u : a.units()) if (u.alive && gData[u.type].floats()) { ++ships; aboard += static_cast<int>(u.riders.size()); }
    }
    CHECK(ships >= 3 && aboard >= 1);
    std::string client;
    CHECK(loadBattle(saveBattle(a, one, ""), b, other, client));
    World spare(gData, gMap, s);
    CHECK(loadBattle(saveBattle(a, two, ""), spare, another, client));
    for (int i = 0; i < 4; ++i) {
        on(a, one, two, 20);
        on(b, other, another, 20);
        CHECK(a.hash() == b.hash());
    }
    CHECK(saveBattle(a, one, "") == saveBattle(b, other, ""));
    CHECK(saveBattle(a, two, "") == saveBattle(b, another, ""));
}

// ---------------------------------------------------------------- missions

// Plays a mission the way a careful beginner would: a computer commander runs the base, if there is one,
// and all fighting troops go together from one open goal to the next. Everything goes through execute().
class MissionPlayer {
public:
    MissionPlayer(const MissionDef& m, Difficulty skill, uint64_t seed) : def_(m), base_(0, skill, seed) {}
    void tick(World& w) {
        const bool base = def_.sides[0].base();
        if (base) base_.tick(w);
        if (w.now() % (4 * kTicksPerSecond) != 0) return;
        std::vector<EntityId> army, warships, ships, convoy, wing;
        for (const Unit& u : w.units()) {
            if (!u.alive || u.owner != 0) continue;
            const UnitDef& d = gData[u.type];
            if (d.flies()) { if (gData.harmsGround(d.weapon) && u.flight == Flight::Parked && w.ready(u) && u.ammo >= static_cast<float>(d.ammo) * 0.9f) wing.push_back(u.id); }
            else if (d.hold) ships.push_back(u.id);
            else if (d.floats()) warships.push_back(u.id);
            else if (d.weapon.armed()) army.push_back(u.id);
            else convoy.push_back(u.id);
        }
        Vec2 centre;
        for (EntityId id : army) centre = centre + w.unit(id)->pos * (1.0f / static_cast<float>(army.size()));
        // A few stay at home; the rest leave together once there are enough of them, and come back when most are lost.
        const Building* hq = nullptr;
        for (const Building& b : w.buildings()) if (b.alive && b.owner == 0 && b.type == BuildingType::Hq) hq = &b;
        if (hq) {
            std::sort(army.begin(), army.end(), [&](EntityId a, EntityId b) { return distance(w.unit(a)->pos, hq->pos) > distance(w.unit(b)->pos, hq->pos); });
            bool besieged = false;
            for (size_t i = 0; i < def_.goals.size(); ++i) besieged = besieged || (def_.goals[i].kind == Goal::Kind::Survive && w.progress().goals[i].status == MissionState::Status::Open);
            army.resize(army.size() - std::min(army.size(), std::max<size_t>(5, besieged ? army.size() * 2 / 3 : 0)));
            // Those who are trained while the others are away wait for the next march instead of following one by one.
            const auto worth = [&] { float v = 0; for (EntityId id : army) v += static_cast<float>(gData[w.unit(id)->type].cost) / kCredit; return v; };
            if (out_) std::erase_if(army, [&](EntityId id) { return !gone_.count(id); });
            if (!out_ && worth() >= need_) { out_ = true; left_ = worth(); gone_ = std::set<EntityId>(army.begin(), army.end()); }
            else if (out_ && worth() < left_ * 0.3f) { out_ = false; need_ = std::min(need_ * 1.4f, 16000.0f); }
        }
        // Against another commander the computer's own plan of attack is the better one.
        // Without a base nothing replaces the troops: between two fights they are repaired where that is possible.
        if (!hq && !army.empty()) {
            float hp = 0, full = 0;
            bool fighting = false, shop = false;
            for (EntityId id : army) { const Unit& u = *w.unit(id); fighting = fighting || u.target; if (gData[u.type].armor != Armor::Infantry) { hp += u.hp; full += gData[u.type].hp; } }
            for (const Building& b : w.buildings()) shop = shop || (b.alive && b.owner == 0 && b.type == BuildingType::Repair && distance(b.pos, centre) < 30);
            if (!resting_ && shop && !fighting && hp < full * 0.8f) { resting_ = true; since_ = w.now(); Command c; c.type = CommandType::Retreat; c.units = army; w.execute(0, c); }
            if (resting_ && (hp > full * 0.95f || w.now() - since_ > 90 * kTicksPerSecond)) resting_ = false;
        }
        const bool march = !resting_ && (!hq || out_) && (!def_.sides[1].base() || w.player(1).defeated);

        // Goals in the order of the file, the bonus ones when nothing else is open or when they lie on the way.
        int main = -1, side = -1;
        for (size_t i = 0; i < def_.goals.size(); ++i) {
            const Goal& g = def_.goals[i];
            if (w.progress().goals[i].status != MissionState::Status::Open) continue;
            if (g.kind == Goal::Kind::Have) for (const Building& b : w.buildings()) {
                int coming = 0;
                for (const Building& o : w.buildings()) if (o.alive && o.owner == 0) for (const QueueItem& q : o.queue) coming += static_cast<int>(q.type) == g.type;
                Command c;
                c.type = CommandType::Produce;
                c.target = b.id;
                c.what = static_cast<uint8_t>(g.type);
                if (b.alive && b.owner == 0 && w.progress().goals[i].have + coming < g.count) w.execute(0, c);
            }
            if (g.condition() || (w.goalPlaces(i).empty() && g.kind != Goal::Kind::Kill)) continue;
            int& pick = g.bonus ? side : main;
            if (pick < 0) pick = static_cast<int>(i);
        }
        const int now = main >= 0 ? main : side;
        const auto order = [&](CommandType t, std::vector<EntityId> ids, Vec2 at) {
            std::erase_if(ids, [&](EntityId id) { const Unit& u = *w.unit(id); return u.target || (u.order.type != OrderType::Idle && distance(u.order.goal, at) < 3); });
            Command c;
            c.type = t;
            c.units = ids;
            c.pos = at;
            if (!ids.empty()) w.execute(0, c);
        };
        if (now < 0) return;
        const Goal& g = def_.goals[static_cast<size_t>(now)];
        std::vector<Vec2> places = w.goalPlaces(static_cast<size_t>(now));
        const auto nearest = [&](Vec2 from) { Vec2 best = places[0]; for (Vec2 p : places) if (distance(p, from) < distance(best, from)) best = p; return best; };
        if (!places.empty()) {
            const Vec2 at = nearest(centre);
            if (march && !army.empty()) order(CommandType::AttackMove, army, at);
            // Aircraft wait until no missile site covers the target.
            bool covered = false;
            for (const Building& b : w.buildings()) covered = covered || (b.alive && b.owner == 1 && b.type == BuildingType::Sam && distance(b.pos, at) < gData[BuildingType::Sam].weapon.range + 6);
            if (wing.size() >= 3 && !covered && g.kind == Goal::Kind::Destroy) order(CommandType::AttackMove, wing, at);
            // Unarmed vehicles that have to arrive follow once the troops hold the place.
            if (g.kind == Goal::Kind::Reach) {
                int there = 0;
                for (EntityId id : army) there += distance(w.unit(id)->pos, at) < 12;
                bool threat = false;  // anyone in sight on the way
                for (const Unit& u : w.units()) threat = threat || (u.alive && u.owner == 1 && w.sees(0, u) && !convoy.empty() && distance(u.pos, at) + distance(u.pos, w.unit(convoy[0])->pos) < distance(at, w.unit(convoy[0])->pos) + 14);
                if (!threat && there * 2 >= static_cast<int>(army.size())) order(CommandType::Move, convoy, at);
            }
        }
        // The fleet goes for the enemy's ships and coast; troops land when no gun covers the shore any more.
        if (!warships.empty()) {
            Vec2 at = places.empty() ? Vec2{} : nearest(w.unit(warships[0])->pos);
            if (places.empty()) for (const auto& b : def_.structures) if (b.owner == 1 && b.type == BuildingType::Shipyard) at = b.near;
            if (at.x > 0 && (!hq || warships.size() >= 5 || (sailing_ && warships.size() >= 2))) { sailing_ = true; order(CommandType::AttackMove, warships, at); }
            else sailing_ = false;
        }
        if (g.kind == Goal::Kind::Take && !ships.empty()) {
            std::erase_if(ships, [&](EntityId id) { return w.unit(id)->riders.empty() || w.unit(id)->order.type == OrderType::Land; });
            Command c;
            c.type = CommandType::Land;
            c.units = ships;
            c.pos = nearest(centre);
            if (!ships.empty()) w.execute(0, c);
        }
        // Money that is left over buys more of the fleet the mission is about.
        if (g.kind == Goal::Kind::Kill && g.type == 2)
            for (const Building& b : w.buildings()) {
                Command c;
                c.type = CommandType::Produce;
                c.target = b.id;
                c.what = static_cast<uint8_t>(UnitType::Frigate);
                if (b.alive && b.owner == 0 && b.type == BuildingType::Shipyard && b.queue.empty()) w.execute(0, c);
            }
    }

private:
    const MissionDef& def_;
    AiPlayer base_;
    std::set<EntityId> gone_;
    bool out_ = false, sailing_ = false, resting_ = false;
    uint32_t since_ = 0;
    float need_ = 6500, left_ = 0;
};

struct MissionLog { bool over = false; int stars = 0; float minutes = 0; MissionState::Ending ending = MissionState::Ending::None; int cause = -1, lost = 0, killed = 0, peak = 0; };

MissionLog playMission(const MissionDef& m, Difficulty level, int skill, float minutes, uint64_t seed, bool print) {
    Setup s;
    s.seed = seed;
    s.mission = &m;
    s.level = level;
    World w(gData, gMap, s);
    AiPlayer foe(1, m.commander(level), seed * 2 + 2);
    MissionPlayer me(m, static_cast<Difficulty>(std::min(skill, 2)), seed * 2 + 1);
    MissionLog log;
    std::map<std::string, int> fell;  // the player's losses by type and nearest city
    while (!w.over() && w.seconds() < minutes * 60) {
        if (skill < 3) me.tick(w);
        foe.tick(w);
        w.tick();
        for (const Event& e : w.events()) {
            if (!print) continue;
            if (e.type == EventType::UnitDied && e.owner == 0) {
                const Site* near = &gMap.sites[0];
                for (const Site& s : gMap.sites) if (distance(s.pos, e.pos) < distance(near->pos, e.pos)) near = &s;
                ++fell[gData.units[e.what].id + "@" + near->id];
            }
            if (e.type == EventType::BuildingDestroyed && e.owner == 0) std::printf("  %5.1f lost %s\n", w.seconds() / 60, gData.buildings[e.what].id.c_str());
            const char* what = e.type == EventType::GoalSet ? "set" : e.type == EventType::GoalDone ? "DONE" : e.type == EventType::GoalFailed ? "FAILED" : nullptr;
            if (what) std::printf("  %5.1f goal %s %s\n", w.seconds() / 60, m.goals[e.what].id.c_str(), what);
            if (e.type == EventType::Message) std::printf("  %5.1f %s\n", w.seconds() / 60, m.cues[e.what].en.c_str());
            if (e.type == EventType::SiteTaken) std::printf("  %5.1f P%d took %s\n", w.seconds() / 60, e.owner, gMap.sites[e.what].id.c_str());
        }
        if (w.now() % (60 * kTicksPerSecond) == 0) {
            int n[2] = {}, scripted = 0;
            for (const Unit& u : w.units()) if (u.alive) { ++n[u.owner]; scripted += u.scripted; }
            log.peak = std::max(log.peak, n[0] + n[1]);
            if (print) {
                std::printf("  %5.1f units %d:%d (%d scripted) money %lld income %.0f lost %d killed %d |", w.seconds() / 60, n[0], n[1], scripted, static_cast<long long>(w.player(0).ledger.balance() / kCredit),
                            static_cast<double>(w.player(0).incomePerSecond) / kCredit, w.player(0).stats.unitsLost, w.player(0).stats.unitsKilled);
                for (size_t i = 0; i < m.goals.size(); ++i) std::printf(" %s %d/%d%s", m.goals[i].id.c_str(), w.progress().goals[i].have, w.progress().goals[i].need, w.progress().goals[i].status == MissionState::Status::Hidden ? "?" : "");
                std::printf("\n");
            }
        }
    }
    if (print) { std::printf("  fell:"); for (const auto& [k, n] : fell) if (n > 2) std::printf(" %s %d", k.c_str(), n); std::printf("\n"); }
    log.over = w.over();
    log.stars = w.stars();
    log.minutes = w.seconds() / 60;
    log.ending = w.progress().ending;
    log.cause = w.progress().cause;
    log.lost = w.player(0).stats.unitsLost;
    log.killed = w.player(0).stats.unitsKilled;
    return log;
}

// Everything the campaign file puts on the map really stands there, close to where it was meant to, and can fight.
void mission_forces_stand_where_they_should() {
    CHECK(gCampaign.missions.size() == 8);
    for (const MissionDef& m : gCampaign.missions) {
        for (const Difficulty level : {Difficulty::Easy, Difficulty::Hard}) {
            Setup s;
            s.mission = &m;
            s.level = level;
            const World w(gData, gMap, s);
            const auto complain = [&](const std::string& what) { std::printf("    %s: %s\n", m.id.c_str(), what.c_str()); CHECK(!"misplaced"); };
            for (int p : {0, 1}) {
                int wanted = m.sides[p].base() ? 4 : 0, have = 0, houses = m.sides[p].base(), stand = 0;  // a base comes with two rifle squads and a scout; refineries bring tankers later
                wanted -= m.sides[p].base();
                for (const Force& f : m.forces) if (f.owner == p) for (const Troop& t : f.troops) wanted += p ? MissionDef::scaled(t.count, level) : t.count;
                for (const auto& b : m.structures) houses += b.owner == p;
                for (const Unit& u : w.units()) have += u.alive && u.owner == p;
                for (const Building& b : w.buildings()) stand += b.alive && b.owner == p;
                if (have != wanted) complain("side " + std::to_string(p) + " has " + std::to_string(have) + " units instead of " + std::to_string(wanted));
                if (stand != houses) complain("side " + std::to_string(p) + " has " + std::to_string(stand) + " buildings instead of " + std::to_string(houses));
            }
            for (const auto& b : m.structures) {
                float near = 1e9f;
                for (const Building& x : w.buildings()) if (x.alive && x.type == b.type && x.owner == b.owner) near = std::min(near, distance(x.pos, b.near));
                if (near > 11) complain(gData[b.type].id + " stands " + std::to_string(near) + " cells away");
            }
            for (int p : {0, 1}) if (w.player(static_cast<PlayerId>(p)).lowPower()) complain("side " + std::to_string(p) + " starts without enough power");
            // Nobody waits in the middle of the other side's troops, and every way that has to be driven exists.
            for (const Unit& a : w.units())
                for (const Unit& b : w.units())
                    if (a.alive && b.alive && a.owner == 0 && b.owner == 1 && distance(a.pos, b.pos) < 14) complain(gData[a.type].id + " starts beside an enemy " + gData[b.type].id);
            for (const Building& a : w.buildings())
                for (const Unit& b : w.units())
                    if (a.alive && b.alive && a.owner == 0 && b.owner == 1 && distance(a.pos, b.pos) < 14) complain(gData[a.type].id + " stands beside an enemy " + gData[b.type].id);
        }
        for (const Cue& c : m.cues) {
            if (c.what != Cue::What::Wave) continue;
            for (const Troop& t : c.force.troops) {
                const MoveClass k = gData[t.type].move;
                Setup s;
                s.mission = &m;
                const World w(gData, gMap, s);
                const int a = w.nav().nearestPassable(k, c.force.from, 0, 6), b = w.nav().nearestPassable(k, c.force.to, 0, 14);
                if (a < 0 || b < 0 || gMap.region(k, a) != gMap.region(k, b)) { std::printf("    %s: a wave of %s has no way\n", m.id.c_str(), gData[t.type].id.c_str()); CHECK(!"no way"); }
            }
        }
    }
}

// A campaign of one mission: the least that a mission needs, and these lines.
Campaign lab(const std::string& lines) {
    Campaign c;
    const std::string e = c.load("mission lab\nname أ | a\nplace أ | a\nbrief أ | a\npin riyadh\npar 600\nfoe camp funds 1000\n" + lines, gData, gMap);
    if (!e.empty()) std::printf("    %s\n", e.c_str());
    CHECK(e.empty());
    return c;
}
Setup mission(const MissionDef& m, Difficulty level = Difficulty::Normal) { Setup s; s.mission = &m; s.level = level; return s; }
using GoalStatus = MissionState::Status;
using Ending = MissionState::Ending;

void mission_file_errors_name_their_line() {
    const auto problem = [](std::string text, const std::string& from, const std::string& to) {
        const size_t at = text.find(from);
        CHECK(at != std::string::npos);
        text.replace(at, from.size(), to);
        return Campaign{}.load(text, gData, gMap);
    };
    const auto names = [](const std::string& error, const char* what) {
        const bool ok = error.find(what) != std::string::npos && error.rfind("campaign.txt, ", 0) == 0;
        if (!ok) std::printf("    \"%s\" does not mention \"%s\"\n", error.c_str(), what);
        CHECK(ok);
    };
    CHECK(Campaign{}.load(gMissions, gData, gMap).empty());
    names(problem(gMissions, "me base hofuf", "me base atlantis"), "not a city");
    names(problem(gMissions, "me base hofuf", "me base makkah"), "not a city");  // the holy cities are never part of a war
    names(problem(gMissions, "funds 4000", "funds many"), "not a sensible number");
    names(problem(gMissions, "funds 4000", "funds -5"), "not a sensible number");
    names(problem(gMissions, "rifle:5", "archer:5"), "unknown type");
    names(problem(gMissions, "rifle:5", "rifle:500"), "too many");
    names(problem(gMissions, "goal wells after power", "goal wells after moon"), "no goal of this name");
    names(problem(gMissions, "goal wells", "goal power"), "two goals");
    names(problem(gMissions, "destroy camp", "destroy tent"), "nothing carries the tag");
    names(problem(gMissions, " | Open the wells", " Open the wells"), "both languages");
    names(problem(gMissions, "par 780", "part 780"), "unknown word");
    names(problem(gMissions, "goal kharj bonus", "goal kharj"), "bonus");
    names(problem(gMissions, "load=mbt:2+rifle:2", "load=mbt:9"), "no room");
    names(problem(gMissions, "take kharj", "take arar"), "outside the theatre");
    names(problem(gMissions, "mission convoy", "mission black_gold"), "name of its own");
    CHECK(Campaign{}.load("# nothing\n", gData, gMap) == "campaign.txt: no missions");
    CHECK(problem(gMissions, "funds 4000", "funds many").find("line ") != std::string::npos);
    // Random damage is either reported or gives a mission that can be played.
    Rng rng;
    int refused = 0;
    for (int i = 0; i < 150; ++i) {
        std::string s = gMissions;
        for (int k = 0; k < 3; ++k) s[rng.next() % s.size()] = static_cast<char>(32 + rng.next() % 96);
        if (i % 5 == 0) s.resize(rng.next() % s.size());
        Campaign c;
        if (!c.load(s, gData, gMap).empty()) { ++refused; continue; }
        if (i % 6) continue;
        World w(gData, gMap, mission(c.missions[rng.next() % c.missions.size()]));
        run(w, 2);
    }
    CHECK(refused > 30);
}

void mission_goals_open_in_turn_and_pay_once() {
    const Campaign c = lab("me base riyadh funds 5000\n"
                           "goal first reward 500 build power 1 : أ | a\ngoal second after first reward 300 have ifv 2 : أ | a\n"
                           "goal city after second take kharj : أ | a\ngoal extra bonus reward 100 survive 5 : أ | a\n"
                           "cue 1 warn أ | early\ncue after first 2 say أ | later\ncue after first 3 every 5 until second wave me riyadh:0,-9 riyadh:6,-9 rifle:2\n");
    World w(gData, gMap, mission(c.missions[0]));
    int set = 0, done = 0, said = 0, help = 0;
    const auto play = [&](float seconds) {
        for (int i = 0; i < static_cast<int>(seconds * kTicksPerSecond) && !w.over(); ++i) {
            w.tick();
            for (const Event& e : w.events()) { set += e.type == EventType::GoalSet; done += e.type == EventType::GoalDone; said += e.type == EventType::Message; help += e.type == EventType::Reinforced; }
        }
    };
    const auto status = [&](size_t i) { return w.progress().goals[i].status; };
    const auto paid = [&] { return w.player(0).ledger.total(LedgerReason::Reward); };
    CHECK(status(0) == GoalStatus::Open && status(1) == GoalStatus::Hidden && status(2) == GoalStatus::Hidden && status(3) == GoalStatus::Open);
    play(3);
    CHECK(said == 1 && done == 0 && paid() == 0);
    play(4);
    CHECK(status(3) == GoalStatus::Done && paid() == 100 * kCredit);
    const Vec2 home = find(w, 0, BuildingType::Hq)->pos;
    CHECK(placeNear(w, 0, BuildingType::Power));
    play(5);
    CHECK(status(0) == GoalStatus::Open);  // under construction does not count
    play(10);
    CHECK(status(0) == GoalStatus::Done && status(1) == GoalStatus::Open && set == 1 && done == 2);
    CHECK(paid() == 600 * kCredit);
    play(9);
    CHECK(said == 2 && help >= 2);  // reinforcements come until the goal they help with is reached
    for (int i = 0; i < 2; ++i) w.spawnUnit(0, UnitType::Ifv, home + Vec2{6.0f + static_cast<float>(i), 6});
    play(1);
    CHECK(status(1) == GoalStatus::Done && status(2) == GoalStatus::Open && paid() == 900 * kCredit);
    CHECK(w.goalPlaces(2).size() == 1 && distance(w.goalPlaces(2)[0], at("kharj")) < 1 && w.goalPlaces(0).empty());
    const int helped = help;
    play(12);
    CHECK(help == helped && paid() == 900 * kCredit && !w.over());
    w.spawnUnit(0, UnitType::Rifle, at("kharj"));
    play(20);
    CHECK(w.over() && w.winner() == 0 && w.progress().ending == Ending::Won && w.stars() == 3);
    CHECK(w.player(0).ledger.sumOfTotals() == w.player(0).ledger.balance());
    CHECK(paid() == 900 * kCredit);
}

void mission_can_be_lost_in_every_way() {
    const std::string goals = "goal win take jeddah : أ | a\ngoal more bonus take taif : أ | a\n";
    const auto play = [](World& w, float seconds) { for (int i = 0; i < static_cast<int>(seconds * kTicksPerSecond) && !w.over(); ++i) w.tick(); };
    {   // the time runs out
        const Campaign c = lab("par 60\nlimit 70\nme camp funds 100\nunit me riyadh:0,-8 rifle:2\n" + goals);
        World w(gData, gMap, mission(c.missions[0]));
        play(w, 69);
        CHECK(!w.over());
        play(w, 3);
        CHECK(w.over() && w.winner() == 1 && w.progress().ending == Ending::TimeUp && w.stars() == 0);
    }
    {   // too few of those to protect are left; the bonus goal only costs its star
        const Campaign c = lab("me camp funds 100\nunit me riyadh:0,-8 tag=trucks tanker:3\ngoal some keep trucks 2 : أ | a\ngoal all bonus keep trucks 3 : أ | a\n" + goals);
        World w(gData, gMap, mission(c.missions[0]));
        play(w, 2);
        const Vec2 there = w.unit(w.progress().tags[1][0])->pos;
        for (int i = 0; i < 3; ++i) w.spawnUnit(1, UnitType::Mbt, there + Vec2{static_cast<float>(i) * 1.5f, -4});
        play(w, 60);
        CHECK(w.over() && w.progress().ending == Ending::GoalFailed && w.progress().cause == 0);
        CHECK(w.progress().goals[1].status == GoalStatus::Failed && w.standing(1) < 2);
    }
    {   // a city that has to be held falls
        const Campaign c = lab("me camp funds 100\nholds me kharj\nunit me riyadh:0,-8 rifle:2\ngoal city hold kharj : أ | a\n" + goals);
        World w(gData, gMap, mission(c.missions[0]));
        w.spawnUnit(1, UnitType::Rifle, at("kharj"));
        play(w, 40);
        CHECK(w.over() && w.progress().ending == Ending::GoalFailed && w.progress().cause == 0);
    }
    {   // nobody is left, and there is no base to send others
        const Campaign c = lab("me camp funds 100\nunit me riyadh:0,-8 rifle:1\n" + goals);
        World w(gData, gMap, mission(c.missions[0]));
        play(w, 2);
        CHECK(!w.over());
        for (int i = 0; i < 3; ++i) w.spawnUnit(1, UnitType::Ifv, at("riyadh") + Vec2{static_cast<float>(i) * 1.5f, -12});
        play(w, 60);
        CHECK(w.over() && w.progress().ending == Ending::ForceLost);
    }
    {   // the headquarters falls
        const Campaign c = lab("me base riyadh funds 100\n" + goals);
        World w(gData, gMap, mission(c.missions[0]));
        const Vec2 hq = find(w, 0, BuildingType::Hq)->pos;
        std::vector<EntityId> guns;
        for (int i = 0; i < 8; ++i) guns.push_back(w.spawnUnit(1, UnitType::Mbt, hq + Vec2{static_cast<float>(i % 4) * 1.5f - 2, static_cast<float>(i / 4) * 1.5f + 6}));
        for (int i = 0; i < 40 && !w.over(); ++i) { if (find(w, 0, BuildingType::Hq)) w.execute(1, strikeAt(guns, find(w, 0, BuildingType::Hq)->id)); play(w, 2); }
        CHECK(w.over() && w.progress().ending == Ending::BaseLost && w.winner() == 1);
    }
}

void mission_counts_what_was_brought_destroyed_and_sunk() {
    const Campaign c = lab("me camp funds 5000 tech 2\nunit me riyadh:0,-8 tag=trucks tanker:3\nunit me kharj:-8,0 mbt:4\nbuilding foe kharj:7,2 tag=post radar\nunit foe kharj:6,8 rifle:2\n"
                           "goal go reach riyadh:-16,-10 5 trucks 2 : أ | a\ngoal post destroy post : أ | a\ngoal some bonus kill land 2 : أ | a\ngoal keep keep trucks 3 : أ | a\n");
    World w(gData, gMap, mission(c.missions[0], Difficulty::Hard));
    run(w, 1);
    CHECK(w.progress().goals[0].have == 0 && w.progress().goals[0].need == 2 && w.progress().goals[1].need == 1);
    std::vector<EntityId> trucks = w.progress().tags[1], tanks;
    CHECK(trucks.size() == 3);
    trucks.pop_back();
    w.execute(0, unitsTo(CommandType::Move, trucks, at("riyadh") + Vec2{-16, -10}));
    run(w, 25);
    CHECK(w.progress().goals[0].status == GoalStatus::Done && w.progress().goals[1].status == GoalStatus::Open);
    for (const Unit& u : w.units()) if (u.alive && u.type == UnitType::Mbt) tanks.push_back(u.id);
    const EntityId post = w.progress().tags[2][0];
    CHECK(w.building(post) && w.goalPlaces(1).size() == 1);
    CHECK(w.execute(0, strikeAt(tanks, post)) != Result::Ok);  // the goal shows where it is, but nobody sees it yet
    for (int i = 0; i < 60 && !w.over(); ++i) { if (i % 5 == 0 && w.building(post)) w.execute(0, unitsTo(CommandType::AttackMove, tanks, w.building(post)->pos)); run(w, 1); }
    CHECK(w.over() && w.progress().ending == Ending::Won);
    CHECK(w.progress().goals[3].status == GoalStatus::Done);  // what had to be kept is fulfilled with the rest
    CHECK(w.stars() == (w.progress().kills[0] >= 2 ? 3 : 2));
}

void mission_limits_what_can_be_built_and_taken() {
    const Campaign c = lab("me base riyadh funds 90000\ntheatre 200 140 290 220\nforbid barracks ifv tech\ngoal win take kharj : أ | a\ngoal more bonus take quwayiyah : أ | a\n");
    World w(gData, gMap, mission(c.missions[0]));
    give(w, 0, BuildingType::Power);
    give(w, 0, BuildingType::Power);
    const EntityId works = give(w, 0, BuildingType::Factory), lab2 = give(w, 0, BuildingType::Research);
    const Building* hq = find(w, 0, BuildingType::Hq);
    run(w, 1);
    CHECK(w.execute(0, placeAt(BuildingType::Barracks, hq->cx + 6, hq->cy)) == Result::NotAllowed);
    CHECK(w.execute(0, on(CommandType::Produce, works, static_cast<uint8_t>(UnitType::Ifv))) == Result::NotAllowed);
    CHECK(w.execute(0, on(CommandType::Produce, works, static_cast<uint8_t>(UnitType::Recon))) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Research, lab2)) == Result::NotAllowed);
    CHECK(!w.open(at("jeddah")) && w.open(at("kharj")));
    w.spawnUnit(0, UnitType::Rifle, at("buraydah"));  // outside to the north
    w.spawnUnit(0, UnitType::Rifle, at("quwayiyah"));
    run(w, 30);
    CHECK(w.siteStates()[static_cast<size_t>(gMap.site("buraydah") - gMap.sites.data())].owner == kNeutral);
    CHECK(w.siteStates()[static_cast<size_t>(gMap.site("quwayiyah") - gMap.sites.data())].owner == 0);
    CHECK(w.player(0).stats.unitsBuilt == 1);
}

void mission_troops_guard_their_post_and_press_their_attack() {
    const Campaign c = lab("me camp funds 5000\nholds me riyadh\nunit me riyadh:0,-6 rifle:1\nunit foe hafar rifle:4 ifv:1\ngoal win take hafar : أ | a\ngoal more bonus take kharj : أ | a\n"
                           "cue 5 wave foe quwayiyah riyadh:0,-6 ifv:3\n");
    World w(gData, gMap, mission(c.missions[0]));
    const auto middle = [&] { Vec2 p; const auto& m = w.progress().squads[0].members; for (EntityId id : m) p = p + w.unit(id)->pos * (1.0f / static_cast<float>(m.size())); return p; };
    CHECK(w.progress().squads.size() == 1 && w.progress().squads[0].members.size() == 5);
    for (const Unit& u : w.units()) if (u.alive) CHECK(u.scripted == (u.owner == 1));
    run(w, 4);
    CHECK(distance(middle(), at("hafar")) < 5);  // nothing to do: they stay
    const EntityId bait = w.spawnUnit(0, UnitType::Recon, at("hafar") + Vec2{9, 0});
    const Vec2 before = middle();
    run(w, 2.5f);
    CHECK(distance(middle(), before) > 1.5f);  // they go for it
    w.execute(0, unitsTo(CommandType::Move, {bait}, at("hafar") + Vec2{45, 5}));
    run(w, 45);
    CHECK(!w.progress().squads.empty() && distance(middle(), at("hafar")) < 9);  // and do not run after it across the country
    // The attack came from the west meanwhile and overran the lone rifle squad.
    CHECK(w.over() || w.player(0).stats.unitsLost >= 1);
    // An opponent's commander does not take them over, and without a headquarters does nothing at all.
    World v(gData, gMap, mission(c.missions[0]));
    AiPlayer ai(1, Difficulty::Hard, 3);
    World u(gData, gMap, mission(c.missions[0]));
    for (int i = 0; i < 40 * kTicksPerSecond; ++i) { ai.tick(v); v.tick(); u.tick(); }
    CHECK(v.hash() == u.hash());
}

void mission_level_changes_the_enemy_not_the_rules() {
    MissionDef m;
    CHECK(m.commander(Difficulty::Easy) == Difficulty::Easy && m.commander(Difficulty::Normal) == Difficulty::Normal && m.commander(Difficulty::Hard) == Difficulty::Hard);
    m.foe = Difficulty::Hard;
    CHECK(m.commander(Difficulty::Easy) == Difficulty::Normal && m.commander(Difficulty::Hard) == Difficulty::Hard);
    CHECK(MissionDef::scaled(1, Difficulty::Easy) == 1 && MissionDef::scaled(4, Difficulty::Easy) == 3 && MissionDef::scaled(4, Difficulty::Normal) == 4 && MissionDef::scaled(4, Difficulty::Hard) == 5);
    for (const MissionDef& d : gCampaign.missions) {
        int foes[3] = {}, mine[3] = {};
        for (int l = 0; l < 3; ++l) {
            const World w(gData, gMap, mission(d, static_cast<Difficulty>(l)));
            for (const Unit& u : w.units()) if (u.alive) ++(u.owner ? foes : mine)[l];
            CHECK(w.player(0).ledger.balance() == d.sides[0].funds * (l ? 2 : 3) / 2);
            CHECK(w.player(1).ledger.balance() == d.sides[1].funds);
        }
        CHECK(mine[0] == mine[1] && mine[1] == mine[2] && foes[0] <= foes[1] && foes[1] <= foes[2]);
    }
}

// Saved in the middle and loaded into a new world, a mission goes on to the last bit as it would have.
void mission_saved_half_way_goes_on_exactly() {
    for (const char* id : {"convoy", "landing", "storm"}) {
        const MissionDef& m = *gCampaign.find(id);
        World a(gData, gMap, mission(m, Difficulty::Hard));
        AiPlayer x(1, m.commander(Difficulty::Hard), 5);
        MissionPlayer me(m, Difficulty::Normal, 3);
        for (int i = 0; i < 130 * kTicksPerSecond && !a.over(); ++i) { me.tick(a); x.tick(a); a.tick(); }
        const std::string bytes = saveBattle(a, x, "camera");
        std::string found, client;
        Difficulty level = Difficulty::Easy;
        CHECK(savedBattle(bytes, found, level) && found == id && level == Difficulty::Hard);
        World b(gData, gMap, mission(m, Difficulty::Hard));
        AiPlayer y(1, Difficulty::Easy, 1);
        CHECK(loadBattle(bytes, b, y, client) && client == "camera" && a.hash() == b.hash());
        CHECK(saveBattle(b, y, "camera") == bytes);
        for (int i = 0; i < 150 * kTicksPerSecond && !a.over(); ++i) { x.tick(a); y.tick(b); a.tick(); b.tick(); }
        CHECK(a.hash() == b.hash() && a.over() == b.over());
        CHECK(saveBattle(a, x, "") == saveBattle(b, y, ""));
        // It fits no other mission, no other level and no free battle.
        World other(gData, gMap, mission(gCampaign.missions[0], Difficulty::Hard)), easy(gData, gMap, mission(m, Difficulty::Easy)), free(gData, gMap, duel());
        CHECK(!loadBattle(bytes, other, y, client) && !loadBattle(bytes, easy, y, client) && !loadBattle(bytes, free, y, client));
    }
    World w(gData, gMap, duel());
    AiPlayer ai(1, Difficulty::Easy, 1);
    std::string found = "x";
    Difficulty level{};
    CHECK(savedBattle(saveBattle(w, ai, ""), found, level) && found.empty());
    CHECK(!savedBattle("", found, level) && !savedBattle("GCSV and more that makes no sense", found, level));
}

void mission_forged_save_cannot_crash() {
    const MissionDef& m = *gCampaign.find("landing");
    World a(gData, gMap, mission(m));
    AiPlayer x(1, Difficulty::Normal, 5);
    MissionPlayer me(m, Difficulty::Normal, 3);
    for (int i = 0; i < 100 * kTicksPerSecond; ++i) { me.tick(a); a.tick(); }
    const std::string good = saveBattle(a, x, "");
    Rng rng;
    int refused = 0;
    for (int i = 0; i < 160; ++i) {
        std::string s = good;
        // The state of the mission stands near the end, behind the units and the shots.
        for (int k = 0; k < 2; ++k) s[s.size() - 1 - rng.next() % 2600] = static_cast<char>(rng.next());
        uint64_t h = 1469598103934665603ull;
        for (size_t k = 16; k < s.size(); ++k) h = (h ^ static_cast<unsigned char>(s[k])) * 1099511628211ull;
        std::memcpy(s.data() + 8, &h, sizeof h);
        World w(gData, gMap, mission(m));
        AiPlayer y(1, Difficulty::Easy, 1);
        std::string client;
        if (!loadBattle(s, w, y, client)) { ++refused; continue; }
        for (int t = 0; t < 30; ++t) w.tick();
        for (size_t g = 0; g < m.goals.size(); ++g) w.goalPlaces(g);
    }
    CHECK(refused > 10);
}

// Every mission can be won at every level by someone who only gives orders a player can give. Not on every
// try at the hard one: up to six are made, beginning with a seed that is known to go well. Sines and cosines differ
// in the last digit between systems, so there a seed is another battle, and the seed that is known helps less.
void winAll(Difficulty level, size_t first, size_t last, uint64_t begin = 1, uint64_t tries = 6) {
    for (size_t i = first; i < last; ++i) {
        const MissionDef& m = gCampaign.missions[i];
        bool won = false;
        for (uint64_t n = 0; n < tries && !won; ++n) won = playMission(m, level, static_cast<int>(level), 35, 1 + (begin - 1 + n) % tries, false).ending == Ending::Won;
        if (!won) std::printf("    %s was not won\n", m.id.c_str());
        CHECK(won);
    }
}
void missions_are_won_easy_1_to_6() { winAll(Difficulty::Easy, 0, 6); }
void missions_are_won_easy_7_and_8() { winAll(Difficulty::Easy, 6, 8); }
void missions_are_won_normal_1_to_6() { winAll(Difficulty::Normal, 0, 6); }
void missions_are_won_normal_7() { winAll(Difficulty::Normal, 6, 7); }
void missions_are_won_normal_8() { winAll(Difficulty::Normal, 7, 8); }
void missions_are_won_hard_1_to_4() { winAll(Difficulty::Hard, 0, 4, 4); }
void missions_are_won_hard_5_and_6() { winAll(Difficulty::Hard, 4, 6); }
void missions_are_won_hard_7() { winAll(Difficulty::Hard, 6, 7, 3); }
// The automatic player wins the last one 5 times in 36 (7 in 48 as a Windows program), the same before cities had a
// state: with 40 tries, bad luck alone fails this once in 400 runs.
void missions_are_won_hard_8() { winAll(Difficulty::Hard, 7, 8, 2, 40); }

void waitAll(size_t first, size_t last) {
    for (size_t i = first; i < last; ++i) {
        const MissionLog r = playMission(gCampaign.missions[i], Difficulty::Easy, 3, 30, 1, false);
        CHECK(r.ending != Ending::Won);
        if (i > 0) CHECK(r.over);  // the first one lets its player take their time
    }
}
void missions_are_not_won_by_waiting_1_to_6() { waitAll(0, 6); }
void missions_are_not_won_by_waiting_7_and_8() { waitAll(6, 8); }

// ---------------------------------------------------------------------------------------- teams

Setup party(std::vector<std::string> cities, std::vector<uint8_t> teams) { Setup s; s.seed = 5; s.startSites = std::move(cities); s.teams = std::move(teams); s.fair = true; return s; }

void teams_share_sight_and_do_no_harm() {
    World w(gData, gMap, party({"riyadh", "tabuk", "hail"}, {0, 1, 0}));
    CHECK(w.allied(0, 2) && !w.allied(0, 1) && w.foe(0, 1) && !w.foe(0, 2) && !w.foe(0, kNeutral) && !w.allied(0, kNeutral));
    CHECK(w.vision(0, at("hail")) == 2 && w.vision(2, at("riyadh")) == 2 && w.vision(1, at("hail")) != 2);
    CHECK(w.sees(0, *find(w, 2, BuildingType::Hq)) && !w.sees(1, *find(w, 2, BuildingType::Hq)));
    // A comrade is no target, not even for the splash of a shell.
    const Vec2 spot = at("buraydah") + Vec2{0, 8};
    const EntityId gun = w.spawnUnit(0, UnitType::Artillery, spot), friendly = w.spawnUnit(2, UnitType::Rifle, spot + Vec2{9, 0}), enemy = w.spawnUnit(1, UnitType::Rifle, spot + Vec2{9.4f, 0});
    Command c;
    c.type = CommandType::Attack;
    c.units = {gun};
    c.target = friendly;
    run(w, 0.5f);
    CHECK(w.execute(0, c) == Result::BadTarget);
    run(w, 30);
    CHECK(!w.unit(enemy) && w.unit(friendly) && w.unit(friendly)->hp > 0);
    // Nobody takes a city from a comrade; the enemy's troops keep both out.
    const size_t hail = static_cast<size_t>(gMap.site("hail") - gMap.sites.data());
    w.spawnUnit(0, UnitType::Rifle, at("hail"));
    run(w, 15);
    CHECK(w.siteStates()[hail].owner == 2);
    // Two of a team take a city together, and do not hinder each other.
    const size_t arar = static_cast<size_t>(gMap.site("arar") - gMap.sites.data());
    w.spawnUnit(0, UnitType::Rifle, at("arar"));
    w.spawnUnit(2, UnitType::Rifle, at("arar") + Vec2{1, 0});
    run(w, 10);
    CHECK(w.allied(w.siteStates()[arar].owner, 0));
}

void teams_hq_loss_in_combat() {
    World w(gData, gMap, party({"riyadh", "tabuk", "hail", "abha"}, {0, 1, 0, 1}));
    for (PlayerId victim : {1, 0, 3}) {
        const PlayerId attacker = victim == 0 ? 3 : 2;
        const Building hq = *find(w, victim, BuildingType::Hq);
        std::vector<EntityId> ids;
        for (int i = 0; i < 18; ++i)
            ids.push_back(w.spawnUnit(attacker, UnitType::Mbt, hq.pos + Vec2{static_cast<float>(i % 6) - 3, 5.f + static_cast<float>(i / 6)}));
        run(w, 1);
        Command c = unitsTo(CommandType::Attack, ids, {});
        c.target = hq.id;
        CHECK(w.execute(attacker, c) == Result::Ok);
        for (int i = 0; i < 60 && !w.player(victim).defeated; ++i) run(w, 1);
        CHECK(w.player(victim).defeated && w.over() == (victim == 3));
    }
    CHECK(w.won(0) && w.won(2) && !w.won(1) && !w.won(3));
}

void teams_last_one_standing_wins() {
    World w(gData, gMap, party({"riyadh", "tabuk", "hail", "abha"}, {0, 1, 0, 1}));
    w.concede(1);
    run(w, 1);
    CHECK(w.player(1).defeated && !w.over());
    CHECK(w.execute(1, unitsTo(CommandType::Move, {1}, at("riyadh"))) == Result::GameOver);
    w.concede(0);
    run(w, 1);
    CHECK(!w.over());  // one of each side is left
    w.concede(3);
    run(w, 1);
    CHECK(w.over() && w.winner() == 2 && w.won(2) && w.won(0) && !w.won(1) && !w.won(3));  // the fallen of the winning side have won too
}

// The look of the ground must never cost room: as much of the country can be built on as ever, and from each start city a
// base can go on growing. Twenty-five large buildings, each as near to the headquarters as the rules allow, with lanes between.
void map_jizan_expansion_supports_a_mixed_base() {
    World w(gData, gMap, coast("jizan"));
    const Vec2 c = at("jizan");
    w.grant(0, 2);
    for (int i = 0; i < 3; ++i) give(w, 0, BuildingType::Power);
    give(w, 0, BuildingType::Factory);
    give(w, 0, BuildingType::Radar);
    CHECK(placeYard(w, 0, "jizan"));
    for (BuildingType t : {BuildingType::AirBase, BuildingType::Factory, BuildingType::Barracks}) {
        const auto& d = gData[t];
        bool placed = false;
        for (int y = int(c.y)-25; y <= int(c.y)+25 && !placed; ++y)
            for (int x = int(c.x)-25; x <= int(c.x)+25 && !placed; ++x) {
                const Vec2 mid{x + d.w * 0.5f, y + d.h * 0.5f};
                if (distance(c, mid) <= gMap.site("jizan")->radius() + Site::kZone + World::reachOf(2)) continue;
                placed = w.execute(0, placeAt(t, x, y)) == Result::Ok;
            }
        CHECK(placed);
    }
    run(w, 60);
    for (const auto& b : w.buildings()) if (b.alive && b.owner == 0) CHECK(b.done());
}

void map_room_to_build_is_kept() {
    constexpr BuildingType kLarge = BuildingType::Factory;
    const Vec2 middle{static_cast<float>(gData[kLarge].w) * 0.5f, static_cast<float>(gData[kLarge].h) * 0.5f};
    const auto places = [&](const World& w) {
        std::vector<Vec2> all;
        for (int y = 0; y < gMap.h; ++y)
            for (int x = 0; x < gMap.w; ++x)
                if (w.ground(kLarge, x, y) == Result::Ok && w.earthworks(kLarge, x, y) <= 0) all.push_back(Vec2{static_cast<float>(x), static_cast<float>(y)});
        return all;
    };
    CHECK(places(World(gData, gMap, {})).size() >= 50000);
    for (uint8_t c : net::startCities(gData, gMap)) {
        World w(gData, gMap, party({gMap.sites[c].id, gMap.sites[c].id == "riyadh" ? "tabuk" : "riyadh"}, {0, 1}));
        const Vec2 home = find(w, 0, BuildingType::Hq)->pos;
        std::vector<Vec2> free = places(w);
        std::sort(free.begin(), free.end(), [&](Vec2 a, Vec2 b) { return distance(a + middle, home) < distance(b + middle, home); });
        int built = 0;
        for (bool found = true; found && built < 40;) {
            found = false;
            for (Vec2 at : free) {
                const auto near = [&](const Building& b) { return b.alive && b.owner == 0 && distance(b.pos, at + middle) <= (b.type == BuildingType::Hq ? World::kBuildRange : World::kBuildRangeMinor); };
                if (!std::any_of(w.buildings().begin(), w.buildings().end(), near) || w.ground(kLarge, static_cast<int>(at.x), static_cast<int>(at.y)) != Result::Ok) continue;
                w.spawnBuilding(0, kLarge, static_cast<int>(at.x), static_cast<int>(at.y), true);
                ++built;
                found = true;
                break;
            }
        }
        if (built < 25) { std::printf("    only %d large buildings fit at %s\n", built, gMap.sites[c].id.c_str()); ++gFailures; }
    }
}

// ------------------------------------------------------------------------------------ cities and land for building

// ---------------------------------------------------------------------------------------- levels

void levels_global_research_preserves_orders() {
    Setup s = duel();
    s.startingFunds = 500000 * kCredit;
    World w(gData, gMap, s);
    for (int i = 0; i < 3; ++i) give(w, 0, BuildingType::Power);
    const EntityId lab = give(w, 0, BuildingType::Research);
    const EntityId factory = give(w, 0, BuildingType::Factory);
    const EntityId scout = w.spawnUnit(0, UnitType::Recon, at("hail"), 1);
    const Building original = *w.building(factory);
    Command rally = on(CommandType::SetRally, factory);
    rally.pos = at("hail");
    CHECK(w.execute(0, rally) == Result::Ok);
    // Fixture: isolate damage retention from the randomness of another attack.
    const_cast<Building*>(w.building(lab))->hp *= 0.61f;
    run(w, 1);
    for (int level = 2; level <= kLevels; ++level) {
        const Money before = w.player(0).ledger.balance();
        CHECK(w.execute(0, on(CommandType::Research, lab)) == Result::Ok);
        CHECK(before - w.player(0).ledger.balance() == gData.levels[level].research);
        for (int n = 0; n < 200 && w.player(0).research < 0.95f; ++n) run(w, 0.5f);
        Command order = on(CommandType::Produce, factory, static_cast<uint8_t>(UnitType::Ifv));
        order.cx = 1;
        CHECK(w.execute(0, order) == Result::Ok);
        run(w, 8);
        CHECK(w.player(0).tech == level);
        const Building& research = *w.building(lab);
        CHECK(std::abs(research.hp / w.def(research).hp - 0.61f) < 0.001f);
        CHECK(w.building(factory)->hasRally && distance(w.building(factory)->rally, rally.pos) < 0.01f);
        const Building* b = w.building(factory);
        CHECK(b && b->level == level && b->cx == original.cx && b->cy == original.cy);
        CHECK(!b->queue.empty() && b->queue.front().level == 1 && b->queue.front().progress > 0);
        CHECK(w.execute(0, on(CommandType::CancelProduction, factory, order.what)) == Result::Ok);
        CHECK(w.unit(scout) && w.unit(scout)->level == 1);
        for (const Building& site : w.buildings()) if (site.alive) CHECK(site.level == (site.owner == 0 ? level : 1));
    }
    const Money funds = w.player(0).ledger.balance();
    CHECK(placeNear(w, 0, BuildingType::Barracks));
    CHECK(find(w, 0, BuildingType::Barracks)->level == kLevels);
    CHECK(funds - w.player(0).ledger.balance() == gData.at(BuildingType::Barracks, kLevels).cost);
    World restored(gData, gMap, s);
    AiPlayer x(1, Difficulty::Easy, 1), y(1, Difficulty::Easy, 1);
    std::string client;
    CHECK(loadBattle(saveBattle(w, x, ""), restored, y, client));
    CHECK(restored.building(factory)->paidLevel == 1 && restored.building(factory)->level == kLevels);
    CHECK(restored.building(factory)->hasRally && restored.hash() == w.hash());
    const Money beforeSale = w.player(0).ledger.balance();
    CHECK(w.execute(0, on(CommandType::Sell, factory)) == Result::Ok);
    CHECK(w.player(0).ledger.balance() - beforeSale == gData[BuildingType::Factory].cost / 2);
}

void levels_scout_drones_launch_at_two() {
    World w(gData, gMap, coast("jeddah", "riyadh", 50000 * kCredit));
    for (int i = 0; i < 3; ++i) give(w, 0, BuildingType::Power);
    give(w, 0, BuildingType::Factory);
    const auto air = give(w, 0, BuildingType::AirBase);
    const auto fly = on(CommandType::Produce, air, static_cast<uint8_t>(UnitType::ScoutDrone));
    CHECK(w.execute(0, fly) == Result::NeedsTech);
    CHECK(gData[UnitType::SeaDrone].tech == 2 && gData[UnitType::PatrolBoat].tech == 2);
    w.grant(0, 2);
    CHECK(placeYard(w, 0, "jeddah"));
    run(w, 27);
    const auto port = find(w, 0, BuildingType::Shipyard)->id;
    CHECK(w.execute(0, on(CommandType::Produce, port, static_cast<uint8_t>(UnitType::SeaDrone))) == Result::Ok);
    CHECK(w.execute(0, fly) == Result::Ok);
    run(w, 16);
    EntityId drone = 0, boat = 0;
    for (const Unit& u : w.units()) if (u.alive && u.owner == 0) {
        if (u.type == UnitType::ScoutDrone) drone = u.id;
        if (u.type == UnitType::SeaDrone) boat = u.id;
    }
    CHECK(drone && boat);
    CHECK(!w.def(*w.unit(drone)).weapon.armed() && !w.def(*w.unit(boat)).weapon.armed());
    CHECK(w.execute(0, unitsTo(CommandType::Move, {drone}, kOffJeddah)) == Result::Ok);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {boat}, kOffJeddah)) == Result::Ok);
    run(w, 12);
    CHECK(w.unit(drone)->aloft() && w.unit(drone)->fuel < gData[UnitType::ScoutDrone].fuel);
    CHECK(gMap.region(MoveClass::Ship, gMap.index(w.unit(boat)->pos)) != 0);
}

void production_batch_is_atomic_and_cancel_matches_model() {
    World w(gData,gMap,duel());
    w.grant(0,3);
    const auto hq = *find(w,0,BuildingType::Hq);
    auto a = w.spawnBuilding(0,BuildingType::Barracks,hq.cx+7,hq.cy,true,3);
    auto b = w.spawnBuilding(0,BuildingType::Barracks,hq.cx-7,hq.cy,true,3);
    Command order = on(CommandType::Produce,a,static_cast<uint8_t>(UnitType::Rifle));
    const Money start=w.player(0).ledger.balance(), old=gData[UnitType::Rifle].cost;
    order.cx=1; order.cy=3;
    CHECK(w.execute(0,order)==Result::Ok && w.building(a)->queue.size()==3);
    CHECK(w.execute(0,order)==Result::QueueFull && w.player(0).ledger.balance()==start-3*old);
    order.cy=-1;
    CHECK(w.execute(0,order)==Result::Invalid);
    order.cy=2; order.cx=3;
    CHECK(w.execute(0,order)==Result::Ok);
    order.target=b;
    CHECK(w.execute(0,order)==Result::Ok && w.building(b)->queue.size()==2);
    order.target=a; order.type=CommandType::CancelProduction; order.cx=1;
    CHECK(w.execute(0,order)==Result::Ok && w.building(a)->queue.size()==4);
    CHECK(w.building(a)->queue.back().level==3);
    CHECK(w.player(0).ledger.balance()==start-2*old-4*gData.at(UnitType::Rifle,3).cost);
    order.cx=2;
    CHECK(w.execute(0,order)==Result::BadTarget);
    Setup s=duel(); s.startingFunds=old*2;
    World poor(gData,gMap,s);
    order=on(CommandType::Produce,give(poor,0,BuildingType::Barracks),static_cast<uint8_t>(UnitType::Rifle));
    order.cy=3;
    CHECK(poor.execute(0,order)==Result::NoFunds && poor.building(order.target)->queue.empty());
    CHECK(poor.player(0).ledger.balance()==2*old);
}

void levels_cost_more_and_give_more() {
    Money research = 0;
    for (int l = 2; l <= kLevels; ++l) { CHECK(gData.levels[static_cast<size_t>(l)].research > research); research = gData.levels[static_cast<size_t>(l)].research; }
    for (int i = 0; i < kUnitTypes; ++i) {
        const UnitType t = static_cast<UnitType>(i);
        const int first = gData[t].tech;
        CHECK(gData.at(t, 1).cost == gData[t].cost && gData.at(t, first).hp == gData[t].hp);  // the plain figures are those of its first level
        for (int l = first + 1; l <= kLevels; ++l) {
            const UnitDef &a = gData.at(t, l - 1), &b = gData.at(t, l);
            CHECK(b.cost > a.cost && b.upkeep > a.upkeep && b.hp > a.hp && b.weapon.damage >= a.weapon.damage && b.cargo >= a.cargo);
            // Stronger for one place in the army, but never far better for the same money: numbers still count.
            if (!b.weapon.armed()) continue;
            const float price = static_cast<float>(b.cost) / static_cast<float>(gData[t].cost), force = b.hp / gData[t].hp * b.weapon.damage / gData[t].weapon.damage;
            CHECK(force > price && force < price * price * 1.25f && force > price * price * 0.97f);
        }
    }
    for (int i = 0; i < kBuildingTypes; ++i) {
        const BuildingType t = static_cast<BuildingType>(i);
        for (int l = gData[t].level + 1; l <= kLevels; ++l) {
            const BuildingDef &a = gData.at(t, l - 1), &b = gData.at(t, l);
            CHECK(b.hp > a.hp && b.cost - a.cost == gData.upgradeCost(t, l) && gData.upgradeTime(t, l) > 0);
            CHECK(l == gData[t].level + 1 || gData.upgradeCost(t, l) > gData.upgradeCost(t, l - 1));
            CHECK(b.power > a.power || b.income > a.income || b.pump > a.pump || b.work > a.work || b.speed > a.speed);  // more than thicker walls
        }
    }
}

// Every building and every unit is refused below its level and granted at it.
void levels_open_buildings_and_units() {
    int opened[kLevels + 1] = {};
    for (int l = 1; l <= kLevels; ++l) {
        World w(gData, gMap, coast("jeddah", "riyadh", 900000 * kCredit));
        w.grant(0, l);
        for (int i = 0; i < 6; ++i) give(w, 0, BuildingType::Power);
        for (int i = 1; i < kBuildingTypes; ++i) if (static_cast<BuildingType>(i) != BuildingType::OilPump && static_cast<BuildingType>(i) != BuildingType::Shipyard) CHECK(give(w, 0, static_cast<BuildingType>(i)));
        for (int i = 1; i < kBuildingTypes; ++i) {
            const BuildingType t = static_cast<BuildingType>(i);
            const Building& h = *find(w, 0, BuildingType::Hq);
            CHECK((w.canPlace(0, t, h.cx, h.cy) == Result::NeedsTech) == (gData[t].level > l));
            opened[l] += gData[t].level == l;
        }
        for (int i = 0; i < kUnitTypes; ++i) {
            const UnitType t = static_cast<UnitType>(i);
            const Building* b = find(w, 0, gData[t].producer);
            if (!b) continue;
            // The building itself has to have reached the level too.
            const EntityId high = w.spawnBuilding(0, b->type, b->cx, b->cy, true, l);
            const Result r = w.canProduce(0, *w.building(high), t);
            CHECK((r == Result::NeedsTech) == (gData[t].tech > l));
            if (gData[t].tech > 1 && gData[b->type].level < gData[t].tech) CHECK(w.canProduce(0, *find(w, 0, gData[t].producer), t) == Result::NeedsTech);
            opened[l] += gData[t].tech == l;
        }
    }
    for (int l = 1; l <= 4; ++l) CHECK(opened[l] > 0 || l == 4);
}

void levels_buildings_are_upgraded_for_money_and_time() {
    Setup s = duel();
    s.startingFunds = 60000 * kCredit;
    World w(gData, gMap, s);
    const Money start = w.player(0).ledger.balance();
    for (int i = 0; i < 3; ++i) give(w, 0, BuildingType::Power);
    const EntityId f = give(w, 0, BuildingType::Factory), lab = give(w, 0, BuildingType::Research), hq = find(w, 0, BuildingType::Hq)->id, theirs = find(w, 1, BuildingType::Hq)->id;
    run(w, 0.1f);
    CHECK(w.execute(0, on(CommandType::Upgrade, f)) == Result::NeedsTech);
    CHECK(w.execute(0, on(CommandType::Upgrade, theirs)) != Result::Ok && w.execute(0, on(CommandType::Upgrade, 12345)) != Result::Ok);
    CHECK(w.execute(0, on(CommandType::Upgrade, f, 1)) == Result::Invalid);  // nothing to call off
    w.grant(0, 3);
    CHECK(w.canResearch(0) == Result::NeedsHq);
    const Money price = gData.upgradeCost(BuildingType::Factory, 2);
    CHECK(price == 1200 * kCredit);
    // Called off, all of it comes back.
    CHECK(w.execute(0, on(CommandType::Upgrade, f)) == Result::Ok && w.player(0).ledger.total(LedgerReason::Construction) == -price);
    CHECK(w.execute(0, on(CommandType::Upgrade, f)) == Result::Busy);
    run(w, 5);
    CHECK(w.execute(0, on(CommandType::Upgrade, f, 1)) == Result::Ok && w.player(0).ledger.total(LedgerReason::Refund) == price && w.building(f)->level == 1);
    // Begun again: orders are kept but wait, and at the end it is stronger by the same part as before.
    CHECK(w.execute(0, on(CommandType::Produce, f, static_cast<uint8_t>(UnitType::Ifv))) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Upgrade, f)) == Result::Ok && w.execute(0, on(CommandType::Upgrade, lab)) == Result::Ok);
    CHECK(w.execute(0, on(CommandType::Upgrade, hq)) == Result::Busy);  // two crews
    const float full = w.building(f)->hp;
    bool told = false;
    for (int i = 0; i < static_cast<int>((gData.upgradeTime(BuildingType::Factory, 2) + 1) * kTicksPerSecond); ++i) {
        w.tick();
        for (const Event& e : w.events()) told = told || (e.type == EventType::Upgraded && e.id == f);
        if (w.building(f)->upgrading()) CHECK(w.building(f)->queue.size() == 1 && w.building(f)->queue[0].progress == 0);
    }
    CHECK(told && w.building(f)->level == 2 && std::abs(w.building(f)->hp - full * 1.2f) < 1);
    run(w, 6);
    CHECK(w.execute(0, on(CommandType::Upgrade, f)) == Result::Ok);  // to the third, and no further than the player is
    run(w, gData.upgradeTime(BuildingType::Factory, 3) + 1);
    CHECK(w.building(f)->level == 3 && w.canUpgrade(0, *w.building(f)) == Result::NeedsTech);
    // What was put into it counts when it is sold.
    const Money before = w.player(0).ledger.total(LedgerReason::Sale);
    CHECK(w.execute(0, on(CommandType::Sell, f)) == Result::Ok);
    const Money half = w.player(0).ledger.total(LedgerReason::Sale) - before;
    CHECK(std::llabs(half - gData.at(BuildingType::Factory, 3).cost / 2) < 5 * kCredit);
    w.grant(0, kLevels);
    CHECK(w.canResearch(0) == Result::TopLevel && w.player(0).ledger.balance() < start);
    const EntityId last = w.spawnBuilding(0, BuildingType::Power, w.building(hq)->cx, w.building(hq)->cy, true, kLevels);
    CHECK(w.canUpgrade(0, *w.building(last)) == Result::TopLevel);
}

// Units are what the building was when they were ordered. From the fourth level on two are made at once, at the last three.
void levels_pass_from_the_building_to_its_units() {
    Setup s = duel();
    s.startingFunds = 200000 * kCredit;
    for (int l : {1, 4, 7}) {
        World w(gData, gMap, s);
        w.grant(0, l);
        for (int i = 0; i < 4; ++i) give(w, 0, BuildingType::Power);
        const Building* h = find(w, 0, BuildingType::Hq);
        const EntityId b = w.spawnBuilding(0, BuildingType::Barracks, h->cx + 7, h->cy, true, l);
        run(w, 0.1f);
        for (int i = 0; i < 4; ++i) CHECK(w.execute(0, on(CommandType::Produce, b, static_cast<uint8_t>(UnitType::AntiTank))) == Result::Ok);
        CHECK(w.player(0).ledger.total(LedgerReason::Production) == -4 * gData.at(UnitType::AntiTank, l).cost);
        run(w, 1);
        int working = 0;
        for (const QueueItem& q : w.building(b)->queue) working += q.progress > 0;
        CHECK(working == (l < 4 ? 1 : l < 7 ? 2 : 3));
        CHECK(w.execute(0, on(CommandType::CancelProduction, b, static_cast<uint8_t>(UnitType::AntiTank))) == Result::Ok);
        CHECK(w.player(0).ledger.total(LedgerReason::Refund) == gData.at(UnitType::AntiTank, l).cost);
        run(w, 30);
        int made = 0;
        for (const Unit& u : w.units()) if (u.alive && u.owner == 0 && u.type == UnitType::AntiTank) { ++made; CHECK(u.level == l && u.hp == gData.at(UnitType::AntiTank, l).hp); }
        CHECK(made == 3);
    }
}

void levels_bring_abilities() {
    World w(gData, gMap, duel());
    const Vec2 p = at("hail");
    std::map<int, EntityId> tanks;
    for (int l : {2, 3, 5, 6}) tanks[l] = w.spawnUnit(0, UnitType::Mbt, p + Vec2{static_cast<float>(l) * 2 - 8, 0}, l);
    // Machines of the fifth level stop part of a missile, not of a shell; infantry part of the bullets.
    CHECK(!w.guarded(*w.unit(tanks[3]), Warhead::Missile) && w.guarded(*w.unit(tanks[5]), Warhead::Missile) && !w.guarded(*w.unit(tanks[5]), Warhead::Cannon));
    const EntityId men = w.spawnUnit(0, UnitType::Rifle, p + Vec2{0, 3}, 5);
    CHECK(w.guarded(*w.unit(men), Warhead::Bullet) && !w.guarded(*w.unit(men), Warhead::Shell));
    CHECK(gData.at(UnitType::Mbt, 6).weapon.range > gData.at(UnitType::Mbt, 5).weapon.range && gData.at(UnitType::Mbt, 6).sight > gData.at(UnitType::Mbt, 5).sight);
    // Hit, and then left alone: from the third level on they patch themselves up, but not to the full.
    const EntityId foe = w.spawnUnit(1, UnitType::Artillery, p + Vec2{0, 11}, 7);
    run(w, 25);
    CHECK(w.execute(0, unitsTo(CommandType::Move, {tanks[2], tanks[3]}, p + Vec2{-40, 0})) == Result::Ok);
    w.execute(1, unitsTo(CommandType::Move, {foe}, at("tabuk")));
    run(w, 25);
    const auto part = [&](int l) { const Unit* u = w.unit(tanks[l]); return u ? u->hp / w.def(*u).hp : -1; };
    const float low = part(2), high = part(3);
    run(w, 90);
    CHECK(low > 0 && low < 1 && part(2) == low);
    CHECK(high > 0 && (high >= World::kMendTo ? part(3) == high : part(3) > high && part(3) <= World::kMendTo + 0.001f));
    // Headquarters of the last level see the cities from space.
    World v(gData, gMap, duel());
    run(v, 1);
    CHECK(v.vision(0, at("abha")) != 2);
    const Building* h = find(v, 0, BuildingType::Hq);
    v.spawnBuilding(0, BuildingType::Hq, h->cx, h->cy, true, kLevels);
    run(v, 1);
    CHECK(v.vision(0, at("abha")) == 2 && v.vision(1, at("abha")) != 2);
}

// The same money on both sides, eight pairs of battles in the open. A high level wins more often than not, because it
// takes less room, but the right weapon of the first level still beats the wrong one of the last.
void levels_do_not_win_by_themselves() {
    const auto fight = [](UnitType a, int la, UnitType b, int lb, int round) {  // what is left of each side, in parts
        World w(gData, gMap, duel());
        const Vec2 p = at("hail") + Vec2{static_cast<float>(round % 4) * 3 - 4, -14};
        const Money purse = 15600 * kCredit;
        const std::pair<UnitType, int> sides[2] = {{a, la}, {b, lb}};
        float whole[2] = {}, left[2] = {};
        std::vector<EntityId> ids[2];
        for (int k = 0; k < 2; ++k) {
            const UnitDef& d = gData.at(sides[k].first, sides[k].second);
            const int n = static_cast<int>(purse / d.cost), flip = (k + round) % 2;
            for (int i = 0; i < n; ++i) ids[k].push_back(w.spawnUnit(static_cast<PlayerId>(k), sides[k].first, p + Vec2{(flip ? 7.0f : -7.0f) + (flip ? 1.0f : -1.0f) * static_cast<float>(i / 9) * 0.9f, static_cast<float>(i % 9) - 4}, sides[k].second));
            whole[k] = d.hp * static_cast<float>(n);
        }
        for (int k = 0; k < 2; ++k) w.execute(static_cast<PlayerId>(k), unitsTo(CommandType::AttackMove, ids[k], p));
        run(w, 90);
        for (int k = 0; k < 2; ++k) { for (EntityId id : ids[k]) if (const Unit* u = w.unit(id)) left[k] += u->hp; left[k] /= whole[k]; }
        return left[0] - left[1];
    };
    float same = 0, wrong = 0;
    for (int i = 0; i < 8; ++i) { same += fight(UnitType::Ifv, 7, UnitType::Ifv, 1, i) / 8; wrong += fight(UnitType::AntiTank, 1, UnitType::Mbt, 7, i) / 8; }
    if (std::getenv("SHOW")) std::printf("    the seventh level against the first %.2f, missile teams of the first against its tanks %.2f\n", static_cast<double>(same), static_cast<double>(wrong));
    CHECK(same > 0 && same < 0.7f);
    CHECK(wrong > 0.2f);
}

// The opponent climbs too, with nothing but its own money, and further the better it is.
void levels_are_used_by_the_opponent() {
    int reached[3] = {};
    for (int d = 0; d < 3; ++d) {
        Setup s = duel();
        World w(gData, gMap, s);
        AiPlayer a(0, static_cast<Difficulty>(d), 7), b(1, static_cast<Difficulty>(d), 8);
        for (int i = 0; i < 24 * 60 * kTicksPerSecond && !w.over(); ++i) { a.tick(w); b.tick(w); w.tick(); }
        int high = 0;
        for (const Building& x : w.buildings()) if (x.alive) { high = std::max<int>(high, x.level); CHECK(x.level <= std::max(w.player(x.owner).tech, gData[x.type].level)); }
        reached[d] = std::max(w.player(0).tech, w.player(1).tech);
        if (std::getenv("SHOW")) std::printf("    level %d: technology %d and %d, highest building %d after %.0f minutes\n", d, w.player(0).tech, w.player(1).tech, high, static_cast<double>(w.seconds() / 60));
        for (PlayerId p = 0; p < 2; ++p) CHECK(w.player(p).ledger.balance() >= 0);
        CHECK(high >= 2);
    }
    CHECK(reached[0] >= 2 && reached[0] <= 3 && reached[1] >= 3 && reached[2] >= 3);
}

size_t siteNo(const char* id) { return static_cast<size_t>(gMap.site(id) - gMap.sites.data()); }

void city_under_attack_works_less_but_never_falls_to_ruins() {
    World w(gData, gMap, duel());
    const size_t riyadh = siteNo("riyadh");
    const Vec2 middle = at("riyadh");
    const Money full = w.siteIncome(riyadh);
    CHECK(full == w.siteWorth(riyadh) && w.siteStates()[riyadh].ready == 1 && w.services(riyadh));
    CHECK(w.support(0, middle + Vec2{0, 6}) == 1 && w.support(1, middle + Vec2{0, 6}) < 0.7f);
    // Shells that fall among the houses.
    const EntityId bait = w.spawnUnit(0, UnitType::Mbt, middle + Vec2{0.5f, 0});
    w.spawnUnit(1, UnitType::Recon, middle + Vec2{-7, -6});
    run(w, 0.5f);
    std::vector<EntityId> guns;
    for (int i = 0; i < 6; ++i) guns.push_back(w.spawnUnit(1, UnitType::Artillery, middle + Vec2{-10.0f + static_cast<float>(i) * 0.9f, -8}));
    CHECK(w.execute(1, [&] { Command c = on(CommandType::Attack, bait); c.units = guns; return c; }()) == Result::Ok);
    for (int i = 0; i < 60 && w.siteStates()[riyadh].ready > 0.93f; ++i) run(w, 1);
    const float hit = w.siteStates()[riyadh].ready;
    std::printf("    shelled for a while, Riyadh works at %.0f%%\n", static_cast<double>(hit) * 100);
    CHECK(hit < 0.97f && w.harmed(riyadh) && w.siteIncome(riyadh) < full);
    CHECK(w.execute(1, unitsTo(CommandType::Move, guns, at("tabuk"))) == Result::Ok);
    // Enemy infantry in the streets, held up by a defender so that the city does not change hands.
    if (!w.unit(bait)) w.spawnUnit(0, UnitType::Mbt, middle);
    const PlayerId was = w.siteStates()[riyadh].owner;
    std::vector<EntityId> men;
    for (int i = 0; i < 90; ++i) {  // whoever falls is replaced
        std::erase_if(men, [&](EntityId id) { return !w.unit(id); });
        while (men.size() < 3) men.push_back(w.spawnUnit(1, UnitType::Rifle, middle + Vec2{2.2f, static_cast<float>(men.size()) * 0.4f}));
        bool own = false;
        for (const Unit& u : w.units()) own = own || (u.alive && u.owner == 0 && distance(u.pos, middle) < 2);
        if (!own) w.spawnUnit(0, UnitType::Mbt, middle);
        run(w, 1);
    }
    const SiteState low = w.siteStates()[riyadh];
    CHECK(low.owner == was && low.ready >= World::kLeastReady && low.ready < World::kServices);
    CHECK(!w.services(riyadh) && w.siteIncome(riyadh) > 0 && w.siteIncome(riyadh) * 2 < full);
    CHECK(w.support(0, middle + Vec2{0, 6}) < 0.8f);
    CHECK(!w.over() && !w.player(0).defeated);  // a city in distress is no defeat
    // It is quiet again: after a while everything works.
    std::vector<EntityId> tanks;
    for (int i = 0; i < 4; ++i) tanks.push_back(w.spawnUnit(0, UnitType::Ifv, middle + Vec2{2, static_cast<float>(i) * 0.6f - 1}));
    while (w.seconds() < 400 && w.harmed(riyadh)) run(w, 1);
    const float least = w.siteStates()[riyadh].ready;
    CHECK(least >= World::kLeastReady && least < World::kServices);
    run(w, 60);
    CHECK(w.siteStates()[riyadh].ready > least + 0.3f && w.siteStates()[riyadh].ready < 1);
    run(w, 70);
    CHECK(w.siteStates()[riyadh].ready == 1 && w.siteIncome(riyadh) == full && !w.harmed(riyadh));
}

void city_lost_is_no_defeat_but_headquarters_is() {
    World w(gData, gMap, duel());
    const size_t tabuk = siteNo("tabuk"), makkah = siteNo("makkah");
    std::vector<EntityId> army;
    for (int i = 0; i < 12; ++i) army.push_back(w.spawnUnit(0, UnitType::Mbt, at("tabuk") + Vec2{static_cast<float>(i % 4) * 0.8f - 1.2f, static_cast<float>(i / 4) * 0.8f - 0.8f}));
    for (int i = 0; i < 40 && w.siteStates()[tabuk].owner != 0; ++i) run(w, 1);
    CHECK(w.siteStates()[tabuk].owner == 0 && w.siteStates()[tabuk].ready <= World::kFallen && w.siteStates()[tabuk].ready >= World::kLeastReady);
    CHECK(!w.over() && !w.player(1).defeated);
    CHECK(gMap.sites.size() == w.siteStates().size() && w.siteStates()[makkah].ready == 1);
    Command c = on(CommandType::Attack, find(w, 1, BuildingType::Hq)->id);
    c.units = army;
    CHECK(w.execute(0, c) == Result::Ok);
    for (int i = 0; i < 120 && !w.over(); ++i) run(w, 1);
    CHECK(w.player(1).defeated && w.over() && w.winner() == 0 && w.won(0) && !w.won(1));
    World v(gData, gMap, duel());
    army.clear();
    const Vec2 home = find(v, 0, BuildingType::Hq)->pos;
    for (int i = 0; i < 12; ++i) army.push_back(v.spawnUnit(1, UnitType::Mbt, home + Vec2{static_cast<float>(i % 6) * 0.8f - 2, 4.0f + static_cast<float>(i / 6) * 0.8f}));
    run(v, 0.5f);
    c = on(CommandType::Attack, find(v, 0, BuildingType::Hq)->id);
    c.units = army;
    CHECK(v.execute(1, c) == Result::Ok);
    for (int i = 0; i < 120 && !v.over(); ++i) run(v, 1);
    CHECK(v.over() && v.winner() == 1 && !v.won(0));
}

void city_of_ones_own_gives_land_for_building() {
    Setup rich = duel();
    rich.startingFunds = 20000 * kCredit;
    World w(gData, gMap, rich);
    const size_t hail = siteNo("hail");
    const auto spot = [&](BuildingType t) {
        for (int r = 6; r < 12; ++r)
            for (int y = -r; y <= r; ++y)
                for (int x = -r; x <= r; ++x) {
                    const int cx = static_cast<int>(at("hail").x) + x, cy = static_cast<int>(at("hail").y) + y;
                    if (w.ground(t, cx, cy) == Result::Ok && w.earthworks(t, cx, cy) <= 0) return std::pair{cx, cy};
                }
        return std::pair{-1, -1};
    };
    const auto [x, y] = spot(BuildingType::Power);
    CHECK(x > 0 && w.canPlace(0, BuildingType::Power, x, y) == Result::TooFar);
    w.spawnUnit(0, UnitType::Rifle, at("hail"));
    run(w, World::kCaptureSeconds + 2);
    CHECK(w.siteStates()[hail].owner == 0 && w.siteStates()[hail].ready == 1);  // nobody defended it: it works as before
    CHECK(w.canPlace(0, BuildingType::Power, x, y) == Result::Ok && w.canPlace(1, BuildingType::Power, x, y) == Result::TooFar);
    // In the hands of the enemy's guns nobody builds there.
    for (int i = 0; i < 70; ++i) {
        int foes = 0;
        for (const Unit& u : w.units()) foes += u.alive && u.owner == 1 && distance(u.pos, at("hail")) < 4;
        for (; foes < 2; ++foes) w.spawnUnit(1, UnitType::Rifle, at("hail") + Vec2{2, static_cast<float>(foes)});
        int own = 0;
        for (const Unit& u : w.units()) own += u.alive && u.owner == 0 && distance(u.pos, at("hail")) < 3;
        if (!own) w.spawnUnit(0, UnitType::Mbt, at("hail"));
        run(w, 1);
    }
    CHECK(w.siteStates()[hail].owner == 0 && !w.services(hail) && w.canPlace(0, BuildingType::Power, x, y) == Result::CityDown);
    // The land around the bases grows with technology.
    CHECK(w.buildRange(0, BuildingType::Hq) == World::kBuildRange);
    // Nothing at all in the holy cities.
    for (const char* holy : {"makkah", "madinah"})
        for (int dy = -8; dy <= 8; ++dy) for (int dx = -8; dx <= 8; ++dx) CHECK(!w.inReach(0, at(holy) + Vec2{static_cast<float>(dx), static_cast<float>(dy)}));
}

void land_that_slopes_is_levelled_for_money() {
    Setup rich = party({"jizan", "riyadh"}, {0, 1});
    rich.startingFunds = 50000 * kCredit;
    World w(gData, gMap, rich);
    int slopes = 0, rock = 0, steep = 0;
    bool built = false;
    for (int y = 1; y < gMap.h - 5; ++y)
        for (int x = 1; x < gMap.w - 5; ++x) {
            const Result r = w.ground(BuildingType::Power, x, y);
            steep += r == Result::TooSteep;
            if (r != Result::Ok) continue;
            const float work = w.earthworks(BuildingType::Power, x, y);
            const Money price = w.cost(BuildingType::Power, x, y);
            bool on = false;
            for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) on = on || gMap.terrain(gMap.index(x + i, y + j)) == Terrain::Mountain;
            if (work <= 0) { if (price != gData[BuildingType::Power].cost || on) { CHECK(false); return; } continue; }
            if (!(price > gData[BuildingType::Power].cost && price <= gData[BuildingType::Power].cost * 8 / 5 && work <= 1 && w.buildTime(BuildingType::Power, x, y) * World::kDistrictSpeed > gData[BuildingType::Power].buildTime)) { CHECK(false); return; }
            ++slopes;
            rock += on;
            if (built || w.canPlace(0, BuildingType::Power, x, y) != Result::Ok) continue;
            const Money before = w.player(0).ledger.balance();
            CHECK(w.execute(0, placeAt(BuildingType::Power, x, y)) == Result::Ok);
            CHECK(before - w.player(0).ledger.balance() == price);
            built = true;
        }
    std::printf("    %d places to be levelled, %d of them on rock, %d too steep\n", slopes, rock, steep);
    CHECK(slopes > 1500 && rock > 1000 && steep > 50 && built);
    const Building* b = find(w, 0, BuildingType::Power);
    CHECK(b);
    run(w, w.buildTime(BuildingType::Power, b->cx, b->cy) + 0.5f);
    CHECK(b->done());
    // Selling gives back half of the building, not of the levelling.
    const Money before = w.player(0).ledger.total(LedgerReason::Sale);
    CHECK(w.execute(0, on(CommandType::Sell, b->id)) == Result::Ok);
    CHECK(w.player(0).ledger.total(LedgerReason::Sale) - before == gData[BuildingType::Power].cost / 2);
}

void land_has_three_districts_around_every_city() {
    const World w(gData, gMap, duel());
    for (const Site& s : gMap.sites) {
        if (s.isProtected) { CHECK(gMap.district(s.pos + Vec2{0, 6}) == District::None || gMap.zoneAt(s.pos + Vec2{0, 6}) != static_cast<int>(&s - gMap.sites.data())); continue; }
        int cells[4] = {}, room[4] = {};
        const int reach = static_cast<int>(s.zone());
        for (int y = static_cast<int>(s.pos.y) - reach; y <= static_cast<int>(s.pos.y) + reach; ++y)
            for (int x = static_cast<int>(s.pos.x) - reach; x <= static_cast<int>(s.pos.x) + reach; ++x) {
                if (!gMap.inside(x, y) || distance(gMap.centre(gMap.index(x, y)), s.pos) < s.radius()) continue;
                if (!Map::firm(gMap.terrain(gMap.index(x, y)))) continue;
                ++cells[static_cast<int>(gMap.district(gMap.centre(gMap.index(x, y))))];
                room[static_cast<int>(gMap.district(gMap.centre(gMap.index(x, y))))] += w.ground(BuildingType::Turret, x, y) == Result::Ok;
            }
        for (int k = 0; k < 3; ++k) if (cells[k] < 10 || room[k] < 3) { std::printf("    district %d of %s: %d cells, room for %d\n", k, s.id.c_str(), cells[k], room[k]); ++gFailures; }
    }
    // The right district saves time, and only for the buildings it is meant for.
    bool faster = false, plain = false;
    for (int y = -14; y <= 14; ++y)
        for (int x = -14; x <= 14; ++x) {
            const int cx = static_cast<int>(at("riyadh").x) + x, cy = static_cast<int>(at("riyadh").y) + y;
            if (w.ground(BuildingType::Barracks, cx, cy) != Result::Ok || w.earthworks(BuildingType::Barracks, cx, cy) > 0) continue;
            (w.inDistrict(BuildingType::Barracks, cx, cy) ? faster : plain) = true;
            CHECK((w.buildTime(BuildingType::Barracks, cx, cy) < gData[BuildingType::Barracks].buildTime) == w.inDistrict(BuildingType::Barracks, cx, cy));
        }
    CHECK(faster && plain && World::districtFor(BuildingType::OilPump) == District::None);
}

// The owner's complaint: Jizan was too narrow. With slopes levelled, the shore filled up and the land of the city there is
// room for much more, all of it within thirty cells of the headquarters.
void land_around_jizan_is_enough_for_large_bases() {
    for (BuildingType type : {BuildingType::Factory, BuildingType::AirBase}) {
        const BuildingDef& d = gData[type];
        World edge(gData, gMap, party({"jizan", "riyadh"}, {0, 1}));
        const Site& site = *gMap.site("jizan");
        int extra = 0;
        for (int y = int(site.pos.y) - 26; y <= int(site.pos.y) + 24; ++y)
            for (int x = int(site.pos.x) - 28; x <= int(site.pos.x) + 24; ++x) {
            const Vec2 c{float(x) + 0.5f * d.w, float(y) + 0.5f * d.h};
            const float r = distance(c, site.pos);
            if (r > site.radius() + Site::kZone && r <= site.zone() && edge.ground(type, x, y) == Result::Ok && edge.inReach(0, c)) ++extra;
        }
        std::printf("    %s: %d legal footprints in the new belt\n", d.id.c_str(), extra);
        CHECK(extra >= 10);
        int fits[2] = {};
        for (const bool worked : {false, true}) {
            World w(gData, gMap, party({"jizan", "riyadh"}, {0, 1}));
            const Vec2 home = find(w, 0, BuildingType::Hq)->pos;
            for (bool more = true; more;) {
                more = false;
                for (int r = 2; r <= 30 && !more; ++r)
                    for (int y = -r; y <= r && !more; ++y)
                        for (int x = -r; x <= r && !more; x += std::abs(y) == r ? 1 : 2 * r) {
                            const int cx = static_cast<int>(home.x) + x, cy = static_cast<int>(home.y) + y;
                            const Vec2 c{static_cast<float>(cx) + static_cast<float>(d.w) * 0.5f, static_cast<float>(cy) + static_cast<float>(d.h) * 0.5f};
                            if (distance(c, home) > 30 || w.ground(type, cx, cy) != Result::Ok || !w.inReach(0, c) || (!worked && w.earthworks(type, cx, cy) > 0)) continue;
                            w.spawnBuilding(0, type, cx, cy, true);
                            more = true;
                        }
            }
            for (const Building& b : w.buildings()) fits[worked] += b.alive && b.owner == 0 && b.type == type;
        }
        std::printf("    %s around Jizan: %d on level ground, %d with the ground made level\n", d.id.c_str(), fits[0], fits[1]);
        CHECK(fits[1] * 10 >= fits[0] * 13);
    }
}

void city_state_is_saved_and_sent() {
    World w(gData, gMap, duel());
    const size_t riyadh = siteNo("riyadh");
    w.spawnUnit(0, UnitType::Mbt, at("riyadh"));
    for (int i = 0; i < 3; ++i) w.spawnUnit(1, UnitType::Rifle, at("riyadh") + Vec2{2, static_cast<float>(i) * 0.4f});
    ViewWriter out(1);
    World m(gData, gMap, duel());
    m.mirror(1, [](const Command&) {});
    ViewReader in;
    for (int i = 0; i < 8 * kTicksPerSecond; ++i) { w.tick(); CHECK(in.apply(out.tick(w), m)); }
    const SiteState real = w.siteStates()[riyadh], seen = m.siteStates()[riyadh];
    CHECK(real.ready < 0.97f && std::fabs(real.ready - seen.ready) <= 0.006f && m.harmed(riyadh) == w.harmed(riyadh));
    AiPlayer p(1, Difficulty::Easy, 1), q(1, Difficulty::Easy, 1);
    std::string client;
    World v(gData, gMap, duel());
    CHECK(loadBattle(saveBattle(w, p, client), v, q, client));
    CHECK(v.siteStates()[riyadh].ready == real.ready && v.siteStates()[riyadh].harmed == real.harmed && v.hash() == w.hash());
}

void teams_every_start_city_can_live() {
    const std::vector<uint8_t> cities = net::startCities(gData, gMap);
    CHECK(cities.size() == net::kSeats && net::kSeats == 5);
    for (const char* id : {"riyadh", "jeddah", "dammam", "tabuk", "jizan"})
        CHECK(std::any_of(cities.begin(), cities.end(), [&](uint8_t c) { return gMap.sites[c].id == id; }));
    for (uint8_t c : cities) {
        CHECK(!gMap.sites[c].isProtected);
        World w(gData, gMap, party({gMap.sites[c].id, gMap.sites[c].id == "riyadh" ? "tabuk" : "riyadh"}, {0, 1}));
        CHECK(find(w, 0, BuildingType::Hq));
        w.spawnBuilding(0, BuildingType::Power, 1, 1, true);
        Result why{};
        if (!placeNear(w, 0, BuildingType::Factory, &why) && why != Result::NeedsBuilding && why != Result::NoFunds) { std::printf("    no factory fits at %s\n", gMap.sites[c].id.c_str()); ++gFailures; }
    }
    // The city in the midst of the others trades more, the one far off no more than its oil leaves it. Two alone, or an ally next door, change nothing.
    World five(gData, gMap, party({"riyadh", "jeddah", "dammam", "tabuk", "jizan"}, {0, 1, 2, 3, 4}));
    for (PlayerId p = 0; p < 5; ++p) CHECK(find(five, p, BuildingType::Hq));
    CHECK(five.player(0).trade > five.player(3).trade && five.player(0).trade > five.player(2).trade);
    CHECK(World(gData, gMap, party({"riyadh", "tabuk"}, {0, 1})).player(0).trade == 0);
    World w(gData, gMap, party({"jeddah", "dammam"}, {0, 1}));
    CHECK(w.player(0).trade > 100 * kCredit && w.player(1).trade == 0);  // far from the oil fields, and in the middle of them
    run(w, 60);
    const Money early = w.trade(0);
    run(w, 60);
    CHECK(early > 0 && w.trade(0) > early && w.trade(0) < w.player(0).trade && w.player(0).incomePerSecond >= w.trade(0));
}

// ---------------------------------------------------------------------------------------- network

// The mirror holds exactly what the player may know.
void compare(const World& w, const World& m, PlayerId me) {
    int wrong = 0, hidden = 0, missing = 0;
    for (const Unit& u : m.units()) {
        if (!u.alive) continue;
        const Unit* real = w.unit(u.id);
        if (!real || !w.sees(me, *real)) { ++hidden; continue; }
        wrong += distance(u.pos, real->pos) > 0.02f || u.type != real->type || u.owner != real->owner || std::fabs(u.hp - real->hp) > gData[u.type].hp * 0.001f || std::fabs(wrapAngle(u.heading - real->heading)) > 0.01f || u.riders.size() != real->riders.size();
        if (u.owner == me) wrong += u.order.type != real->order.type || u.target != real->target || u.cargo != real->cargo || u.well != real->well || u.stop != real->stop;
        else hidden += (u.order.type != OrderType::Idle && !w.pumping(*real)) || u.target || u.cargo || u.order.target;
    }
    for (const Unit& u : w.units()) missing += u.alive && w.sees(me, u) && !m.unit(u.id);
    for (const Building& b : w.buildings()) {
        if (!b.alive || !w.sees(me, b)) continue;
        const Building* k = m.building(b.id);
        if (!k) { ++missing; continue; }
        wrong += k->type != b.type || k->owner != b.owner || k->cx != b.cx || k->cy != b.cy || k->done() != b.done() || std::fabs(k->hp - b.hp) > gData[b.type].hp * 0.001f;
        if (b.owner == me) wrong += k->queue.size() != b.queue.size() || k->oil != b.oil || k->hasRally != b.hasRally;
        else hidden += !k->queue.empty() || k->hasRally || k->oil;
    }
    for (size_t i = 0; i < w.siteStates().size(); ++i) wrong += w.siteStates()[i].owner != m.siteStates()[i].owner;
    const Player &a = w.player(me), &b = m.player(me);
    wrong += a.ledger.balance() != b.ledger.balance() || a.tech != b.tech || a.incomePerSecond != b.incomePerSecond || a.powerMade != b.powerMade || a.stats.unitsBuilt != b.stats.unitsBuilt;
    for (PlayerId p = 0; p < w.playerCount(); ++p) {
        wrong += w.player(p).defeated != m.player(p).defeated;
        if (p != me && !w.over()) hidden += m.player(p).ledger.balance() != 0 || m.player(p).stats.unitsBuilt != 0;
    }
    size_t dark = 0;
    for (size_t i = 0; i < a.vision.size(); ++i) dark += (a.vision[i] != 0) != (b.vision[i] != 0);
    if (wrong || hidden || missing || dark > a.vision.size() / 200) { std::printf("    P%d at %.0f s: %d wrong, %d that should be hidden, %d missing, %zu cells\n", me, static_cast<double>(w.seconds()), wrong, hidden, missing, dark); ++gFailures; }
}

void net_view_tells_what_is_seen_and_no_more() {
    const Setup s = party({"riyadh", "tabuk", "hail", "dammam"}, {0, 1, 1, 0});
    World w(gData, gMap, s);
    std::vector<AiPlayer> ais;
    std::vector<std::unique_ptr<World>> mirrors;
    std::vector<ViewWriter> writers;
    std::vector<ViewReader> readers(4);
    std::vector<size_t> bytes(4);
    size_t most = 0;
    for (PlayerId p = 0; p < 4; ++p) {
        ais.emplace_back(p, Difficulty::Normal, 40 + p);
        mirrors.push_back(std::make_unique<World>(gData, gMap, s));
        mirrors.back()->mirror(p, [](const Command&) {});
        writers.emplace_back(p);
    }
    for (int i = 0; i < 9 * 60 * kTicksPerSecond && !w.over(); ++i) {
        for (AiPlayer& ai : ais) ai.tick(w);
        w.tick();
        if (i == 5 * 60 * kTicksPerSecond) {  // a lost connection: everything again into an empty mirror
            writers[2].restart();
            mirrors[2] = std::make_unique<World>(gData, gMap, s);
            mirrors[2]->mirror(2, [](const Command&) {});
            readers[2] = ViewReader();
        }
        for (PlayerId p = 0; p < 4; ++p) {
            const std::string v = writers[p].tick(w);
            bytes[p] += v.size();
            if (i > kTicksPerSecond) most = std::max(most, v.size());
            if (!readers[p].apply(v, *mirrors[p])) { std::printf("    P%d refuses the view of tick %u\n", p, w.now()); ++gFailures; return; }
        }
        if (w.now() % (20 * kTicksPerSecond) == 0) for (PlayerId p = 0; p < 4; ++p) compare(w, *mirrors[p], p);
    }
    for (PlayerId p = 0; p < 4; ++p) std::printf("    P%d: %.1f KB a second on average\n", p, static_cast<double>(bytes[p]) / 1024 / static_cast<double>(w.seconds()));
    std::printf("    largest message %.1f KB\n", static_cast<double>(most) / 1024);
    CHECK(*std::max_element(bytes.begin(), bytes.end()) / 1024 < 60 * static_cast<size_t>(w.seconds()));
}

void net_view_survives_damaged_messages() {
    const Setup s = party({"riyadh", "tabuk"}, {0, 1});
    World w(gData, gMap, s);
    AiPlayer a(0, Difficulty::Normal, 3), b(1, Difficulty::Normal, 4);
    for (int i = 0; i < 4 * 60 * kTicksPerSecond; ++i) { a.tick(w); b.tick(w); w.tick(); }
    ViewWriter writer(0);
    const std::string first = writer.tick(w);
    w.tick();
    const std::string second = writer.tick(w);
    Rng r;
    int refused = 0;
    for (int n = 0; n < 300; ++n) {
        World m(gData, gMap, s);
        m.mirror(0, [](const Command&) {});
        ViewReader reader;
        std::string bad = n % 2 ? second : first;
        if (n % 2) CHECK(reader.apply(first, m));
        const int hits = 1 + static_cast<int>(r.next() % 4);
        for (int k = 0; k < hits; ++k) bad[r.next() % bad.size()] = static_cast<char>(r.next());
        if (n % 7 == 0) bad.resize(r.next() % bad.size());
        refused += !reader.apply(bad, m);
        // Refused or not, what is left can be shown: the screen goes on drawing it until the server has told everything again.
        const auto player = [](PlayerId p) { return p < 2; };
        const auto anyone = [&](PlayerId p) { return p == kNeutral || player(p); };
        for (const Unit& u : m.units()) if (u.alive) CHECK(gMap.inside(u.pos) && u.type < UnitType::Count && player(u.owner));
        for (const Building& b : m.buildings()) if (b.alive) CHECK(b.type < BuildingType::Count && player(b.owner) && gMap.inside(b.rally));
        for (const SiteState& site : m.siteStates()) CHECK(anyone(site.owner) && anyone(site.capturer));
        CHECK(anyone(m.winner()) && m.player(0).tech >= 1 && m.player(0).tech <= kLevels && m.player(0).research <= 1);
    }
    CHECK(refused > 50);

    // The same for the values at the front of a message, which chance seldom hits: tick, what follows, the winner.
    for (int winner = 0; winner < 256; ++winner) {
        World m(gData, gMap, s);
        m.mirror(0, [](const Command&) {});
        Archive a;
        uint32_t tick = 1;
        uint8_t over = 8, who = static_cast<uint8_t>(winner), none = 0;
        a(tick); a(over); a(who); a(none);
        ViewReader().apply(a.bytes(), m);
        CHECK(m.winner() == kNeutral || m.winner() < 2);
    }
    for (int owner = 0; owner < 256; ++owner) {
        World m(gData, gMap, s);
        m.mirror(0, [](const Command&) {});
        Archive a;
        uint32_t tick = 1;
        uint8_t what = 0, city = 1, who = static_cast<uint8_t>(owner), part = 0, none = 0;
        a(tick); a(what); a(city); a(who); a(who); a(part); a(none); a(none);
        ViewReader().apply(a.bytes(), m);
        CHECK(m.siteStates()[0].owner == kNeutral || m.siteStates()[0].owner < 2);
    }
}

void net_names_are_tidied() {
    CHECK(net::tidyName("  معاذ  ") == "معاذ");
    CHECK(net::tidyName("a\nb\a c\177") == "ab c");
    CHECK(net::tidyName("\xE2\x80\xAE" "evil") == "evil");               // turns the direction of the text round
    CHECK(net::tidyName("\xFF\xC3") == "" && net::tidyName("ok\xE0\x80") == "ok");
    CHECK(net::tidyName("12345678901234567890") == "1234567890123456");
    CHECK(net::tidyName("مرحبا بكم في ساعة الصفر").size() <= 32);
}

struct Table {  // a server and some players around it, all in one thread
    net::Server server;
    std::vector<std::unique_ptr<net::Client>> players;
    explicit Table(net::Server::Options o) : server(gData, gMap, 77, o) { std::string e; CHECK(server.open(e)); }
    net::Client& join(const std::string& name, const std::string& code, uint64_t rules = 77) {
        players.push_back(std::make_unique<net::Client>(rules));
        net::Client& c = *players.back();
        c.connect("127.0.0.1:" + std::to_string(server.port()), name, code == "new" ? net::Client::Aim::Create : net::Client::Aim::Join, code == "new" ? "" : code);
        until([&] { return c.phase() == net::Client::Phase::Room || c.phase() == net::Client::Phase::Idle; });
        return c;
    }
    net::Client* frozen = nullptr;  // hears and says nothing
    void turn() { server.step(1); for (auto& p : players) if (p.get() != frozen) p->update(); }
    template <class F> bool until(F done, double seconds = 8) {
        const auto t0 = std::chrono::steady_clock::now();
        while (!done()) { turn(); if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > seconds) return false; }
        return true;
    }
    void settle() { for (int i = 0; i < 40; ++i) turn(); }
};
net::Server::Options here(float speed = 1) { net::Server::Options o; o.port = 0; o.local = true; o.speed = speed; return o; }
uint8_t cityNumber(const char* id) { return static_cast<uint8_t>(gMap.site(id) - gMap.sites.data()); }

void net_a_room_holds_five_each_in_a_city_of_their_own() {
    Table t(here());
    std::vector<net::Client*> five{&t.join("p1", "new")};
    const std::string code = five[0]->room().code;
    for (const char* name : {"p2", "p3", "p4", "p5"}) five.push_back(&t.join(name, code));
    t.settle();
    std::set<uint8_t> cities, seats;
    for (const net::Client* c : five) { CHECK(c->phase() == net::Client::Phase::Room); seats.insert(c->room().me); cities.insert(c->room().slots[c->room().me].city); }
    CHECK(seats.size() == 5 && cities.size() == 5 && !cities.count(0xFF));  // the seat decides the colour
    CHECK(t.join("p6", code).trouble == net::Error::RoomFull);
    for (net::Client* c : five) c->ready(true);
    t.settle();
    five[0]->start();
    CHECK(t.until([&] { return std::all_of(five.begin(), five.end(), [](const net::Client* c) { return c->opening.has_value(); }); }));
}

void net_room_rules() {
    using net::Error;
    using net::Who;
    Table t(here());
    net::Client& host = t.join("معاذ", "new");
    CHECK(host.phase() == net::Client::Phase::Room && host.room().code.size() == 5 && host.room().slots[0].name == "معاذ" && host.room().token != 0);
    const std::string code = host.room().code;
    net::Client& guest = t.join("Sami", code);
    t.settle();
    CHECK(guest.room().me == 1 && guest.room().slots[0].name == "معاذ" && host.room().slots[1].name == "Sami" && host.room().token != guest.room().token);
    CHECK(host.room().slots[0].city != host.room().slots[1].city);
    CHECK(t.join("lost", "ZZZZZ").trouble == Error::NoRoom);
    CHECK(t.join("other", code, 78).trouble == Error::OtherData);

    guest.place(host.room().slots[0].city, 1);            // taken
    t.settle();
    CHECK(guest.trouble == Error::BadCity);
    guest.place(cityNumber("makkah"), 1);                 // closed to the war
    guest.trouble.reset();
    t.settle();
    CHECK(guest.trouble == Error::BadCity);
    guest.trouble.reset();
    guest.place(cityNumber("jizan"), 3);
    t.settle();
    CHECK(!guest.trouble && host.room().slots[1].city == cityNumber("jizan") && host.room().slots[1].team == 3);
    guest.slot(2, Who::Hard, cityNumber("dammam"), 2);      // only the host does that
    guest.start();
    t.settle();
    CHECK(guest.trouble == Error::NotAllowed && host.room().slots[2].who == Who::Open);
    host.slot(2, Who::Expert, cityNumber("dammam"), 3);
    host.start();
    t.settle();
    CHECK(host.trouble == Error::NotReady && host.room().slots[2].who == Who::Expert && host.room().slots[2].city == cityNumber("dammam"));
    host.trouble.reset();
    guest.ready(true);
    host.place(host.room().slots[0].city, 3);
    t.settle();
    host.start();
    t.settle();
    CHECK(host.trouble == Error::OneTeam);
    host.trouble.reset();
    host.place(host.room().slots[0].city, 0);
    t.settle();
    host.start();
    CHECK(t.until([&] { return host.opening && guest.opening; }));
    CHECK(host.opening->seats.size() == 3 && host.opening->me == 0 && guest.opening->me == 1 && host.opening->seats[1].team == 3 && host.opening->seats[2].team == 3);
    CHECK(t.join("late", code).trouble == Error::Started);
    host.leave();
    guest.leave();

    net::Client& second = t.join("host", "new");
    net::Client& out = t.join("out", second.room().code);
    second.slot(1, Who::Closed, 0xFF, 1);
    CHECK(t.until([&] { return out.phase() == net::Client::Phase::Idle; }) && out.trouble == Error::Kicked);
}

// Whatever comes over the wire, the server stays up and the others play on.
void net_strangers_do_no_harm() {
    Table t(here(4));
    net::Client& host = t.join("host", "new");
    host.slot(1, net::Who::Easy, 0xFF, 1);
    t.settle();
    host.start();
    CHECK(t.until([&] { return host.phase() == net::Client::Phase::Battle && host.views.size() > 5; }));
    Rng r;
    std::vector<net::Link> noise;
    for (int k = 0; k < 12; ++k) {
        std::string e;
        noise.emplace_back(net::Socket::connect("127.0.0.1 " + std::to_string(t.server.port()), e), 1 << 20);
        for (int i = 0; i < 10; ++i) t.turn();
        if (k % 3) {  // a proper greeting first
            Archive a;
            uint32_t magic = net::kMagic; uint16_t version = net::kProtocol; uint64_t rules = 77; std::string name = "x";
            a(magic); a(version); a(rules); a(name);
            noise.back().send(1, a.bytes());
            if (k % 3 == 2) { Archive c; std::string code = host.room().code; uint64_t token = r.next(); c(code); c(token); noise.back().send(static_cast<uint8_t>(net::Ask::Return), c.bytes()); }
        }
        for (int i = 0; i < 40; ++i) {
            std::string s(r.next() % 90, '\0');
            for (char& c : s) c = static_cast<char>(r.next());
            if (k % 4 == 3) noise.back().socket.write(s.data(), static_cast<int>(s.size()));  // not even messages
            else noise.back().send(static_cast<uint8_t>(r.next() % 14), s);
        }
        noise.back().pump();
    }
    for (int i = 0; i < 200; ++i) { t.turn(); for (net::Link& l : noise) { l.pump(); uint8_t kind; std::string s; while (l.next(kind, s)) CHECK(kind == static_cast<uint8_t>(net::Tell::Welcome) || kind == static_cast<uint8_t>(net::Tell::Error) || kind == static_cast<uint8_t>(net::Tell::Pong) || kind == static_cast<uint8_t>(net::Tell::Room)); } }
    const size_t before = host.views.size();
    CHECK(t.until([&] { return host.views.size() > before + 40; }) && host.phase() == net::Client::Phase::Battle);

    // A player who floods the server with commands is slowed down, one who sends nonsense in place of a command is put out.
    for (int i = 0; i < 100; ++i) host.command(on(CommandType::Repair, 0x80000001u));
    CHECK(t.until([&] { return host.trouble == net::Error::TooFast; }));
    CHECK(host.phase() == net::Client::Phase::Battle);
}

// Anyone can run a server, so the game does not believe one blindly either.
void net_a_false_server_does_no_harm() {
    const std::vector<uint8_t> cities = net::startCities(gData, gMap);
    net::Opening good;
    good.seats = {{0, cityNumber("riyadh"), 0, "one"}, {1, cityNumber("tabuk"), 1, "two"}};
    CHECK(net::sound(good, cities));
    const auto spoilt = [&](auto change) { net::Opening o = good; change(o); return !net::sound(o, cities); };
    CHECK(spoilt([](net::Opening& o) { o.seats[1].city = 250; }));                      // no such city
    CHECK(spoilt([](net::Opening& o) { o.seats[1].city = cityNumber("makkah"); }));     // no place for a base
    CHECK(spoilt([](net::Opening& o) { o.seats[1].city = cityNumber("abha"); }));       // not one of the five
    CHECK(spoilt([](net::Opening& o) { o.seats[1].slot = 5; }) && spoilt([](net::Opening& o) { o.seats[1].team = 5; }));
    CHECK(spoilt([](net::Opening& o) { o.seats[1].city = o.seats[0].city; }));
    CHECK(spoilt([](net::Opening& o) { o.seats[1].slot = 0; }) && spoilt([](net::Opening& o) { o.seats[1].slot = 200; }));
    CHECK(spoilt([](net::Opening& o) { o.seats[0].team = 99; }) && spoilt([](net::Opening& o) { o.me = 2; }) && spoilt([](net::Opening& o) { o.seats.pop_back(); }));

    std::string error, from;
    const net::Socket door = net::Socket::listen(0, true, error);
    CHECK(door.open());
    net::Client player(5);
    player.connect("127.0.0.1:" + std::to_string(door.port()), "me", net::Client::Aim::Create, "");
    std::unique_ptr<net::Link> line;
    const auto turn = [&](auto done) {
        for (int i = 0; i < 3000 && !done(); ++i) {
            player.update();
            if (!line) { net::Socket s = door.accept(from); if (s.open()) line = std::make_unique<net::Link>(std::move(s), 1 << 16); }
            if (line) line->pump();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return done();
    };
    CHECK(turn([&] { return player.phase() == net::Client::Phase::Greeting; }));
    if (!line) return;
    line->send(static_cast<uint8_t>(net::Tell::Welcome), "");
    CHECK(turn([&] { return player.phase() == net::Client::Phase::Lobby; }));

    const auto room = [&](const std::string& name, uint8_t team) {
        net::Room r;
        r.code = "ABCDE";
        r.slots[1].who = net::Who::Person;
        r.slots[1].name = name;
        r.slots[1].team = team;
        Archive a;
        r.io(a);
        line->send(static_cast<uint8_t>(net::Tell::Room), a.bytes());
    };
    const auto start = [&](const net::Opening& o) { net::Opening copy = o; Archive a; copy.io(a); line->send(static_cast<uint8_t>(net::Tell::Start), a.bytes()); };
    room(std::string(5000, 'x'), 1);
    room("x", 77);
    turn([n = 0]() mutable { return ++n > 100; });
    CHECK(player.phase() == net::Client::Phase::Lobby);  // neither was taken for a room
    const std::string tails(20, static_cast<char>(0x80));  // bytes that only ever continue a letter
    room(tails, 1);
    CHECK(turn([&] { return player.phase() == net::Client::Phase::Room; }) && player.room().slots[1].name.empty());
    line->send(static_cast<uint8_t>(net::Tell::View), "too early");
    net::Opening bad = good;
    bad.seats[1].team = 200;
    start(bad);
    bad = good;
    bad.seats[1].name = tails + "two" + tails;
    start(bad);
    CHECK(turn([&] { return player.opening.has_value(); }));
    if (player.opening) CHECK(player.opening->seats[1].name == "two" && player.opening->seats[1].team == 1);
    CHECK(player.views.empty());
    player.opening.reset();
    start(good);
    line->send(static_cast<uint8_t>(net::Tell::Welcome), "");
    start(good);
    turn([n = 0]() mutable { return ++n > 100; });
    CHECK(!player.opening && player.phase() == net::Client::Phase::Battle);  // a match under way is not started again, by no way round
    for (int i = 0; i < 4000; ++i) line->send(static_cast<uint8_t>(net::Tell::View), std::string(50, 'x'));
    CHECK(turn([&] { return player.phase() != net::Client::Phase::Battle; }) && player.views.empty());  // it does not fill the memory

    // Opening the room and starting anew, over and over, ends the connection.
    player.leave();
    line.reset();
    player.connect("127.0.0.1:" + std::to_string(door.port()), "me", net::Client::Aim::Create, "");
    CHECK(turn([&] { return line && player.phase() == net::Client::Phase::Greeting; }));
    if (!line) return;
    line->send(static_cast<uint8_t>(net::Tell::Welcome), "");
    room("two", 1);
    start(good);
    CHECK(turn([&] { return player.opening.has_value(); }) && player.phase() == net::Client::Phase::Battle);
    player.opening.reset();
    room("two", 1);
    start(good);
    CHECK(turn([&] { return player.phase() == net::Client::Phase::Lost; }) && !player.opening);

    // Nor does a new connection to the same match open the way: the server could break the old one at will.
    const auto back = [&] {
        line.reset();
        player.reconnect();
        CHECK(turn([&] { return line && player.phase() == net::Client::Phase::Greeting; }));
        if (!line) return;
        line->send(static_cast<uint8_t>(net::Tell::Welcome), "");
        net::Room r;
        r.code = "ABCDE";
        r.token = 7;
        r.started = true;
        Archive a;
        r.io(a);
        line->send(static_cast<uint8_t>(net::Tell::Room), a.bytes());
        start(good);
    };
    back();
    CHECK(turn([&] { return player.phase() == net::Client::Phase::Lost; }) && !player.opening);
    std::this_thread::sleep_for(std::chrono::milliseconds(2100));
    back();  // a true return, a little later
    CHECK(turn([&] { return player.opening.has_value(); }) && player.phase() == net::Client::Phase::Battle);
}

// A connection that never says who it is does not keep a place, however busy it looks.
void net_a_slow_greeting_is_cut() {
    net::Server::Options o = here(1);
    o.greeting = 0.5f;
    Table t(o);
    std::string error;
    net::Link slow(net::Socket::connect("127.0.0.1 " + std::to_string(t.server.port()), error), 1 << 16);
    const auto t0 = std::chrono::steady_clock::now();
    const auto passed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    bool open = true;
    double next = 0.05;
    while (open && passed() < 5) {
        t.turn();
        if (passed() > next) { const char one = next < 0.1 ? 100 : 0; slow.socket.write(&one, 1); next += 0.05; }  // the length of a message that never comes
        open = slow.pump();
    }
    CHECK(!open && passed() > 0.4);
    CHECK(t.join("host", "new").phase() == net::Client::Phase::Room);
}

// Three computers' worth of players, one of them driven by the machine on the server, over TCP from the room to the battle.
void net_match_over_a_real_connection() {
    net::Server::Options o = here(40);
    o.standIn = 30;
    Table t(o);
    struct Seat { net::Client* line; std::unique_ptr<World> world; ViewReader reader; std::unique_ptr<AiPlayer> hands; bool idle = false; };
    std::vector<Seat> seats(3);
    seats[0].line = &t.join("one", "new");
    const std::string code = seats[0].line->room().code;
    seats[1].line = &t.join("two", code);
    seats[2].line = &t.join("three", code);
    const char* cities[] = {"riyadh", "tabuk", "jeddah"};
    for (size_t i = 0; i < 3; ++i) { seats[i].line->place(cityNumber(cities[i]), static_cast<uint8_t>(i % 2)); seats[i].line->ready(true); }
    seats[0].line->slot(3, net::Who::Normal, cityNumber("jizan"), 1);
    t.settle();
    seats[0].line->start();
    int shown = 0;
    const auto play = [&](float until) {
        const auto t0 = std::chrono::steady_clock::now();
        for (;;) {
            t.turn();
            float now = 0;
            for (Seat& s : seats) {
                if (s.line->opening) {
                    s.world = std::make_unique<World>(gData, gMap, net::setupOf(gMap, s.line->opening->seats));
                    net::Client* line = s.line;
                    s.world->mirror(s.line->opening->me, [line](const Command& c) { line->command(c); });
                    if (!s.hands) s.hands = std::make_unique<AiPlayer>(s.line->opening->me, Difficulty::Normal, 9);
                    s.reader = ViewReader();
                    s.line->opening.reset();
                }
                while (!s.line->views.empty()) {
                    CHECK(s.reader.apply(s.line->views.front(), *s.world));
                    s.line->views.pop_front();
                    ++shown;
                    if (!s.idle) s.hands->tick(*s.world);
                }
                if (s.world) now = std::max(now, s.world->seconds());
            }
            if (now >= until) return true;
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > 45) return false;
        }
    };
    CHECK(play(150));
    const World* real = t.server.world(code);
    CHECK(real && real->playerCount() == 4);
    if (!real) return;
    for (PlayerId p = 0; p < 4; ++p) CHECK(real->has(p, BuildingType::Power) && real->player(p).stats.unitsBuilt >= 3);  // orders arrive and are carried out
    CHECK(seats[0].world->allied(0, 2) && !seats[0].world->allied(0, 1));
    CHECK(seats[0].world->building(find(*real, 2, BuildingType::Hq)->id));
    // A building of the other side is known only where someone of the own side has seen a part of it, if only its edge.
    int edges = 0;
    for (const Seat& s : seats)
        for (const Building& b : s.world->buildings()) {
            const PlayerId me = s.world->mirrored();
            if (!b.alive || s.world->allied(b.owner, me)) continue;
            bool seen = false;
            for (int y = 0; y < gData[b.type].h; ++y)
                for (int x = 0; x < gData[b.type].w; ++x) seen |= real->vision(me, {static_cast<float>(b.cx + x) + 0.5f, static_cast<float>(b.cy + y) + 0.5f}) != 0;
            CHECK(seen);
            edges += seen && real->vision(me, b.pos) == 0;
        }
    if (edges) std::printf("    %d known by an edge only\n", edges);
    std::printf("    two knows the headquarters at Jeddah: %d, has been there: %d\n", seats[1].world->building(find(*real, 2, BuildingType::Hq)->id) != nullptr, real->vision(1, find(*real, 2, BuildingType::Hq)->pos) != 0);

    // Orders to other people's troops are refused.
    EntityId theirs = 0;
    for (const Unit& u : real->units()) if (u.alive && u.owner == 1) theirs = u.id;
    seats[0].line->refusals.clear();
    seats[0].line->command(unitsTo(CommandType::Move, {theirs}, at("riyadh")));
    const bool went = play(155);
    const std::vector<Result>& answers = seats[0].line->refusals;  // an order of the player's own may be refused at the same moment
    CHECK(went && std::find(answers.begin(), answers.end(), Result::NotYours) != answers.end());
    for (const Seat& s : seats) CHECK(!s.line->trouble);  // the limit on messages does not get in the way of play

    // One loses the connection. After a while a computer takes over for him, and hands back what is there when he returns.
    net::Client& two = *seats[1].line;
    two.reconnect();  // drops the old connection
    t.frozen = &two;
    for (Seat& s : seats) s.line->news.clear();
    const auto told = [&](net::News what) { return std::any_of(seats[0].line->news.begin(), seats[0].line->news.end(), [&](const net::Client::Report& r) { return r.what == what && r.player == 1; }); };
    CHECK(play(200));
    CHECK(told(net::News::Lost) && told(net::News::Stand) && !told(net::News::Back) && !real->player(1).defeated);
    CHECK(seats[0].line->room().slots[1].away);
    t.frozen = nullptr;
    seats[1].world.reset();
    CHECK(play(215) && told(net::News::Back) && two.phase() == net::Client::Phase::Battle && !seats[0].line->room().slots[1].away);
    CHECK(seats[1].world && seats[1].world->mirrored() == 1);
    // Nothing is under way any more: what everyone sees is what is there.
    const uint32_t stop = real->now();
    while (seats[0].world->now() < stop || seats[1].world->now() < stop || seats[2].world->now() < stop) if (!play(seats[0].world->seconds() + kDt)) break;
    CHECK(seats[1].world->unit(find(*real, 1, BuildingType::Hq)->id) == nullptr && seats[1].world->has(1, BuildingType::Hq) && seats[1].world->headcount(1) > 0);
    std::printf("    %d views shown, %.1f KB a second for one player, slowest tick %.1f ms\n", shown, static_cast<double>(seats[0].line->received()) / 1024 / static_cast<double>(real->seconds()), t.server.slowest);

    // One side gives up: the match ends for everyone, and the host opens the room again.
    seats[0].line->concede();
    seats[2].line->concede();
    CHECK(t.until([&] { return real->over(); }));
    play(real->seconds());
    CHECK(seats[0].world->over() && seats[1].world->over() && seats[1].world->won(1) && !seats[0].world->won(0) && !seats[2].world->won(2));
    CHECK(seats[0].world->player(1).stats.unitsBuilt == real->player(1).stats.unitsBuilt);  // now the books are open
    seats[0].line->start();
    CHECK(t.until([&] { return seats[1].line->phase() == net::Client::Phase::Room && seats[2].line->phase() == net::Client::Phase::Room; }));
    CHECK(!seats[1].line->room().started && seats[1].line->room().slots[1].who == net::Who::Person);
}

// A device where a picture takes `fixed` seconds and `drawn` more for the whole screen's pixels.
float settledShare(float fixed, float drawn) {
    Pace p;
    for (int i = 0; i < 4000; ++i) p.step(fixed + drawn * p.share() * p.share());
    return p.share();
}

void pace_finds_the_right_picture_size() {
    CHECK(settledShare(0.004f, 0.010f) == 1.0f);   // quick enough: nothing changes
    CHECK(settledShare(0.006f, 0.030f) == 0.8f);   // a little too slow
    CHECK(settledShare(0.006f, 0.080f) == 0.5f);   // a weak chip
    CHECK(settledShare(0.050f, 0.001f) == 1.0f);   // the pixels are not what takes the time: the picture stays sharp
    Pace p;
    for (int i = 0; i < 1000; ++i) CHECK(!p.step(0.6f));  // loading tells nothing
}

struct Test { const char* name; void (*fn)(); };
#define T(f) {#f, f}
const Test kTests[] = {
    T(city_under_attack_works_less_but_never_falls_to_ruins), T(city_lost_is_no_defeat_but_headquarters_is), T(city_of_ones_own_gives_land_for_building), T(land_that_slopes_is_levelled_for_money), T(land_has_three_districts_around_every_city), T(land_around_jizan_is_enough_for_large_bases), T(city_state_is_saved_and_sent),
    T(pace_finds_the_right_picture_size), T(teams_share_sight_and_do_no_harm), T(teams_hq_loss_in_combat), T(teams_last_one_standing_wins), T(teams_every_start_city_can_live), T(map_jizan_expansion_supports_a_mixed_base), T(map_room_to_build_is_kept),
    T(net_view_tells_what_is_seen_and_no_more), T(net_view_survives_damaged_messages), T(net_names_are_tidied), T(net_a_room_holds_five_each_in_a_city_of_their_own), T(net_room_rules), T(net_strangers_do_no_harm), T(net_a_false_server_does_no_harm), T(net_a_slow_greeting_is_cut), T(net_match_over_a_real_connection),
    T(data_rules_reject_bad_input), T(map_matches_the_real_country), T(map_sites_reachable_and_holy_cities_closed), T(five_saudi_landmark_cities_persist_under_attack), T(map_rejects_damaged_files),
    T(economy_books_always_balance), T(economy_cannot_overspend), T(economy_upkeep_shortfall_weakens_the_army), T(economy_logistics_centres_have_diminishing_returns),
    T(base_construction_requirements_and_time), T(base_placement_rules), T(base_low_power_slows_production),
    T(base_production_cancel_sell_and_queue_limit), T(base_technology_unlocks_tanks),
    T(levels_global_research_preserves_orders), T(levels_scout_drones_launch_at_two), T(production_batch_is_atomic_and_cancel_matches_model), T(levels_cost_more_and_give_more), T(levels_open_buildings_and_units), T(levels_buildings_are_upgraded_for_money_and_time), T(levels_pass_from_the_building_to_its_units),
    T(levels_bring_abilities), T(levels_do_not_win_by_themselves), T(levels_are_used_by_the_opponent),
    T(security_forged_commands_are_refused), T(security_stale_ids_do_not_reach_new_units),
    T(move_across_the_country_by_road), T(move_mountains_stop_vehicles_but_not_infantry), T(move_whole_map_search_is_quick), T(move_large_group_arrives_without_overlap), T(move_to_water_goes_to_the_shore),
    T(combat_every_unit_has_a_counter), T(combat_ridge_blocks_direct_fire), T(combat_artillery_needs_a_spotter_and_has_a_minimum_range),
    T(combat_turret_defends_only_with_power), T(combat_repair_centre_heals_for_money),
    T(sites_change_hands_and_can_be_contested), T(vision_hides_distant_enemies_and_remembers_ground),
    T(oil_wells_stand_on_real_fields_and_can_be_reached), T(a_loaded_battle_goes_on_exactly_as_it_would_have), T(a_damaged_save_is_refused_and_a_forged_one_cannot_crash),
    T(oil_pump_needs_a_well_and_someone_there), T(a_unit_leaves_the_spot_that_is_built_on), T(oil_becomes_money_only_through_the_refinery),
    T(oil_tanker_obeys_orders_and_resumes), T(oil_refinery_brings_a_tanker_and_builds_more),
    T(extractor_earns_money_with_nothing_but_a_refinery), T(extractor_goes_to_the_well_it_is_sent_to), T(extractor_keeps_away_from_danger_and_waits_without_a_refinery), T(extractors_stay_away_from_a_well_where_one_was_lost), T(battles_saved_by_older_versions_still_open),
    T(oil_low_power_slows_the_pumps), T(ai_lives_from_oil),
    T(air_base_builds_and_parks_aircraft), T(air_strike_takes_off_bombs_returns_and_rearms), T(air_never_crosses_the_holy_cities), T(air_defence_hits_aircraft_and_nothing_else),
    T(air_parked_aircraft_are_targets_for_ground_troops), T(air_helicopter_hovers_and_kills_tanks), T(air_fighters_scramble_against_raiders), T(air_without_a_base_ends_when_the_fuel_does),
    T(air_patrol_comes_home_before_the_fuel_ends), T(air_aircraft_do_not_hold_cities), T(victory_survives_loss_of_industry_army_and_income), T(levels_specialists_leave_the_production_line), T(levels_presentation_and_reserve), T(air_lift_preserves_cargo_levels), T(levels_interception_and_jamming), T(air_saved_sorties_go_on_exactly),
    T(sea_has_two_waters_and_eleven_cities_on_them), T(ship_yard_stands_on_the_shore_of_every_coastal_city), T(ship_yard_builds_repairs_and_calls_ships_home), T(ship_sails_only_where_there_is_water),
    T(ship_guns_reach_the_shore_and_the_shore_fires_back), T(ship_submarine_is_hidden_until_sonar_or_its_own_shot), T(ship_carries_troops_across_the_sea), T(ship_that_sinks_takes_its_troops_along), T(ship_does_not_hold_a_city), T(ship_battle_saved_at_sea_goes_on_exactly),
    T(plan_pause_deadline_and_rally_roundtrip), T(plan_waits_for_allied_reinforcements), T(expert_scouts_and_pays_for_expansion),
    T(rally_point_is_shared_by_many_buildings_and_aircraft_fly_there), T(plan_goes_through_its_stages_and_comes_home), T(plan_waits_until_the_target_is_destroyed), T(plan_is_not_stopped_by_one_small_enemy), T(plan_defenders_answer_and_return_to_their_post), T(plan_can_be_changed_and_called_off_and_groups_are_separate), T(plan_brings_aircraft_over_the_troops), T(plan_forged_ones_are_refused), T(plan_saved_half_way_goes_on_exactly_and_shows_only_to_its_owner), T(plan_many_groups_in_a_large_battle_fit_the_tick_budget),
    T(victory_when_headquarters_falls), T(ai_builds_expands_and_fights), T(ai_drives_a_lone_raider_out_of_its_city), T(ai_is_deterministic), T(ai_attacks_a_player_who_never_leaves_the_base), T(ai_hard_attack_comes_from_two_sides_at_once), T(ai_hard_wave_shot_up_on_the_way_turns_back), T(ai_hard_attacks_again_only_with_more), T(ai_goes_to_sea), T(ai_hard_builds_behind_its_headquarters), T(ai_hard_fleet_gathers_before_it_answers), T(ai_saved_naval_war_goes_on_exactly),
    T(balance_start_cities_pay_alike_whoever_holds_them), T(balance_both_sides_find_as_much_oil_near_home), T(balance_the_first_wave_leaves_the_enemy_base_alone), T(performance_240_units_fit_the_tick_budget),
    T(mission_file_errors_name_their_line), T(mission_forces_stand_where_they_should), T(mission_goals_open_in_turn_and_pay_once), T(mission_can_be_lost_in_every_way),
    T(mission_counts_what_was_brought_destroyed_and_sunk), T(mission_limits_what_can_be_built_and_taken), T(mission_troops_guard_their_post_and_press_their_attack),
    T(mission_level_changes_the_enemy_not_the_rules), T(mission_saved_half_way_goes_on_exactly), T(mission_forged_save_cannot_crash),
    T(missions_are_won_easy_1_to_6), T(missions_are_won_easy_7_and_8), T(missions_are_won_normal_1_to_6), T(missions_are_won_normal_7), T(missions_are_won_normal_8),
    T(missions_are_won_hard_1_to_4), T(missions_are_won_hard_5_and_6), T(missions_are_won_hard_7), T(missions_are_won_hard_8),
    T(missions_are_not_won_by_waiting_1_to_6), T(missions_are_not_won_by_waiting_7_and_8),
};

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    const std::string exe = argv[0];
    const size_t cut = exe.find_last_of("/\\");
    const std::string beside = (cut == std::string::npos ? std::string(".") : exe.substr(0, cut)) + "/..";
    if (!loadAll(beside) && !loadAll(".")) { std::printf("game data not found\n"); return 2; }

    if (argc >= 5 && !std::strcmp(argv[1], "--match")) {
        const MatchResult r = play(static_cast<uint64_t>(std::atoi(argv[2])), static_cast<Difficulty>(std::atoi(argv[3])), static_cast<Difficulty>(std::atoi(argv[4])),
                                   argc > 5 ? static_cast<float>(std::atof(argv[5])) : 60, true);
        std::printf("RESULT seed %s: %s winner P%d after %.1f min, peak %d units, tick mean %.2f ms worst %.1f ms\n", argv[2], r.over ? "over" : "UNFINISHED",
                    r.winner == kNeutral ? -1 : r.winner, r.minutes, r.peak, r.meanMs, r.worstMs);
        return r.over ? 0 : 1;
    }
    if (argc >= 5 && !std::strcmp(argv[1], "--sea")) {  // --sea <seed> <city> <city> [level] [minutes]: the war at sea, told event by event
        const Difficulty d = static_cast<Difficulty>(argc > 5 ? std::atoi(argv[5]) : 2);
        seaWar(static_cast<uint64_t>(std::atoi(argv[2])), argv[3], argv[4], d, d, argc > 6 ? static_cast<float>(std::atof(argv[6])) : 30, true);
        return 0;
    }
    if (argc >= 4 && !std::strcmp(argv[1], "--idle")) {  // --idle <level> <seed>: how soon a player who does nothing is attacked, and falls
        const int level = std::atoi(argv[2]);
        World w(gData, gMap, duel(static_cast<uint64_t>(std::atoi(argv[3]))));
        AiPlayer ai(1, static_cast<Difficulty>(std::clamp(level, 0, 2)), static_cast<uint64_t>(std::atoi(argv[3])) + 7);
        const Vec2 home = find(w, 0, BuildingType::Hq)->pos;
        float first = 0;
        int most = 0;
        for (int i = 0; i < 40 * 60 * kTicksPerSecond && !w.over(); ++i) {
            ai.tick(w); w.tick();
            if (i % kTicksPerSecond) continue;
            int near = 0;
            for (const Unit& u : w.units()) near += u.alive && u.owner == 1 && gData[u.type].weapon.armed() && distance(u.pos, home) < 22;
            most = std::max(most, near);
            if (near >= 5 && first == 0) first = w.seconds() / 60;
        }
        std::printf("level %d seed %s: attacked at %.1f min, up to %d at once, fell at %.1f min\n", level, argv[3], static_cast<double>(first), most, w.over() ? static_cast<double>(w.seconds() / 60) : 0.0);
        return 0;
    }
    if (argc >= 3 && !std::strcmp(argv[1], "--wells")) {  // --wells <city> [count]: what one extractor earns at the nearest wells, with a refinery at the base
        if (!gMap.site(argv[2])) { std::printf("no such city: %s\n", argv[2]); return 2; }
        for (size_t i = 0; i < static_cast<size_t>(argc > 3 ? std::atoi(argv[3]) : 10); ++i) {
            Setup s = duel();
            s.startSites = {argv[2], std::strcmp(argv[2], "tabuk") ? "tabuk" : "riyadh"};
            World w(gData, gMap, s);
            give(w, 0, BuildingType::Power);
            const EntityId r = give(w, 0, BuildingType::Refinery);
            const Vec2 home = w.building(r)->pos;
            const Well& k = nearestWell(home, i);
            const EntityId u = w.spawnUnit(0, UnitType::Extractor, home + Vec2{0, 3});
            w.execute(0, unitsTo(CommandType::Haul, {u}, k.pos()));
            run(w, 100);  // the first trip does not count
            const Money before = w.player(0).stats.oilSold + w.unit(u)->cargo;
            run(w, 400);
            std::printf("%-10s %-11s %3.0f cells, yield %.2f: %5.1f a second\n", argv[2], gMap.fields[static_cast<size_t>(k.field)].id.c_str(), static_cast<double>(distance(k.pos(), home)), static_cast<double>(k.yield), static_cast<double>(w.player(0).stats.oilSold + w.unit(u)->cargo - before) / kCredit / 400);
        }
        return 0;
    }
    if (argc >= 5 && !std::strcmp(argv[1], "--mission")) {
        const MissionDef* m = gCampaign.find(argv[2]);
        if (!m) { std::printf("no such mission: %s\n", argv[2]); return 2; }
        const int seed = argc > 6 ? std::atoi(argv[6]) : 1;
        const MissionLog r = playMission(*m, static_cast<Difficulty>(std::atoi(argv[3])), std::atoi(argv[4]), argc > 5 ? static_cast<float>(std::atof(argv[5])) : 45, static_cast<uint64_t>(seed), argc > 7);
        constexpr const char* kEnds[] = {"open", "WON", "base lost", "force lost", "goal failed", "time up"};
        std::printf("MISSION %s level %s player %s seed %d: %s%s%s, %d stars, %.1f min, lost %d killed %d peak %d\n", argv[2], argv[3], argv[4], seed, kEnds[static_cast<int>(r.ending)], r.cause >= 0 ? " " : "",
                    r.cause >= 0 ? m->goals[static_cast<size_t>(r.cause)].id.c_str() : "", r.stars, r.minutes, r.lost, r.killed, r.peak);
        return 0;
    }
    if (argc >= 7 && !std::strcmp(argv[1], "--brawl")) {
        Setup s;
        s.seed = static_cast<uint64_t>(std::atoi(argv[2]));
        for (int i = 5; i < argc; ++i) {
            const std::string a = argv[i];
            s.startSites.push_back(a.substr(0, a.find(':')));
            if (!gMap.site(s.startSites.back())) { std::printf("no such city: %s\n", a.c_str()); return 2; }
            s.teams.push_back(static_cast<uint8_t>(std::atoi(a.c_str() + a.find(':') + 1)));
        }
        s.fair = !std::getenv("UNFAIR");
        World w(gData, gMap, s);
        std::vector<AiPlayer> ais;
        for (PlayerId p = 0; p < w.playerCount(); ++p) ais.emplace_back(p, static_cast<Difficulty>(std::clamp(std::atoi(argv[3]), 0, 3)), s.seed * 8 + p);
        double worst = 0, late = 0, sum = 0;
        size_t most = 0;
        int ticks = 0;
        while (!w.over() && w.seconds() < std::atof(argv[4]) * 60) {
            const auto t0 = std::chrono::steady_clock::now();
            for (AiPlayer& ai : ais) ai.tick(w);
            w.tick();
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            sum += ms; late += ms; ++ticks;
            worst = std::max(worst, ms);
            for (const Event& e : w.events()) if (e.type == EventType::PlayerDefeated) std::printf("  %5.1fm %s is out\n", static_cast<double>(w.seconds()) / 60, s.startSites[e.owner].c_str());
            if (w.now() % (5 * 60 * kTicksPerSecond)) continue;
            size_t alive = 0;
            for (const Unit& u : w.units()) alive += u.alive;
            most = std::max(most, alive);
            std::printf("  %5.1fm %4zu units, %.1f ms a tick |", static_cast<double>(w.seconds()) / 60, alive, late / (5 * 60 * kTicksPerSecond));
            for (PlayerId p = 0; p < w.playerCount(); ++p) std::printf(" %s %d units %lld/s", s.startSites[p].c_str(), w.headcount(p), static_cast<long long>(w.player(p).incomePerSecond / kCredit));
            std::printf("\n");
            late = 0;
        }
        for (PlayerId p = 0; std::getenv("UNFAIR") == nullptr && p < w.playerCount(); ++p) std::printf("SEAT %s %d %d\n", s.startSites[p].c_str(), w.won(p), w.player(p).defeated);
        std::printf("BRAWL %s after %.1f min, team %d, tick mean %.2f ms worst %.1f ms\n", w.over() ? "over" : "UNFINISHED", static_cast<double>(w.seconds()) / 60, w.over() && w.winner() != kNeutral ? w.player(w.winner()).team : -1, sum / ticks, worst);
        return 0;
    }
    if (argc >= 2 && !std::strcmp(argv[1], "--starts")) {
        for (const Site& site : gMap.sites) {
            if (site.isProtected) continue;
            Setup s;
            s.startSites = {site.id, site.id == "riyadh" ? "tabuk" : "riyadh"};
            World w(gData, gMap, s);
            const Building* hq = find(w, 0, BuildingType::Hq);
            if (!hq) { std::printf("%-10s no room for a headquarters\n", site.id.c_str()); continue; }
            int near[3] = {};
            float closest = 1e9f, yield = 0;
            for (const Well& k : gMap.wells) {
                if (gMap.region(MoveClass::Tracked, gMap.index(k.pos())) != gMap.region(MoveClass::Tracked, gMap.index(hq->pos + Vec2{0, 3}))) continue;
                const float d = distance(k.pos(), hq->pos);
                near[0] += d < 25; near[1] += d < 50; near[2] += d < 80;
                closest = std::min(closest, d);
                yield += k.yield / (12 + d);
            }
            int room = 0;
            for (int y = -14; y <= 14; ++y) for (int x = -14; x <= 14; ++x) room += w.ground(BuildingType::Factory, hq->cx + x, hq->cy + y) == Result::Ok;
            std::printf("%-10s tier %d, HQ %4.1f cells off, room %3d, nearest well %5.1f, wells within 25/50/80: %2d %2d %2d, worth %.2f, sea %d, oil %.2f trade\n", site.id.c_str(), site.tier, static_cast<double>(distance(hq->pos, site.pos)), room, static_cast<double>(closest), near[0], near[1], near[2], static_cast<double>(yield), site.sea, static_cast<double>(World::oilNear(gMap, site)));
        }
        return 0;
    }
    if (argc >= 6 && !std::strcmp(argv[1], "--series")) {
        const int first = std::atoi(argv[2]), count = std::atoi(argv[3]);
        const std::vector<std::string> cities = argc > 8 ? std::vector<std::string>{argv[7], argv[8]} : std::vector<std::string>{"riyadh", "tabuk"};
        for (const std::string& c : cities) if (!gMap.site(c)) { std::printf("no such city: %s\n", c.c_str()); return 2; }
        for (int s = first; s < first + count; ++s) {
            std::vector<Sample> samples;
            const MatchResult r = play(static_cast<uint64_t>(s), static_cast<Difficulty>(std::atoi(argv[4])), static_cast<Difficulty>(std::atoi(argv[5])),
                                       argc > 6 ? static_cast<float>(std::atof(argv[6])) : 45, false, cities, &samples);
            std::printf("MATCH %d %s %.1f |", s, r.winner == kNeutral ? "none" : cities[r.winner].c_str(), r.minutes);
            for (size_t i = 0; i < samples.size(); ++i)
                std::printf(" %zum income %lld:%lld oil %lld:%lld (%d.%d.%d.%d:%d.%d.%d.%d) cities %d:%d kills %d:%d levels %d.%d:%d.%d |", (i + 1) * 5, samples[i].income[0], samples[i].income[1], samples[i].oil[0], samples[i].oil[1], samples[i].plant[0][0], samples[i].plant[0][1], samples[i].plant[0][2], samples[i].plant[0][3], samples[i].plant[1][0], samples[i].plant[1][1], samples[i].plant[1][2], samples[i].plant[1][3],
                            samples[i].sites[0], samples[i].sites[1], samples[i].kills[0], samples[i].kills[1], samples[i].tech[0], samples[i].raised[0], samples[i].tech[1], samples[i].raised[1]);
            std::printf("\n");
        }
        return 0;
    }
    int ran = 0, failed = 0;
    for (const Test& t : kTests) {
        if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
        const int before = gFailures;
        const auto t0 = std::chrono::steady_clock::now();
        std::printf("  %s\n", t.name);
        t.fn();
        ++ran;
        if (gFailures != before) { ++failed; std::printf("  ^ FAILED\n"); }
        const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (s > 2) std::printf("    (%.1f s)\n", s);
    }
    std::printf("%d tests, %d failed\n", ran, failed);
    return failed || !ran ? 1 : 0;
}
