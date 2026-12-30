// The campaign file, and the part of World that runs a mission.
#include "gc/Mission.h"
#include <algorithm>
#include <cstdlib>
#include "gc/World.h"

namespace gc {
namespace {

using Words = std::vector<std::string>;

Words split(std::string_view line) {
    Words w;
    while (!line.empty()) {
        const size_t from = line.find_first_not_of(" \t");
        if (from == std::string_view::npos) break;
        line.remove_prefix(from);
        const size_t end = std::min(line.find_first_of(" \t"), line.size());
        w.emplace_back(line.substr(0, end));
        line.remove_prefix(end);
    }
    return w;
}
std::string trim(std::string_view s) {
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string_view::npos ? std::string() : std::string(s.substr(a, b - a + 1));
}

// One mission being read. The first problem is kept and stops the reading.
struct Reader {
    const GameData& data;
    const Map& map;
    MissionDef& m;
    std::string error;

    void fail(const std::string& why) { if (error.empty()) error = why; }
    float number(const std::string& s, float least = 0) {
        char* end = nullptr;
        const float v = std::strtof(s.c_str(), &end);
        if (s.empty() || *end || !std::isfinite(v) || v < least || v > 1e6f) fail("not a sensible number: " + s);
        return v;
    }
    int whole(const std::string& s, int least = 1) { return static_cast<int>(number(s, static_cast<float>(least))); }
    template <class T> int type(const T& defs, const std::string& s) {
        for (size_t i = 0; i < defs.size(); ++i) if (defs[i].id == s) return static_cast<int>(i);
        fail("unknown type: " + s);
        return 0;
    }
    int site(const std::string& s) {
        const Site* k = map.site(s);
        if (!k || k->isProtected) { fail("not a city that can be held: " + s); return 0; }
        return static_cast<int>(k - map.sites.data());
    }
    PlayerId owner(const std::string& s) { if (s != "me" && s != "foe") fail("neither me nor foe: " + s); return s == "foe"; }
    // hail   hail:4,-2   ghawar:0,3   120.5,300
    Vec2 place(const std::string& s) {
        const size_t colon = s.find(':');
        const std::string name = s.substr(0, colon), rest = colon == std::string::npos ? "" : s.substr(colon + 1);
        const auto pair = [&](const std::string& t) {
            const size_t comma = t.find(',');
            if (comma == std::string::npos) { fail("not a place: " + s); return Vec2{}; }
            return Vec2{number(t.substr(0, comma), -1e6f), number(t.substr(comma + 1), -1e6f)};
        };
        Vec2 p;
        if (const Site* k = map.site(name)) p = k->pos;
        else if (const OilField* f = map.field(name)) p = f->pos;
        else p = pair(name);
        if (!rest.empty()) p = p + pair(rest);
        if (!map.inside(p)) { fail("outside the map: " + s); return {}; }
        return p;
    }
    int tag(const std::string& s) {
        for (size_t i = 0; i < m.tags.size(); ++i) if (m.tags[i] == s) return static_cast<int>(i);
        m.tags.push_back(s);
        return static_cast<int>(m.tags.size()) - 1;
    }
    int goal(const std::string& s) {
        for (size_t i = 0; i < m.goals.size(); ++i) if (m.goals[i].id == s) return static_cast<int>(i);
        fail("no goal of this name above: " + s);
        return -1;
    }
    void both(const std::string& s, std::string& ar, std::string& en) {
        const size_t bar = s.find('|');
        ar = trim(s.substr(0, bar));
        en = bar == std::string::npos ? "" : trim(s.substr(bar + 1));
        if (ar.empty() || en.empty()) fail("needs its text in both languages: Arabic | English");
    }
    std::vector<Troop> troops(const std::string& list, char between) {
        std::vector<Troop> out;
        for (size_t from = 0; from <= list.size();) {
            const size_t end = std::min(list.find(between, from), list.size());
            const std::string one = list.substr(from, end - from);
            const size_t colon = one.find(':');
            Troop t;
            t.type = static_cast<UnitType>(type(data.units, one.substr(0, colon)));
            t.count = colon == std::string::npos ? 1 : whole(one.substr(colon + 1));
            if (t.count > 40) fail("too many at once: " + one);
            out.push_back(t);
            from = end + 1;
        }
        return out;
    }
    // <owner> <from> [<to>] [tag=...] [load=...] type:count ...
    Force force(const Words& w, size_t i, bool attack) {
        Force f;
        f.attack = attack;
        if (w.size() < i + (attack ? 4 : 3)) { fail("too short"); return f; }
        f.owner = owner(w[i++]);
        f.from = f.to = place(w[i++]);
        if (attack) f.to = place(w[i++]);
        for (; i < w.size(); ++i) {
            if (w[i].rfind("tag=", 0) == 0) f.tag = tag(w[i].substr(4));
            else if (w[i].rfind("load=", 0) == 0) f.load = troops(w[i].substr(5), '+');
            else { const auto one = troops(w[i], ' '); f.troops.insert(f.troops.end(), one.begin(), one.end()); }
        }
        if (f.troops.empty()) fail("no troops");
        int berths = 0;
        for (const Troop& t : f.load) { if (!data[t.type].berth()) fail("cannot go on board: " + data[t.type].id); berths += data[t.type].berth() * t.count; }
        for (const Troop& t : f.troops) {
            if (berths > 0 && berths > data[t.type].hold) fail("no room on board for the load");
            // Those that go on board leave the field, and would count as lost.
            if (f.tag >= 0 && f.owner == 0 && data[t.type].berth()) fail("a tag of the player's cannot be on troops that may board a ship: " + data[t.type].id);
        }
        return f;
    }

    // goal <id> [bonus] [after <goal>] [reward <n>] <kind> <arguments> : Arabic | English
    void readGoal(const std::string& rest) {
        const size_t colon = rest.find(" : ");
        if (colon == std::string::npos) return fail("a goal needs ' : ' before its text");
        const Words w = split(rest.substr(0, colon));
        Goal g;
        both(rest.substr(colon + 3), g.ar, g.en);
        size_t i = 0;
        const auto next = [&]() -> std::string { if (i < w.size()) return w[i++]; fail("too short"); return {}; };
        g.id = next();
        for (const Goal& o : m.goals) if (o.id == g.id) fail("two goals of the same name: " + g.id);
        std::string k = next();
        for (;; k = next()) {
            if (k == "bonus") g.bonus = true;
            else if (k == "after") g.after = goal(next());
            else if (k == "reward") g.reward = static_cast<Money>(whole(next())) * kCredit;
            else break;
            if (!error.empty()) return;
        }
        using K = Goal::Kind;
        if (k == "build") { g.kind = K::Build; g.type = type(data.buildings, next()); g.count = whole(next()); }
        else if (k == "have") { g.kind = K::Have; g.type = type(data.units, next()); g.count = whole(next()); }
        else if (k == "sell") { g.kind = K::Sell; g.count = whole(next()); }
        else if (k == "survive") { g.kind = K::Survive; g.count = whole(next()); }
        else if (k == "destroy") { g.kind = K::Destroy; g.tag = tag(next()); }
        else if (k == "keep") { g.kind = K::Keep; g.tag = tag(next()); g.count = whole(next()); }
        else if (k == "reach") { g.kind = K::Reach; g.place = place(next()); g.radius = number(next(), 2); g.tag = tag(next()); g.count = whole(next()); }
        else if (k == "kill") {
            g.kind = K::Kill;
            const std::string where = next();
            g.type = where == "land" ? 0 : where == "air" ? 1 : where == "sea" ? 2 : -1;
            if (g.type < 0) fail("kill what: land, air or sea");
            g.count = whole(next());
        } else if (k == "take" || k == "hold") {
            g.kind = k == "take" ? K::Take : K::Hold;
            while (i < w.size()) g.sites.push_back(site(w[i++]));
            if (g.sites.empty()) fail("which city?");
        } else fail("unknown kind of goal: " + k);
        if (i != w.size()) fail("more words than expected");
        m.goals.push_back(g);
    }

    // cue <seconds> | cue after <goal> <seconds>, then [every <n>] [grow <share>] [until <goal>], then say|warn <text> or wave <force>
    void readCue(const std::string& rest) {
        const Words w = split(rest);
        Cue c;
        size_t i = 0;
        const auto next = [&]() -> std::string { if (i < w.size()) return w[i++]; fail("too short"); return {}; };
        std::string k = next();
        if (k == "after") { c.after = goal(next()); k = next(); }
        c.at = number(k);
        for (k = next(); error.empty(); k = next()) {
            if (k == "every") c.every = number(next(), 5);
            else if (k == "grow") c.grow = number(next());
            else if (k == "until") c.until = goal(next());
            else break;
        }
        if (k == "say" || k == "warn") {
            c.what = k == "say" ? Cue::What::Say : Cue::What::Warn;
            both(rest.substr(rest.find(" " + k + " ") + k.size() + 2), c.ar, c.en);
        } else if (k == "wave") {
            c.what = Cue::What::Wave;
            c.force = force(w, i, true);
        } else fail("unknown cue: " + k);
        m.cues.push_back(c);
    }

    void line(const std::string& key, const std::string& rest) {
        const Words w = split(rest);
        const auto need = [&](size_t n) { if (w.size() < n) fail("too short"); return w.size() >= n; };
        if (key == "name") both(rest, m.nameAr, m.nameEn);
        else if (key == "place") both(rest, m.placeAr, m.placeEn);
        else if (key == "brief") { m.briefAr.emplace_back(); m.briefEn.emplace_back(); both(rest, m.briefAr.back(), m.briefEn.back()); }
        else if (key == "pin") { if (need(1)) m.pin = place(w[0]); }
        else if (key == "me" || key == "foe") {  // me|foe base <city>|camp funds <n> [tech <n>]
            if (!need(3)) return;
            MissionDef::Side& s = m.sides[key == "foe"];
            size_t i = 0;
            if (w[i] == "base") { s.city = w[1]; site(s.city); i = 2; }
            else if (w[i] == "camp") i = 1;
            else return fail("base <city> or camp");
            for (; i + 1 < w.size() && error.empty(); i += 2) {
                if (w[i] == "funds") s.funds = static_cast<Money>(whole(w[i + 1], 0)) * kCredit;
                else if (w[i] == "tech") { s.tech = whole(w[i + 1]); if (s.tech > kLevels) fail("the level is 1 to 7"); }
                else fail("unknown word: " + w[i]);
            }
            if (i != w.size()) fail("a word is left over");
        }
        else if (key == "theatre") {
            if (!need(4)) return;
            m.from = {number(w[0]), number(w[1])};
            m.to = {number(w[2]), number(w[3])};
            if (m.to.x < m.from.x + 40 || m.to.y < m.from.y + 40 || m.to.x > static_cast<float>(map.w) || m.to.y > static_cast<float>(map.h)) fail("a theatre is x y x y, on the map and at least 40 cells wide and high");
        }
        else if (key == "commander") { if (!need(1)) return; if (w[0] != "easy" && w[0] != "normal" && w[0] != "hard") fail("easy, normal or hard"); m.foe = w[0] == "easy" ? Difficulty::Easy : w[0] == "hard" ? Difficulty::Hard : Difficulty::Normal; }
        else if (key == "limit") { if (need(1)) m.limit = number(w[0], 60); }
        else if (key == "par") { if (need(1)) m.par = number(w[0], 60); }
        else if (key == "holds") { if (need(2)) for (size_t i = 1; i < w.size(); ++i) m.sides[owner(w[0])].holds.push_back(site(w[i])); }
        else if (key == "forbid") {
            for (const std::string& s : w) {
                if (s == "tech") { m.noResearch = true; continue; }
                bool known = false;
                for (size_t i = 0; i < data.units.size(); ++i) if (data.units[i].id == s) known = m.noUnit[i] = true;
                for (size_t i = 0; i < data.buildings.size(); ++i) if (data.buildings[i].id == s) known = m.noBuilding[i] = true;
                if (!known) fail("unknown type: " + s);
            }
        }
        else if (key == "building") {  // <owner> <place> [tag=...] type ...
            if (!need(3)) return;
            const PlayerId o = owner(w[0]);
            const Vec2 p = place(w[1]);
            int t = -1;
            for (size_t i = 2; i < w.size(); ++i)
                if (w[i].rfind("tag=", 0) == 0) t = tag(w[i].substr(4));
                else m.structures.push_back({o, static_cast<BuildingType>(type(data.buildings, w[i])), p, t});
        }
        else if (key == "unit") m.forces.push_back(force(w, 0, false));
        else if (key == "goal") readGoal(rest);
        else if (key == "cue") readCue(rest);
        else fail("unknown word: " + key);
    }

    void finish() {
        if (m.nameAr.empty() || m.placeAr.empty() || m.briefAr.empty()) fail("needs a name, a place and a briefing");
        if (m.par <= 0 || (m.limit > 0 && m.par > m.limit)) fail("needs a par time within its limit");
        if (m.pin.x <= 0) fail("needs a pin on the map");
        const auto inside = [&](Vec2 p, const std::string& what) { if (!m.within(p)) fail(what + " lies outside the theatre"); };
        const auto city = [&](int s) { inside(map.sites[static_cast<size_t>(s)].pos, map.sites[static_cast<size_t>(s)].id); };
        for (const auto& side : m.sides) { if (side.base()) inside(map.site(side.city)->pos, side.city); for (int s : side.holds) city(s); }
        for (const auto& s : m.structures) inside(s.near, "a building");
        for (const Force& f : m.forces) inside(f.from, "a unit");
        for (const Goal& g : m.goals) { for (int s : g.sites) city(s); if (g.kind == Goal::Kind::Reach) inside(g.place, "a goal"); }
        bool main = false, bonus = false;
        for (const Goal& g : m.goals) {
            main = main || (!g.bonus && !g.condition());
            bonus = bonus || g.bonus;
            if (g.tag < 0) continue;
            bool used = m.tags[static_cast<size_t>(g.tag)] == "foehq" && m.sides[1].base();
            for (const auto& s : m.structures) used = used || s.tag == g.tag;
            for (const Force& f : m.forces) used = used || f.tag == g.tag;
            for (const Cue& c : m.cues) used = used || (c.what == Cue::What::Wave && c.force.tag == g.tag);
            if (!used) fail("nothing carries the tag " + m.tags[static_cast<size_t>(g.tag)]);
        }
        if (!main || !bonus) fail("needs a goal that wins it and a bonus goal");
    }
};

float squareGap(Vec2 a, Vec2 b) { const Vec2 d = a - b; return dot(d, d); }

}  // namespace

Difficulty MissionDef::commander(Difficulty chosen) const {
    return static_cast<Difficulty>(std::clamp(static_cast<int>(foe) + static_cast<int>(chosen) - 1, 0, 2));
}

int MissionDef::scaled(int n, Difficulty chosen) {
    constexpr float k[] = {0.65f, 1, 1.25f};
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(n) * k[static_cast<int>(chosen)])));
}

const MissionDef* Campaign::find(std::string_view id) const {
    for (const MissionDef& m : missions) if (m.id == id) return &m;
    return nullptr;
}

std::string Campaign::load(std::string_view text, const GameData& data, const Map& map) {
    missions.clear();
    if (text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
    int number = 0;
    const auto close = [&]() -> std::string {
        if (missions.empty()) return "";
        Reader r{data, map, missions.back(), {}};
        r.finish();
        return r.error.empty() ? "" : "campaign.txt, mission " + missions.back().id + ": " + r.error;
    };
    while (!text.empty()) {
        ++number;
        const size_t eol = text.find('\n');
        std::string line = trim(text.substr(0, eol));
        text = eol == std::string_view::npos ? std::string_view{} : text.substr(eol + 1);
        if (!line.empty() && line.back() == '\r') line = trim(line.substr(0, line.size() - 1));
        if (line.empty() || line[0] == '#') continue;
        const size_t space = std::min(line.find(' '), line.size());
        const std::string key = line.substr(0, space), rest = trim(line.substr(space));
        const std::string at = "campaign.txt, line " + std::to_string(number) + ": ";
        if (key == "mission") {
            if (const std::string e = close(); !e.empty()) return e;
            if (rest.empty() || rest.size() > 24 || find(rest)) return at + "a mission needs a short name of its own";
            missions.emplace_back();
            missions.back().id = rest;
            missions.back().tags = {"foehq"};
            missions.back().to = {static_cast<float>(map.w), static_cast<float>(map.h)};  // the whole country unless it names a theatre
            continue;
        }
        if (missions.empty()) return at + "starts before any mission";
        Reader r{data, map, missions.back(), {}};
        r.line(key, rest);
        if (!r.error.empty()) return at + r.error;
    }
    if (missions.empty()) return "campaign.txt: no missions";
    return close();
}

// ------------------------------------------------------------------------------------ in the battle

bool World::settle(PlayerId owner, BuildingType t, Vec2 near, EntityId& id) {
    const BuildingDef& d = data_[t];
    float best = 1e9f;
    int bx = -1, by = -1;
    constexpr int kReach = 16;
    for (int dy = -kReach; dy <= kReach; ++dy)
        for (int dx = -kReach; dx <= kReach; ++dx) {
            const int x = static_cast<int>(near.x) + dx, y = static_cast<int>(near.y) + dy;
            const float gap = squareGap({static_cast<float>(x) + static_cast<float>(d.w) * 0.5f, static_cast<float>(y) + static_cast<float>(d.h) * 0.5f}, near);
            if (gap < best && ground(t, x, y) == Result::Ok && earthworks(t, x, y) <= 0) { best = gap; bx = x; by = y; }
        }
    if (bx < 0) return false;
    id = spawnBuilding(owner, t, bx, by, true);
    return true;
}

// Puts a force on the map. Whatever does not fit is left out; a test makes sure that everything does.
void World::deploy(const Force& f, float size) {
    const bool foe = f.owner != 0;
    std::vector<EntityId> placed;
    int total = 0;
    for (const Troop& t : f.troops) total += t.count;
    const int side = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<float>(total)))));
    int i = 0;
    for (const Troop& t : f.troops) {
        const UnitDef& d = data_[t.type];
        const int count = foe ? MissionDef::scaled(static_cast<int>(std::lround(static_cast<float>(t.count) * size)), level_) : t.count;
        const float gap = d.floats() ? 2.4f : 1.3f;
        for (int k = 0; k < count; ++k, ++i) {
            const Vec2 at = f.from + Vec2{static_cast<float>(i % side) - static_cast<float>(side - 1) * 0.5f, static_cast<float>(i / side) - static_cast<float>(side - 1) * 0.5f} * gap;
            const EntityId id = map_.inside(at) ? spawnUnit(f.owner, t.type, at) : 0;
            Unit* u = mutableUnit(id);
            if (!u) continue;
            if (d.hold) for (const Troop& r : f.load) for (int n = 0; n < r.count; ++n) u->riders.push_back({r.type, data_[r.type].hp, static_cast<uint8_t>(data_[r.type].tech)});
            if (f.tag >= 0) mission_.tags[static_cast<size_t>(f.tag)].push_back(id);
            if (d.pump && !foe) u->order.type = OrderType::Haul;
            if (d.flies()) continue;  // the base they come from commands them
            u->scripted = foe;
            placed.push_back(id);
        }
    }
    if (placed.empty()) return;
    if (foe) {
        MissionState::Squad s;
        s.owner = f.owner;
        s.attack = f.attack;
        s.post = s.sent = f.to;
        s.members = placed;
        mission_.squads.push_back(std::move(s));
    }
    if (!f.attack) return;
    Command c;
    c.type = foe ? CommandType::AttackMove : CommandType::Move;
    c.units = placed;
    c.pos = f.to;
    execute(f.owner, c);
}

void World::beginMission() {
    const MissionDef& m = *def_;
    mission_.tags.resize(m.tags.size());
    for (size_t p = 0; p < 2; ++p) {
        players_[p].tech = players_[p].footing = m.sides[p].tech;
        for (int s : m.sides[p].holds) sites_[static_cast<size_t>(s)].owner = static_cast<PlayerId>(p);
    }
    for (const Building& b : buildings_) if (b.alive && b.owner == 1 && b.type == BuildingType::Hq) mission_.tags[0].push_back(b.id);
    for (const MissionDef::Structure& s : m.structures) {
        EntityId id = 0;
        if (settle(s.owner, s.type, s.near, id) && s.tag >= 0) mission_.tags[static_cast<size_t>(s.tag)].push_back(id);
    }
    for (const Force& f : m.forces) deploy(f, 1);
    mission_.goals.resize(m.goals.size());
    for (size_t i = 0; i < m.goals.size(); ++i) if (m.goals[i].after < 0) mission_.goals[i].status = MissionState::Status::Open;
    mission_.cues.resize(m.cues.size());
    for (size_t i = 0; i < m.cues.size(); ++i) mission_.cues[i].due = m.cues[i].after < 0 ? static_cast<uint32_t>(m.cues[i].at * kTicksPerSecond) : MissionState::kNever;
}

int World::standing(int tag) const {
    int n = 0;
    for (EntityId id : mission_.tags[static_cast<size_t>(tag)]) n += unit(id) || building(id);
    return n;
}

// Where a goal has to be fulfilled, as far as the player's side may know.
std::vector<Vec2> World::goalPlaces(size_t i) const {
    std::vector<Vec2> out;
    if (!def_ || mission_.goals[i].status != MissionState::Status::Open) return out;
    const Goal& g = def_->goals[i];
    if (g.kind == Goal::Kind::Reach) out.push_back(g.place);
    for (int s : g.sites) if ((sites_[static_cast<size_t>(s)].owner == 0) == g.condition()) out.push_back(map_.sites[static_cast<size_t>(s)].pos);
    if (g.kind == Goal::Kind::Destroy)
        for (EntityId id : mission_.tags[static_cast<size_t>(g.tag)]) {
            if (const Building* b = building(id)) out.push_back(b->pos);
            else if (const Unit* u = unit(id); u && sees(0, *u)) out.push_back(u->pos);
        }
    return out;
}

int World::stars() const {
    if (!def_ || mission_.ending != MissionState::Ending::Won) return 0;
    bool all = true;
    for (size_t i = 0; i < def_->goals.size(); ++i) all = all && (!def_->goals[i].bonus || mission_.goals[i].status == MissionState::Status::Done);
    return 1 + all + (seconds() <= def_->par);
}

void World::updateMission() {
    using Status = MissionState::Status;
    using K = Goal::Kind;
    const MissionDef& m = *def_;
    const auto endWith = [&](MissionState::Ending e, int cause) {
        mission_.ending = e;
        mission_.cause = cause;
        over_ = true;
        winner_ = e == MissionState::Ending::Won ? 0 : 1;
        emit({EventType::GameOver, {}, {}, winner_});
    };
    const auto tell = [&](EventType t, size_t what) { Event e{t, {}, {}, 0}; e.what = static_cast<uint8_t>(what); emit(e); };

    if (players_[0].defeated) return endWith(MissionState::Ending::BaseLost, -1);
    if (!m.sides[0].base() && headcount(0) == 0) return endWith(MissionState::Ending::ForceLost, -1);

    bool won = true;
    for (size_t i = 0; i < m.goals.size(); ++i) {
        const Goal& g = m.goals[i];
        MissionState::GoalState& s = mission_.goals[i];
        if (s.status == Status::Hidden || s.status == Status::Open) won = won && (g.bonus || g.condition());
        if (s.status != Status::Open) continue;
        s.need = g.count;
        switch (g.kind) {
        case K::Build: s.have = count(0, static_cast<BuildingType>(g.type), false); break;
        case K::Have: s.have = 0; for (const Unit& u : units_) s.have += u.alive && u.owner == 0 && static_cast<int>(u.type) == g.type; break;
        case K::Sell: s.have = static_cast<int>(players_[0].stats.oilSold / kCredit); break;
        case K::Survive: s.have = static_cast<int>((tick_ - s.since) / kTicksPerSecond); break;
        case K::Kill: s.have = mission_.kills[static_cast<size_t>(g.type)]; break;
        case K::Take: case K::Hold:
            s.need = static_cast<int>(g.sites.size());
            s.have = 0;
            for (int k : g.sites) s.have += g.kind == K::Take ? sites_[static_cast<size_t>(k)].owner == 0 : sites_[static_cast<size_t>(k)].owner != 1;
            break;
        case K::Destroy: {
            const int all = static_cast<int>(mission_.tags[static_cast<size_t>(g.tag)].size());
            s.need = std::max(1, all);  // nothing there yet: it has still to arrive
            s.have = all - standing(g.tag);
            break;
        }
        case K::Reach:
            s.have = 0;
            for (EntityId id : mission_.tags[static_cast<size_t>(g.tag)]) if (const Unit* u = unit(id)) s.have += distance(u->pos, g.place) <= g.radius;
            break;
        case K::Keep: s.have = standing(g.tag); break;
        }
        if (g.condition()) {
            if (s.have >= s.need) continue;
            s.status = Status::Failed;
            tell(EventType::GoalFailed, i);
            if (!g.bonus) return endWith(MissionState::Ending::GoalFailed, static_cast<int>(i));
            continue;
        }
        if (s.have < s.need) continue;
        s.have = s.need;
        s.status = Status::Done;
        if (g.reward) players_[0].ledger.post(tick_, LedgerReason::Reward, g.reward);
        tell(EventType::GoalDone, i);
        for (size_t k = 0; k < m.goals.size(); ++k)
            if (m.goals[k].after == static_cast<int>(i)) { mission_.goals[k].status = Status::Open; mission_.goals[k].since = tick_; tell(EventType::GoalSet, k); }
        for (size_t k = 0; k < m.cues.size(); ++k)
            if (m.cues[k].after == static_cast<int>(i)) mission_.cues[k].due = tick_ + static_cast<uint32_t>(m.cues[k].at * kTicksPerSecond);
        if (!g.bonus) won = false;  // decided next time, when the goals that follow are open
    }
    if (won) {
        for (size_t i = 0; i < m.goals.size(); ++i)
            if (m.goals[i].condition() && mission_.goals[i].status == Status::Open) {
                mission_.goals[i].status = Status::Done;
                if (m.goals[i].reward) players_[0].ledger.post(tick_, LedgerReason::Reward, m.goals[i].reward);
            }
        return endWith(MissionState::Ending::Won, -1);
    }
    if (m.limit > 0 && seconds() >= m.limit) return endWith(MissionState::Ending::TimeUp, -1);

    for (size_t i = 0; i < m.cues.size(); ++i) {
        const Cue& c = m.cues[i];
        MissionState::CueState& s = mission_.cues[i];
        if (s.due == MissionState::kNever || tick_ < s.due) continue;
        if (c.until >= 0 && mission_.goals[static_cast<size_t>(c.until)].status == Status::Done) { s.due = MissionState::kNever; continue; }
        s.due = c.every > 0 ? s.due + static_cast<uint32_t>(c.every * kTicksPerSecond) : MissionState::kNever;
        if (c.what != Cue::What::Wave) tell(EventType::Message, i);
        else if (!players_[c.force.owner].defeated) {
            deploy(c.force, 1 + c.grow * static_cast<float>(s.fired));
            if (c.force.owner == 0) { Event e{EventType::Reinforced, c.force.to, {}, 0}; emit(e); }
        }
        ++s.fired;
    }
    if (tick_ % kTicksPerSecond == 0) commandSquads();
}

// Guards meet whoever comes near their post or fires at them, and go back afterwards.
// Attackers press on to their goal and then to whatever the player has around it.
void World::commandSquads() {
    std::erase_if(mission_.squads, [&](MissionState::Squad& s) {
        std::erase_if(s.members, [&](EntityId id) { return !unit(id); });
        return s.members.empty();
    });
    for (size_t k = 0; k < mission_.squads.size(); ++k) {
        MissionState::Squad& s = mission_.squads[k];
        if (players_[s.owner].defeated) continue;
        float hp = 0;
        int idle = 0;
        bool ground = false, water = false;
        Vec2 centre;
        for (EntityId id : s.members) {
            const Unit& u = *unit(id);
            hp += u.hp;
            idle += u.order.type == OrderType::Idle && !u.target;
            (data_[u.type].floats() ? water : ground) = true;
            centre = centre + u.pos * (1.0f / static_cast<float>(s.members.size()));
        }
        const bool hit = hp < s.hp - 0.5f;
        s.hp = hp;
        // The nearest of the player's units it can see and reach; anyone close enough when it is under fire.
        const Vec2 from = s.attack ? centre : s.post;
        const float reach = s.attack ? 16.0f : 15.0f;
        const auto suits = [&](const Unit& u) { return u.alive && u.owner != s.owner && !u.aloft() && (data_[u.type].floats() ? water : ground) && (sees(s.owner, u) || (hit && distance(u.pos, centre) < 26)); };
        const Unit* threat = nullptr;
        float nearest = hit ? 26.0f : reach;
        for (const Unit& u : units_)
            if (suits(u)) if (const float d = distance(u.pos, from); d < nearest) { nearest = d; threat = &u; }
        Vec2 goal = s.post;
        if (threat) { goal = threat->pos; s.quiet = tick_; s.alert = true; }
        else if (s.alert && tick_ - s.quiet < 8 * kTicksPerSecond) continue;
        else if (s.attack && distance(centre, s.post) < 9) {
            // The place is reached: on to the nearest building of the player's around it.
            const Building* next = nullptr;
            for (const Building& b : buildings_)
                if (b.alive && b.owner != s.owner && distance(b.pos, s.post) < 30 && (!next || distance(b.pos, centre) < distance(next->pos, centre))) next = &b;
            if (next && ground) goal = next->pos;
        }
        if (!threat) s.alert = false;
        const bool there = distance(centre, goal) < 6 || (!s.attack && !threat && idle == static_cast<int>(s.members.size()) && distance(centre, s.post) < 9);
        if (there && !threat) continue;
        if (distance(goal, s.sent) < 4 && idle * 2 < static_cast<int>(s.members.size())) continue;  // already under way
        s.sent = goal;
        Command c;
        c.type = CommandType::AttackMove;
        c.units = s.members;
        c.pos = goal;
        execute(s.owner, c);
    }
}

}  // namespace gc
