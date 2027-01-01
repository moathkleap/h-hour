#include "Game.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "raymath.h"

using namespace gc;
using text::pick;

namespace {
constexpr float kTop = 44;

const std::string& nameOf(const UnitDef& d) { return text::pick(d.nameAr, d.nameEn); }
const std::string& nameOf(const BuildingDef& d) { return text::pick(d.nameAr, d.nameEn); }
const std::string& nameOf(const Site& s) { return text::pick(s.nameAr, s.nameEn); }
Color fade(Color c, float a) { c.a = static_cast<unsigned char>(static_cast<float>(c.a) * std::clamp(a, 0.0f, 1.0f)); return c; }
Color health(float part) { return part > 0.6f ? theme::green : part > 0.3f ? theme::amber : theme::red; }
float dist(Vector2 a, Vector2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
void drop(Vector2 c, float r, Color fill) {  // map symbol of an oil well
    for (const auto& [k, col] : {std::pair<float, Color>{r + 1.6f, {0, 0, 0, 215}}, {r, fill}}) {
        DrawCircleV({c.x, c.y + r * 0.3f}, k, col);
        DrawTriangle({c.x, c.y - r * 0.9f - k}, {c.x - k * 0.92f, c.y}, {c.x + k * 0.92f, c.y}, col);
    }
}
// Fighting figures in one line
std::string figures(const Weapon& w, float speed) {
    std::string s;
    if (w.armed()) s = pick("ضرر ", "Damage ") + text::fixed(w.damage, 0) + pick("  ·  مدى ", "  ·  Range ") + text::fixed(w.range) + pick("  ·  تلقيم ", "  ·  Reload ") + text::fixed(w.reload) + pick(" ث", " s");
    if (speed > 0) s += (s.empty() ? "" : "  ·  ") + pick("سرعة ", "Speed ") + text::fixed(speed);
    return s;
}
}  // namespace

Game::Game(const GameData& data, const Map& map, Renderer& renderer, Ui& ui, Input& in, Audio& audio, Storage& files, const Campaign& campaign)
    : data_(data), map_(map), render_(renderer), ui_(ui), in_(in), audio_(audio), files_(files), campaign_(campaign) { start(Difficulty::Normal, 1); }

void Game::start(Difficulty d, uint64_t seed) {
    offline();
    Setup setup;
    setup.seed = seed;
    setup.startSites = {homeCity_, "tabuk"};
    world_ = std::make_unique<World>(data_, map_, setup);
    ai_ = std::make_unique<AiPlayer>(static_cast<PlayerId>(1), d, seed * 2 + 2);
    difficulty_ = d;
    enter(false);
    say(pick("ابنِ محطة طاقة ثم ثكنة، وسيطر على المدن لزيادة الدخل", "Build a power station, then barracks. Take cities to raise income"), theme::gold);
    say(pick("النفط أكبر مصدر للمال: ابنِ مصفاة، وتخرج منها آلة تسحب النفط وحدها", "Oil pays best: build a refinery, and a machine comes out that draws oil by itself"), kOil);
    say(pick("الهدف: دمّر مقر قيادة القوة القرمزية قرب تبوك", "Objective: destroy the Crimson Force headquarters near Tabuk"), theme::text);
}

void Game::enter(bool restored) {
    pilot_.reset();
    owners_.clear();
    for (const SiteState& s : world_->siteStates()) owners_.push_back(s.owner);
    render_.reset(*world_);
    selected_.clear();
    for (auto& g : groups_) g.clear();
    messages_.clear();
    pulses_.clear();
    placing_.reset();
    draft_.reset();
    inspected_ = hovered_ = 0;
    city_ = -1;
    plates_.clear();
    cityNews_.clear();
    landX_ = -1;
    fallen_ = {{}, kNeutral};
    attackMove_ = landing_ = rallying_ = boxing_ = dragging_ = panning_ = paused_ = reveal_ = sellArmed_ = country_ = soldOil_ = levels_ = specialist_ = false;
    speed_ = 1;
    clock_ = 0;
    lastAlarm_ = -100;
    alarmed_.clear();
    reports_.clear();
    shunned_.clear();
    covered_.clear();
    shot_.reset();
    lastShot_ = lastSmall_ = -100;
    wait_ = 60;
    lastDeed_ = time_ - 1;
    glanced_ = false;
    rig_ = {};
    want_ = rig_.distance = 34;
    glide_.reset();
    goalsOpen_ = true;
    goalsUntil_ = 14;
    field_ = carrying_ = false;
    card_.clear();
    tab_ = 0;
    model_ = 0;
    facilities_ = inspecting_ = arsenal_ = false; spin_ = true; previewYaw_ = 0; firstRow_ = 0; batch_ = choiceLevel_ = 1; choice_ = UnitType::Rifle;
    newBest_ = false;
    lookAt(home() + Vec2{0, 2});
    render_.onTick(*world_, me_, false);
    saved_ = world_->seconds();
    fighting_ = 0;
    chatter_ = 0;
    lastSale_ = lastStray_ = lastLanding_ = -100;
    raided_ = fleetSeen_ = false;
    sold_ = world_->player(me_).stats.oilSold;
    soldOil_ = restored && sold_ > 0;
}

// ---------------------------------------------------------------- saving

// What the interface adds to a saved battle. Reads instead when given a source; empty means it was unusable.
std::string Game::clientState(const std::string* from) {
    Archive a = from ? Archive(*from) : Archive();
    CameraRig rig = country_ ? tactical_ : rig_;
    auto groups = groups_;
    auto known = render_.remembered();
    Difficulty d = difficulty_;
    a(d);
    a.require(d <= Difficulty::Expert);
    for (float* f : {&rig.target.x, &rig.target.y, &rig.target.z, &rig.distance, &rig.yaw, &rig.tilt}) a(*f);
    a.require(rig.distance >= kNearest * 0.9f && rig.distance <= kFurthest * 1.1f && std::fabs(rig.tilt) < 2 && std::fabs(rig.yaw) < 1000);
    for (auto& g : groups) a(g);
    a.table(known, [&](Renderer::Remembered& m) {
        a(m.type); a(m.owner); a(m.pos); a(m.progress);
        a.require(m.type < BuildingType::Count && m.owner < world_->playerCount() && map_.inside(m.pos));
    });
    if (!from || !a.finished())  // files from before the levels end here
        for (auto& [id, m] : known) { a(m.level); a.require(m.level >= 1 && m.level <= kLevels); }
    if (!from) return a.bytes();
    if (!a.finished()) return "";
    difficulty_ = d;
    rig_ = rig;
    want_ = rig.distance;
    groups_ = std::move(groups);
    render_.remember(std::move(known));
    return "ok";
}

void Game::save(bool automatic) {
    if (world_->over() || line_) return;
    const bool ok = files_.save(saveBattle(*world_, *ai_, clientState(nullptr)), automatic);
    saved_ = world_->seconds();
    if (!ok) say(pick("تعذر حفظ المعركة: تحقق من مساحة القرص وصلاحية الكتابة", "The battle could not be saved: check disk space and write access"), theme::red);
    else if (!automatic) say(pick("حُفظت المعركة", "Battle saved"), theme::green);
}

void Game::leave() {
    if (line_ || world_->over() || in_.scripted()) return;  // a match online goes on without this player
    save(true);
    paused_ = true;
}

bool Game::resume(const std::string& saved) {
    Setup setup;
    setup.startSites = {"riyadh", "tabuk"};
    std::string id;
    if (!savedBattle(saved, id, setup.level)) return false;
    setup.mission = campaign_.find(id);
    if (!id.empty() && !setup.mission) return false;  // from a campaign that is no longer there
    auto world = std::make_unique<World>(data_, map_, setup);
    auto ai = std::make_unique<AiPlayer>(static_cast<PlayerId>(1), Difficulty::Normal, 1);
    std::string client;
    if (!loadBattle(saved, *world, *ai, client)) return false;
    offline();
    world_ = std::move(world);
    ai_ = std::move(ai);
    enter(true);
    clientState(&client);  // a camera that cannot be restored is no reason to refuse the battle
    render_.onTick(*world_, me_, false);
    say(pick("تابعت المعركة المحفوظة", "The saved battle continues"), theme::green);
    return true;
}

void Game::loadNewest() {
    if (!files_.exists()) say(pick("لا توجد معركة محفوظة", "There is no saved battle"), theme::red);
    else if (!resume(files_.load())) say(pick("الملف المحفوظ تالف ولا يمكن فتحه", "The saved file is damaged and cannot be opened"), theme::red);
}

// Two buttons side by side: the graphics level, and shadows. True when one of them was pressed.
bool Game::pictureRow(Rectangle r) {
    const bool shadows = render_.shadows, level = render_.wanted;
    const float half = render_.canBeRich() ? r.width / 2 - 4 : r.width;
    if (render_.canBeRich() && ui_.button("graphics", level ? pick("الجرافيك: محسّن", "Graphics: high") : pick("الجرافيك: خفيف", "Graphics: light"), {ui_.rtl ? r.x + half + 8 : r.x, r.y, half, r.height}, 17)) render_.wanted = !level;
    if (ui_.button("shadows", shadows ? pick("الظلال: تعمل", "Shadows: on") : pick("الظلال: متوقفة", "Shadows: off"), {ui_.rtl || !render_.canBeRich() ? r.x : r.x + half + 8, r.y, half, r.height}, 17)) render_.shadows = !shadows;
    return shadows != render_.shadows || level != render_.wanted;
}

void Game::keepSettings() const { files_.keep({text::lang == text::Lang::Ar, render_.shadows, audio_.effects, audio_.music, render_.wanted, audio_.alerts, cinema, reportsMode, alertInterval}); }

// ---------------------------------------------------------------- sound

// Only what the player's side can see is heard, so the sound never gives away what the fog hides.
void Game::hear(const Event& e) {
    using synth::Cue;
    const bool mine = e.owner == me_, seen = reveal_ || world_->vision(me_, e.pos) == 2;
    switch (e.type) {
    case EventType::Shot: {
        if (!seen) break;
        constexpr Cue k[] = {Cue::Rifle, Cue::Autocannon, Cue::Cannon, Cue::Launch, Cue::Howitzer, Cue::Launch, Cue::Whistle, Cue::Torpedo, Cue::Launch};
        static_assert(std::size(k) == static_cast<size_t>(Warhead::Count));
        const Unit* shooter = world_->unit(e.id);
        audio_.at(e.warhead == Warhead::Shell && shooter && data_[shooter->type].floats() ? Cue::Naval : k[static_cast<size_t>(e.warhead)], e.pos, e.warhead == Warhead::Bullet ? 0.5f : e.warhead == Warhead::Autocannon ? 0.65f : 1);
        fighting_ = std::min(1.0f, fighting_ + 0.02f + e.size * 0.001f);
        break;
    }
    case EventType::Impact:
        if (seen && e.high <= 1 && map_.terrain(map_.index(e.pos)) == Terrain::Sea && e.warhead != Warhead::Bullet && e.warhead != Warhead::Autocannon) audio_.at(Cue::Splash, e.pos, 0.8f);
        if (seen && e.warhead == Warhead::Torpedo) audio_.at(Cue::Bomb, e.pos, 0.9f);
        else if (seen) audio_.at(e.warhead == Warhead::Bullet || e.warhead == Warhead::Autocannon ? Cue::Ricochet : e.warhead == Warhead::Shell ? Cue::Blast : e.warhead == Warhead::Bomb ? Cue::Bomb : Cue::Hit, e.pos, e.warhead == Warhead::Bullet ? 0.4f : 0.9f);
        break;
    case EventType::UnitDied: if (seen || mine) audio_.at(data_.units[e.what].armor == Armor::Infantry ? Cue::Ricochet : e.high > 1 ? Cue::Hit : Cue::Blast, e.pos); break;  // an aircraft bursts again on the ground
    case EventType::BuildingDestroyed: if (seen || mine) audio_.at(Cue::Collapse, e.pos, 1.2f); break;
    case EventType::BuildingPlaced: if (mine) audio_.play(Cue::Place, 0.8f); break;
    case EventType::StageLost: if (mine) audio_.play(Cue::Deny, 0.65f); break;
    case EventType::Embarked: if (mine) audio_.play(Cue::Ready, 0.55f); break;
    case EventType::Upgraded: if (mine) audio_.play(Cue::Research, 0.9f); break;
    case EventType::BuildingDone: if (mine) audio_.play(Cue::Built); break;
    case EventType::UnitBuilt: if (mine) audio_.play(data_.units[e.what].floats() ? Cue::Horn : Cue::Ready); break;
    case EventType::Landed: if (seen || mine) audio_.at(Cue::Splash, e.to, 0.35f); break;
    case EventType::ResearchDone: if (mine) { render_.ceremony = 3.f; audio_.play(Cue::Research); } break;
    case EventType::SiteTaken: if (mine) audio_.play(Cue::City, 0.8f); else if (owners_[e.what] == me_) audio_.play(Cue::CityLost, 0.8f); break;
    case EventType::GoalDone: audio_.play(Cue::Goal); break;
    case EventType::GoalSet: case EventType::Message: audio_.play(Cue::Radio, 0.8f); break;
    case EventType::GoalFailed: audio_.play(Cue::CityLost, 0.8f); break;
    case EventType::Reinforced: audio_.play(Cue::Ready); break;
    case EventType::StageDone: {  // the next order is repeated by voice
        const Plan* p = mine ? world_->plan(static_cast<uint16_t>(e.id)) : nullptr;
        if (p && e.what + 1u < p->stages.size()) { const StageType next = p->stages[e.what + 1u].type; confirm(next == StageType::Attack ? Cue::Strike : next == StageType::Defend ? Cue::Guard : Cue::Go); }
        break;
    }
    case EventType::PlanDone: if (mine) { audio_.play(Cue::Goal, 0.8f); confirm(Cue::Mission); } break;
    case EventType::GameOver: audio_.play(world_->won(me_) ? Cue::Victory : Cue::Defeat); break;
    default: break;
    }
}

void Game::greet() {
    using synth::Cue;
    constexpr Cue houses[] = {Cue::Command, Cue::Hum, Cue::Barracks, Cue::Works, Cue::Works, Cue::Scope, Cue::Lab, Cue::Works, Cue::Guns, Cue::Oil, Cue::Oil, Cue::Airfield, Cue::Lock, Cue::Dock};
    static_assert(std::size(houses) == static_cast<size_t>(BuildingType::Count));
    std::map<Cue, int> kinds;
    int strong = 0, n = 0;
    for (EntityId id : selected_) {
        if (const Building* b = world_->building(id)) ++kinds[b->done() ? houses[static_cast<size_t>(b->type)] : Cue::Works];
        const Unit* u = world_->unit(id);
        if (!u) continue;
        const UnitDef& d = data_[u->type];
        ++n;
        strong += u->level > 1;
        ++kinds[d.cargo ? Cue::Rig : d.floats() ? Cue::Ship : d.hovers() ? Cue::Rotary : d.flies() ? Cue::Turbine : d.move == MoveClass::Foot ? Cue::Foot : u->type == UnitType::Artillery ? Cue::Guns : u->type == UnitType::AntiAir ? Cue::Lock : Cue::Armour];
    }
    if (kinds.empty()) return;
    const Cue most = std::max_element(kinds.begin(), kinds.end(), [](const auto& a, const auto& b) { return a.second < b.second; })->first;
    fatigue_ = time_ - greeted_ < 2.5 ? std::min(fatigue_ + 1, 5) : 0;
    greeted_ = time_;
    const float volume = 0.85f * std::pow(0.82f, static_cast<float>(fatigue_));
    audio_.play(synth::Cue::Select, 0.35f);
    audio_.play(most, volume, 0.5f, 0.97f + 0.02f * static_cast<float>(fatigue_ % 4));
    if (strong * 2 > n) audio_.play(Cue::Elite, volume * 0.8f);  // most of them are better than the first level
}

void Game::confirm(synth::Cue order) {
    if (time_ - spoken_ < 1.1) { audio_.play(synth::Cue::Order, 0.55f); return; }
    spoken_ = time_;
    float heavy = 0, n = 0;
    for (EntityId id : selected_) if (const Unit* u = world_->unit(id)) { heavy += data_[u->type].armor == Armor::Heavy ? 1.0f : data_[u->type].flies() ? -1.0f : 0.0f; ++n; }
    audio_.play(order, 0.85f, 0.5f, 1 - 0.07f * heavy / std::max(1.0f, n));  // crews of tanks speak lower than pilots
}

synth::Cue Game::answer(const Command& c) const {
    switch (c.type) {
    case CommandType::Move: return synth::Cue::Go;
    case CommandType::Attack: case CommandType::AttackMove: return synth::Cue::Strike;
    case CommandType::Stop: return synth::Cue::Guard;
    case CommandType::SetRally: return c.what ? synth::Cue::Order : synth::Cue::Rally;
    case CommandType::Retreat: return synth::Cue::Radio;
    case CommandType::Board: case CommandType::Land: return synth::Cue::Go;
    case CommandType::PausePlan: return c.what ? synth::Cue::Guard : synth::Cue::Mission;
    case CommandType::SetPlan: return synth::Cue::Mission;
    default: return synth::Cue::Order;
    }
}

Audio::Scene Game::scene() const {
    Audio::Scene s;
    const CameraRig& rig = eye();
    s.at = {rig.target.x, rig.target.z};
    s.yaw = rig.yaw;
    s.distance = rig.distance;
    int danger = 0;
    for (const Report& r : reports_) if (r.what == News::Attack && world_->seconds() - r.last < 6) danger = std::max(danger, r.severity);
    s.battle = presentation::music(fighting_, draft_.has_value() || std::any_of(world_->plans().begin(), world_->plans().end(), [&](const Plan& plan) { return plan.owner == me_ && !plan.paused; }), danger, world_->over());
    s.playing = true;
    s.paused = halted();
    if (rig.distance > 150 || halted()) return s;
    const float reach = 5 + rig.distance * 0.35f;
    const auto close = [&](Vec2 p) { const float d = distance(p, s.at) / reach; return 1 / (1 + d * d * d * d); };
    for (const Unit& u : world_->units()) {
        const UnitDef& d = data_[u.type];
        if (!u.alive || d.move == MoveClass::Foot || (!reveal_ && !world_->sees(me_, u))) continue;
        if (d.floats()) s.ships += (0.1f + 0.3f * u.speed / d.speed) * close(u.pos) * (d.dives() ? 0.3f : 1);
        else if (!d.flies()) { if (u.moving) { s.engines += 0.3f * close(u.pos); if (d.move == MoveClass::Tracked) s.tracks += 0.35f * close(u.pos); } else if (world_->pumping(u)) s.pump += 0.8f * close(u.pos); }
        else if (u.flight != Flight::Parked) (d.hovers() ? s.rotor : s.jets) += (d.hovers() ? 0.6f : u.flight == Flight::TakeOff ? 1.0f : u.aloft() ? 0.65f : 0.2f) * close(s.at + (u.pos - s.at) * 0.7f);
    }
    for (const Building& b : world_->buildings()) {
        if (!b.alive || !b.done() || (!reveal_ && !world_->sees(me_, b))) continue;
        if (data_[b.type].pump) s.pump += 0.7f * close(b.pos);
        else if (b.type == BuildingType::Power || b.type == BuildingType::Refinery || b.type == BuildingType::Factory) s.plant += 0.5f * close(b.pos);
    }
    int wet = 0, all = 0;  // surf, by how much of the picture is sea
    for (float x = -1; x <= 1; x += 0.25f)
        for (float y = -1; y <= 1; y += 0.25f)
            if (const Vec2 p = s.at + Vec2{x, y} * (4 + rig.distance * 0.45f); map_.inside(p)) { ++all; wet += map_.terrain(map_.index(p)) == Terrain::Sea; }
    s.waves = all ? static_cast<float>(wet) / static_cast<float>(all) * 1.8f : 0;
    return s;
}

// ---------------------------------------------------------------- queries

const Building* Game::hq(PlayerId p) const {
    for (const Building& b : world_->buildings()) if (b.alive && b.owner == p && b.type == BuildingType::Hq) return &b;
    return nullptr;
}
int Game::unitCount(PlayerId p) const { int n = 0; for (const Unit& u : world_->units()) n += u.alive && u.owner == p; return n; }
int Game::siteCount(PlayerId p) const { int n = 0; for (const SiteState& s : world_->siteStates()) n += s.owner == p; return n; }

std::vector<EntityId> Game::selectedUnits() const {
    std::vector<EntityId> v;
    for (EntityId id : selected_) if (const Unit* u = world_->unit(id); u && u->owner == me_) v.push_back(id);
    return v;
}
const Building* Game::selectedBuilding() const {
    if (selected_.size() != 1) return nullptr;
    const Building* b = world_->building(*selected_.begin());
    return b && b->owner == me_ ? b : nullptr;
}

std::vector<const Building*> Game::selectedBuildings() const {
    std::vector<const Building*> v;
    for (EntityId id : selected_) if (const Building* b = world_->building(id); b && b->owner == me_) v.push_back(b);
    return v;
}
void Game::pickProducers() {
    selected_.clear();
    inspected_ = 0;
    for (const Building& b : world_->buildings()) if (b.alive && b.owner == me_ && b.done() && World::gathers(data_[b.type], b.type)) selected_.insert(b.id);
    greet();
}

std::vector<EntityId> Game::tankers() const {
    std::vector<EntityId> v = selectedUnits();
    std::erase_if(v, [&](EntityId id) { return !data_[world_->unit(id)->type].cargo; });
    return v;
}
std::vector<EntityId> Game::machines() const {
    std::vector<EntityId> v = selectedUnits();
    std::erase_if(v, [&](EntityId id) { return !data_[world_->unit(id)->type].pump; });
    return v;
}
bool Game::worked(size_t well) const {
    return std::any_of(world_->units().begin(), world_->units().end(), [&](const Unit& u) { return u.alive && u.owner == me_ && u.well == static_cast<int>(well) && u.order.type == OrderType::Haul; });
}
std::vector<EntityId> Game::aircraft() const {
    std::vector<EntityId> v = selectedUnits();
    std::erase_if(v, [&](EntityId id) { return !data_[world_->unit(id)->type].flies(); });
    return v;
}
std::vector<EntityId> Game::ships(bool loaded) const {
    std::vector<EntityId> v = selectedUnits();
    std::erase_if(v, [&](EntityId id) { const Unit* u = world_->unit(id); return loaded ? u->riders.empty() : !data_[u->type].floats(); });
    return v;
}
std::string Game::activity(const Unit& u) const {
    if (const Plan* p = u.owner == me_ ? world_->plan(u.plan) : nullptr) {
        const std::string words[] = {"", pick("تتحرك", "moving"), pick("تنتظر بقية المجموعة", "waiting for the others"), pick("تشتبك", "fighting"), pick("في موقعها", "in place")};
        const std::string what = u.flight == Flight::Parked ? (world_->ready(u) ? pick("جاهزة في القاعدة", "ready at the base") : pick("تتزود بالوقود والذخيرة", "refuelling and rearming")) : u.order.type == OrderType::Retreat ? pick("تعود إلى القاعدة", "returning to base") : words[static_cast<size_t>(u.duty)];
        return planLine(*p) + "  ·  " + what;
    }
    const size_t o = static_cast<size_t>(u.order.type);
    if (u.order.type == OrderType::Haul) {
        const Building* stop = world_->building(u.stop);
        if (stop && stop->type == BuildingType::Refinery) return u.moving ? pick("ينقل النفط إلى المصفاة", "Taking the oil to the refinery") : pick("يبيع النفط في المصفاة", "Selling oil at the refinery");
        if (!data_[u.type].pump) return stop ? pick("ينقل النفط من المحطات", "Hauling oil from the stations") : pick("ينتظر محطة سحب على بئر", "Waits for a pumping station");
        if (u.cargo >= world_->def(u).cargo) return pick("الخزان ممتلئ: ابنِ مصفاة", "The tank is full: build a refinery");
        if (u.well < 0) return pick("لا توجد بئر حرة آمنة", "No free and safe well");
        return (world_->pumping(u) ? pick("تسحب النفط: ", "Pumping: ") : pick("تتجه إلى ", "On its way to ")) + text::field(map_.fields[static_cast<size_t>(map_.wells[static_cast<size_t>(u.well)].field)]);
    }
    if (u.flight == Flight::None) {
        const char* ar[] = {"في الانتظار", "يتحرك", "هجوم متقدم", "يهاجم الهدف", "ينسحب", "", "يتجه إلى سفينة الإنزال", "تنزل القوات على الساحل"};
        const char* en[] = {"Idle", "Moving", "Attack-moving", "Attacking", "Retreating", "", "Going on board", "Landing the troops"};
        if (data_[u.type].floats() && u.order.type == OrderType::Idle && u.hp < world_->def(u).hp)
            for (const Building& b : world_->buildings())
                if (b.alive && b.owner == u.owner && b.done() && data_[b.type].coast && world_->distanceTo(b, u.pos) < 5) return pick("تُصلح في الميناء", "Under repair in the harbour");
        return u.target && u.order.type == OrderType::Idle ? pick("يشتبك", "Engaging") : pick(ar[o], en[o]);
    }
    switch (u.flight) {
    case Flight::Parked: return !world_->ready(u) ? pick("تتزود بالوقود والذخيرة", "Refuelling and rearming") : u.order.type == OrderType::Idle ? pick("في الموقف، جاهزة للإقلاع", "Parked, ready to take off") : pick("تستعد للإقلاع", "Preparing to take off");
    case Flight::TaxiOut: case Flight::TakeOff: return pick("تتجه إلى الإقلاع", "Taking off");
    case Flight::Landing: case Flight::Rollout: case Flight::TaxiIn: return pick("تهبط في القاعدة", "Landing at the base");
    default: break;
    }
    const char* ar[] = {"تحرس المنطقة", "تحلّق إلى الوجهة", "هجوم متقدم", "تهاجم الهدف", "تعود إلى القاعدة", "", "", ""};
    const char* en[] = {"Guarding the area", "Flying to its destination", "Attack-moving", "Attacking", "Returning to base", "", "", ""};
    return u.target && u.order.type == OrderType::Idle ? pick("تشتبك", "Engaging") : pick(ar[o], en[o]);
}
PlayerId Game::wellOwner(const Well& w) const {
    for (const Building& b : world_->buildings())
        if (b.alive && b.cx == w.cx && b.cy == w.cy && (reveal_ || world_->sees(me_, b) || render_.remembered().count(b.id))) return b.owner;
    return kNeutral;
}
Game::WellState Game::wellState(const Well& w) const { const PlayerId p = wellOwner(w); return p == kNeutral ? WellState::Free : p == me_ ? WellState::Mine : WellState::Theirs; }

Vector2 Game::screen(Vec2 p, float lift) const { return GetWorldToScreen({p.x, render_.ground(p) + lift, p.y}, camera_); }
Vector2 Game::screen(const Unit& u, float lift) const {
    const Vec2 p = render_.unitPos(u, alpha_);
    return GetWorldToScreen({p.x, (data_[u.type].flies() ? render_.unitHeight(u, alpha_) : render_.ground(p)) + lift, p.y}, camera_);
}

bool Game::groundAt(Vector2 m, Vec2& out) const {
    const Ray ray = GetScreenToWorldRay(m, camera_);
    float before = 0;
    const float step = std::max(0.15f, rig_.distance * 0.01f);
    for (float t = 0; t < rig_.distance * 7; t += step) {
        const Vector3 p = Vector3Add(ray.position, Vector3Scale(ray.direction, t));
        const Vec2 at{p.x, p.z};
        if (p.y > (map_.inside(at) ? render_.ground(at) : 0)) { before = t; continue; }
        float lo = before, hi = t;
        for (int i = 0; i < 12; ++i) {
            const float mid = (lo + hi) / 2;
            const Vector3 q = Vector3Add(ray.position, Vector3Scale(ray.direction, mid));
            (q.y > (map_.inside(Vec2{q.x, q.z}) ? render_.ground({q.x, q.z}) : 0) ? lo : hi) = mid;
        }
        const Vector3 q = Vector3Add(ray.position, Vector3Scale(ray.direction, hi));
        out = {q.x, q.z};
        return map_.inside(out);
    }
    return false;
}

// Comrades are found only by a click that asks for anyone: they are neither ours to command nor a target.
EntityId Game::entityAt(Vector2 m, bool own, bool enemy) const {
    const auto skip = [&](PlayerId p) { return p == me_ ? !own : !enemy || (!own && world_->allied(p, me_)); };
    EntityId best = 0;
    float bestD = 1e9f;
    for (const Unit& u : world_->units()) {
        if (!u.alive || skip(u.owner) || (!reveal_ && !world_->sees(me_, u))) continue;
        const Vec2 p = render_.unitPos(u, alpha_);
        const Vector2 s = screen(u, 0.18f), edge = {s.x + dist(screen(p, 0.18f), screen(p + Vec2{0.55f, 0}, 0.18f)), s.y};
        const float reach = std::max((in_.touch ? 21 : 13) * ui_.scale(), dist(s, edge) * 1.15f), d = dist(s, m) / reach;
        if (d < 1 && d < bestD) { bestD = d; best = u.id; }
    }
    if (best) return best;
    Vec2 g;
    if (!groundAt(m, g)) return 0;
    for (const Building& b : world_->buildings()) {
        if (!b.alive || skip(b.owner) || (!reveal_ && !world_->sees(me_, b))) continue;
        const float slack = rig_.distance > kTactical ? rig_.distance * 0.02f : 0.1f;
        if (world_->distanceTo(b, g) < slack) return b.id;
    }
    return 0;
}

void Game::say(const std::string& s, Color c) {
    if (in_.scripted()) std::printf("  [%s] %s\n", text::clock(world_->seconds()).c_str(), s.c_str());
    if (c.r == theme::red.r && c.g == theme::red.g && messages_.size() < 1000 && (messages_.empty() || messages_.back().text != s || messages_.back().age > 0.4f)) audio_.play(synth::Cue::Deny, 0.8f);
    if (!messages_.empty() && messages_.back().text == s && messages_.back().age < 2) return;
    messages_.push_back({s, c, 0});
    if (messages_.size() > 7) messages_.erase(messages_.begin());
}
void Game::fail(Result r) { if (r != Result::Ok) say(text::result(r), theme::red); }

// ---------------------------------------------------------------- simulation

void Game::tick() {
    if (!advance()) return;
    render_.onTick(*world_, me_, reveal_);
    for (const Event& e : world_->events()) {
        const bool mine = e.owner == me_, foe = world_->foe(me_, e.owner);
        hear(e);
        watchNews(e);
        if (mission()) missionNews(e);
        switch (e.type) {
        case EventType::UnderAttack:
            if (!mine) break;
            if (world_->seconds() - lastAlarm_ > 14 || distance(e.pos, alarm_) > 25) {  // not again and again while two places are under attack
                Vec2 centre = e.pos;
                const Site* near = nullptr;
                for (const Site& s : map_.sites) if (!near || distance(s.pos, centre) < distance(near->pos, centre)) near = &s;
                const Unit* hit = world_->unit(e.id);
                const bool base = isBuildingId(e.id), rig = hit && data_[hit->type].pump, told = alarmed_.count(near) && !presentation::repeatAlarm(world_->seconds() - alarmed_[near], alertInterval);
                if (told) { alarm_ = e.pos; lastAlarm_ = world_->seconds(); break; }
                alarmed_[near] = world_->seconds();
                audio_.play(base ? synth::Cue::Siren : synth::Cue::Alarm, base ? 0.9f : 0.6f);
                say((base ? pick("قاعدتك تتعرض للهجوم قرب ", "Your base is under attack near ") : rig ? pick("آلة سحب النفط تتعرض للهجوم قرب ", "An oil extractor is under attack near ") : pick("قواتك تشتبك قرب ", "Your units are engaged near ")) + nameOf(*near), base ? theme::red : theme::amber);
            }
            alarm_ = e.pos;
            lastAlarm_ = world_->seconds();
            break;
        case EventType::BuildingDone: if (mine) say(pick("اكتمل البناء: ", "Construction complete: ") + nameOf(data_.buildings[e.what]), theme::green); break;
        case EventType::StageDone: if (mine) { const Plan* p = world_->plan(static_cast<uint16_t>(e.id)); if (p && e.what + 1u < p->stages.size()) say(pick("الخطة: اكتملت المرحلة ", "Plan: stage ") + std::to_string(e.what + 1) + pick(" من ", " of ") + std::to_string(p->stages.size()) + pick("", " is done"), theme::green); } break;
        case EventType::StageLost: if (mine) say(pick("الخطة: تعذر الوصول إلى الهدف في الوقت المتاح، وستتابع المجموعة", "Plan: stage incomplete, continuing"), theme::amber); break;
        case EventType::PlanDone: if (mine) say(pick("اكتملت الخطة", "The plan is complete"), theme::gold); break;
        case EventType::ResearchDone: if (mine) say(pick("وصلت إلى المستوى ", "You have reached level ") + std::to_string(e.what) + pick(". تم تطوير جميع مبانيك", ". All buildings upgraded"), theme::blue); break;
        case EventType::Upgraded: if (mine) say(pick("اكتمل التطوير: ", "Upgrade complete: ") + nameOf(data_.buildings[e.what]) + "، " + text::level(static_cast<int>(e.size)), theme::green); break;
        case EventType::UnitDied:
            if (data_.units[e.what].floats()) {
                if (mine) say(pick("غرقت لك: ", "Ship lost: ") + nameOf(data_.units[e.what]), theme::red);
                else if (foe && (reveal_ || world_->vision(me_, e.pos) == 2)) say(pick("أغرقت للعدو: ", "Enemy ship sunk: ") + nameOf(data_.units[e.what]), theme::green);
            }
            if (!data_.units[e.what].flies()) break;
            if (mine) say(pick("خسرت طائرة: ", "Aircraft lost: ") + nameOf(data_.units[e.what]), theme::red);
            else if (foe && (reveal_ || world_->vision(me_, e.pos) == 2)) say(pick("أسقطت للعدو: ", "Enemy aircraft destroyed: ") + nameOf(data_.units[e.what]), theme::green);
            break;
        case EventType::Landed: {
            if (world_->seconds() - lastLanding_ < 12 || (!mine && !foe) || (!mine && !reveal_ && world_->vision(me_, e.pos) != 2)) break;
            lastLanding_ = world_->seconds();
            const Site* near = nullptr;
            for (const Site& s : map_.sites) if (!near || distance(s.pos, e.pos) < distance(near->pos, e.pos)) near = &s;
            say((mine ? pick("نزلت قواتك على الساحل قرب ", "Your troops are ashore near ") : pick("إنزال معادٍ على الساحل قرب ", "Enemy landing near ")) + nameOf(*near), mine ? theme::green : theme::red);
            break;
        }
        case EventType::SiteTaken: {
            const std::string city = nameOf(map_.sites[e.what]);
            if (mine) say(pick("سيطرت على ", "You control ") + city + "  +" + text::money(world_->siteIncome(e.what)), theme::green);
            else if (owners_[e.what] == me_) say(pick("خسرت ", "You lost ") + city + (line_ ? "  ·  " + who(e.owner) : ""), theme::red);
            else if (line_ && !foe) say(who(e.owner) + pick(" سيطر على ", " controls ") + city, theme::blue);
            else if (line_ && owners_[e.what] != kNeutral && world_->allied(owners_[e.what], me_)) say(who(e.owner) + pick(" انتزع ", " took ") + city, theme::amber);
            else if (!line_ && siteCount(1) == 2) say(pick("العدو يتوسع: سيطر على ", "The enemy is expanding: it took ") + city, theme::amber);
            owners_[e.what] = e.owner;
            break;
        }
        case EventType::BuildingDestroyed:
            if (static_cast<BuildingType>(e.what) == BuildingType::Hq) { fallen_ = {e.pos, e.owner}; fallenAt_ = world_->seconds(); }
            if (mine) say(pick("دُمّر مبنى: ", "Building lost: ") + nameOf(data_.buildings[e.what]), theme::red);
            else if (foe && world_->vision(me_, e.pos) == 2) say(pick("دمّرت للعدو: ", "Enemy building destroyed: ") + nameOf(data_.buildings[e.what]), theme::green);
            break;
        case EventType::PlayerDefeated:
            if (!line_) break;
            if (mine) { placing_.reset(); selected_.clear(); say(pick("سقط مقر قيادتك", "Your headquarters has fallen"), theme::red); }
            else say(pick("سقط مقر ", "Headquarters fallen: ") + who(e.owner), foe ? theme::green : theme::red);
            break;
        case EventType::GameOver:
            reveal_ = true;
            placing_.reset();
            city_ = -1;
            if (fallen_.second != kNeutral && world_->seconds() - fallenAt_ < 3) finale(fallen_.first, fallen_.second);
            break;
        default: break;
        }
    }
    if (world_->now() % 20 == 0) { watchSky(); watchField(); watchCities(); }
    if (!soldOil_ && world_->player(me_).stats.oilSold > 0) {
        soldOil_ = true;
        say(pick("وصلت أول شحنة نفط إلى المصفاة: النفط يدخل مالًا الآن", "The first oil has reached the refinery and earns credits now"), kOil);
    }
    if (const Money sold = world_->player(me_).stats.oilSold; sold > sold_) {  // a tanker is emptying at the refinery
        if (world_->seconds() - lastSale_ > 6)
            for (const Unit& u : world_->units())
                if (u.alive && u.owner == me_ && u.order.type == OrderType::Haul && isBuildingId(u.stop) && world_->building(u.stop) && world_->building(u.stop)->type == BuildingType::Refinery && !u.moving) { audio_.at(synth::Cue::Cash, u.pos); break; }
        lastSale_ = world_->seconds();
        sold_ = sold;
    }
    fighting_ = std::max(0.0f, fighting_ - 0.12f * kDt);
    if (fighting_ < 0.25f) chatter_ = std::max(chatter_, world_->seconds() + 3);
    else if (world_->seconds() > chatter_ && time_ - spoken_ > 2) {  // voices on the radio while it is being fought, now and then
        chatter_ = world_->seconds() + 9 + static_cast<float>(world_->now() % 97) * 0.1f;
        audio_.play(synth::Cue::Chatter, 0.45f, 0.35f + 0.3f * static_cast<float>(world_->now() % 7) / 6);
    }
    std::erase_if(selected_, [&](EntityId id) { return !world_->unit(id) && !world_->building(id); });
}

// Warns about the first raid, and about aircraft that will fall because no air base can take them.
void Game::watchSky() {
    bool stray = false, enemy = false;
    for (const Unit& u : world_->units()) {
        if (!fleetSeen_ && u.alive && world_->foe(me_, u.owner) && data_[u.type].floats() && data_[u.type].weapon.armed() && world_->sees(me_, u)) {
            fleetSeen_ = true;
            audio_.play(synth::Cue::Contact, 0.9f);
            say(pick("رُصدت سفن معادية قبالة الساحل", "Enemy warships sighted off the coast"), theme::amber);
        }
        if (!u.alive || !u.aloft()) continue;
        stray |= u.owner == me_ && !u.base;
        enemy |= world_->foe(me_, u.owner) && world_->sees(me_, u);
    }
    if (enemy && !raided_) {
        raided_ = true;
        audio_.play(synth::Cue::Contact, 0.9f);
        if (!world_->has(me_, BuildingType::Sam)) say(pick("طائرات معادية في السماء: تحتاج إلى دفاع جوي أو مقاتلات", "Enemy aircraft overhead: you need air defence or fighters"), theme::amber);
    }
    if (stray && world_->seconds() - lastStray_ > 25) {
        lastStray_ = world_->seconds();
        say(pick("طائراتك بلا قاعدة جوية وستسقط عند نفاد الوقود", "Your aircraft have no air base and will fall when the fuel runs out"), theme::red);
    }
}

void Game::simulate(float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * kTicksPerSecond) && !world_->over(); ++i) { render_.settle(); tick(); }
}

Command Game::to(CommandType t) const { Command c; c.type = t; c.units = selectedUnits(); return c; }
void Game::send(const Command& c) {
    const Result r = world_->execute(me_, c);
    if (r == Result::Ok && (!c.units.empty() || c.type == CommandType::PausePlan)) confirm(answer(c));
    fail(r);
}

void Game::build(BuildingType t) {
    const BuildingDef& d = data_.at(t, world_->player(me_).tech);
    if (d.hasRequirement && !world_->has(me_, d.requirement)) { say(pick("يتطلب أولًا: ", "First you need: ") + nameOf(data_[d.requirement]), theme::red); return; }
    if (world_->player(me_).ledger.balance() < d.cost) { fail(Result::NoFunds); return; }
    placing_ = t;
    city_ = -1;
    draft_.reset();
    attackMove_ = false;
    if (in_.touch) suggest();
}

void Game::train(UnitType t) {
    Result why = Result::NeedsBuilding;
    const Building* best = producer(t, &why);
    if (best && why != Result::Ok) best = nullptr;
    if (!best) {
        if (why == Result::NeedsBuilding) say(pick("يتطلب أولًا: ", "First you need: ") + nameOf(data_[data_[t].producer]), theme::red);
        else fail(why);
        return;
    }
    Command c;
    c.type = CommandType::Produce;
    c.cx = modelFor(t);
    c.target = best->id;
    c.what = static_cast<uint8_t>(t);
    send(c);
}

void Game::untrain(UnitType t) {
    const Building* best = nullptr;
    for (const Building& b : world_->buildings()) {
        if (!b.alive || b.owner != me_) continue;
        if (std::any_of(b.queue.begin(), b.queue.end(), [&](const QueueItem& q) { return q.type == t && (!model_ || q.level == modelFor(t)); }) && (!best || b.queue.size() > best->queue.size())) best = &b;
    }
    if (!best) return;
    Command c;
    c.type = CommandType::CancelProduction;
    c.target = best->id;
    c.what = static_cast<uint8_t>(t);
    c.cx = modelFor(t);
    send(c);
}

// ---------------------------------------------------------------- input

Rectangle Game::panelBox() const {
    const float left = in_.touch ? kColumn : 0;
    const float high = in_.touch ? 120 : 142;
    return {(left + ui_.w() - side()) / 2 - 330, ui_.h() - high - 8, 660, high};
}

bool Game::overInterface() const {
    if (paused_ || world_->over()) return true;
    if (in_.touch && std::any_of(touchBoxes_.begin(), touchBoxes_.end(), [&](const Rectangle& r) { return ui_.over(r); })) return true;
    const float w = ui_.w();
    if (levels_ && ui_.over(levelsBox())) return true;
    if (glide_ || shot_ || (!reports_.empty() && ui_.over(reportBox_)) || (mission() && ui_.over(goalsBox_)) || (line_ && ui_.over(playersBox_))) return true;
    if (ui_.over({w - side(), 0, side(), ui_.h()}) || ui_.over({0, 0, w - side(), kTop})) return true;
    if (draft_) return ui_.over(planBox());
    const bool info = !selected_.empty() || city_ >= 0 || world_->unit(inspected_) || world_->building(inspected_);
    return info && !(in_.touch && placing_) && ui_.over(panelBox());
}

void Game::moveCamera(float dt) {
    if (in_.touch) touchCamera();
    const float sw = static_cast<float>(GetScreenWidth()), sh = static_cast<float>(GetScreenHeight());
    Vector2 pan{0, 0};
    pan.x += in_.keyDown(KEY_RIGHT) - in_.keyDown(KEY_LEFT);
    pan.y += in_.keyDown(KEY_DOWN) - in_.keyDown(KEY_UP);
    if (!in_.scripted() && !in_.touch && IsWindowFocused() && !panning_ && !dragging_ && CheckCollisionPointRec(in_.mouse, {-2, -2, sw + 4, sh + 4})) {
        const float edge = 3;
        pan.x += (in_.mouse.x >= sw - edge) - (in_.mouse.x <= edge);
        pan.y += (in_.mouse.y >= sh - edge) - (in_.mouse.y <= edge);
    }
    const float turn = static_cast<float>(in_.keyDown(KEY_E)) - static_cast<float>(in_.keyDown(KEY_Q));
    rig_.yaw += turn * dt * 1.6f;
    rig_.tilt = std::clamp(rig_.tilt + static_cast<float>(in_.keyDown(KEY_PAGE_UP) - in_.keyDown(KEY_PAGE_DOWN)) * dt * 0.8f, -0.3f, 0.6f);
    if (in_.keyPressed(KEY_HOME)) { rig_.yaw = 0; rig_.tilt = 0; }

    const auto shift = [&](float right, float down) {
        const float c = std::cos(rig_.yaw), s = std::sin(rig_.yaw);
        rig_.target.x += right * c + down * s;
        rig_.target.z += -right * s + down * c;
    };
    const float v = rig_.distance * 0.95f * dt;
    if (pan.x != 0 || pan.y != 0) shift(pan.x * v, pan.y * v);
    if (in_.pressed(Input::Middle) && !overInterface()) panning_ = true;
    if (!in_.down(Input::Middle)) panning_ = false;
    if (panning_) { const float k = rig_.distance * 0.73f / sh; shift(-in_.delta.x * k, -in_.delta.y * k / std::sin(rig_.pitch())); }

    if (in_.wheel != 0 && !overInterface()) {
        want_ = std::clamp(want_ * std::pow(0.84f, in_.wheel), kNearest, kFurthest);
        country_ = false;
    }
    if (std::fabs(want_ - rig_.distance) > 0.01f) {
        Vec2 anchor;
        const bool toCursor = !in_.touch && !country_ && !overInterface() && groundAt(in_.mouse, anchor);
        const float old = rig_.distance;
        rig_.distance += (want_ - rig_.distance) * std::min(1.0f, dt * 9);
        if (toCursor) {  // the spot under the cursor stays under the cursor
            const float k = 1 - rig_.distance / old;
            rig_.target.x += (anchor.x - rig_.target.x) * k;
            rig_.target.z += (anchor.y - rig_.target.z) * k;
        }
    }
    rig_.target.x = std::clamp(rig_.target.x, 0.0f, static_cast<float>(map_.w));
    rig_.target.z = std::clamp(rig_.target.z, 0.0f, static_cast<float>(map_.h));
    const float y = render_.ground({rig_.target.x, rig_.target.z});
    rig_.target.y += (y - rig_.target.y) * std::min(1.0f, dt * 6);
}

void Game::selectAt(Vector2 m, bool add, bool twice) {
    const EntityId id = entityAt(m, true, true);
    const Unit* u = world_->unit(id);
    const Building* b = world_->building(id);
    const PlayerId owner = u ? u->owner : b ? b->owner : kNeutral;
    inspected_ = 0;
    city_ = -1;
    sellArmed_ = false;
    if (owner != me_) {
        if (!add) selected_.clear();
        inspected_ = id;
        if (!id && !add) city_ = cityAt(m);
        return;
    }
    if (twice && u) {  // every unit of this kind on screen
        const Rectangle view{0, 0, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())};
        for (const Unit& o : world_->units())
            if (o.alive && o.owner == me_ && o.type == u->type && CheckCollisionPointRec(screen(o, 0), view)) selected_.insert(o.id);
        return;
    }
    if (twice && b) {  // likewise every building of this kind
        const Rectangle view{0, 0, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())};
        for (const Building& o : world_->buildings())
            if (o.alive && o.owner == me_ && o.type == b->type && CheckCollisionPointRec(screen(o.pos), view)) selected_.insert(o.id);
        greet();
        return;
    }
    if (!add || (b != nullptr) != !selectedBuildings().empty()) selected_.clear();  // units and buildings are never mixed
    if (add && selected_.count(id)) selected_.erase(id);
    else selected_.insert(id);
    greet();
}

void Game::selectBox(Rectangle r, bool add) {
    if (!add || !selectedBuildings().empty()) selected_.clear();
    inspected_ = 0;
    city_ = -1;
    for (const Unit& u : world_->units())
        if (u.alive && u.owner == me_ && CheckCollisionPointRec(screen(u, 0.15f), r)) selected_.insert(u.id);
    greet();
}

void Game::orderAt(Vec2 at, EntityId enemy, bool attackMove) {
    if (selectedUnits().empty()) {
        Command c;
        c.type = CommandType::SetRally;
        for (const Building* b : selectedBuildings()) if (World::gathers(data_[b->type], b->type)) c.units.push_back(b->id);
        c.pos = at;
        if (!c.units.empty()) carryOut(c, at, theme::blue);
        return;
    }
    Command c = to(enemy ? CommandType::Attack : attackMove ? CommandType::AttackMove : CommandType::Move);
    c.pos = at;
    c.target = enemy;
    const Result r = world_->execute(me_, c);
    fail(r);
    if (r == Result::Ok) { confirm(answer(c)); pulses_.push_back({at, enemy || attackMove ? theme::red : theme::green, 0}); }
}

bool Game::carryOut(const Command& c, Vec2 at, Color mark) {
    const Result r = world_->execute(me_, c);
    fail(r);
    if (r == Result::Ok) { confirm(answer(c)); pulses_.push_back({at, mark, 0}); }
    return r == Result::Ok;
}

// Where the building being placed would stand for this spot on the ground, and whether it may.
void Game::aim(Vec2 ground, bool onMap) {
    const BuildingDef& d = data_[*placing_];
    placeX_ = static_cast<int>(std::floor(ground.x - static_cast<float>(d.w - 1) / 2));
    placeY_ = static_cast<int>(std::floor(ground.y - static_cast<float>(d.h - 1) / 2));
    if (d.pump) {  // jumps to the nearest free well
        float best = std::max(3.0f, rig_.distance * 0.09f);
        for (const Well& w : map_.wells)
            if (const float gap = distance(w.pos(), ground); gap < best && wellState(w) == WellState::Free) { best = gap; placeX_ = w.cx; placeY_ = w.cy; }
    }
    if (d.coast && onMap && world_->canPlace(me_, *placing_, placeX_, placeY_) != Result::Ok) {  // slides along the shore to the nearest spot that will do
        const int reach = std::clamp(static_cast<int>(rig_.distance * 0.09f), 3, 5), x = placeX_, y = placeY_;
        int best = reach * reach + 1;
        for (int dy = -reach; dy <= reach; ++dy)
            for (int dx = -reach; dx <= reach; ++dx)
                if (dx * dx + dy * dy < best && world_->canPlace(me_, *placing_, x + dx, y + dy) == Result::Ok) { best = dx * dx + dy * dy; placeX_ = x + dx; placeY_ = y + dy; }
    }
    placeResult_ = onMap ? world_->canPlace(me_, *placing_, placeX_, placeY_) : Result::BadPlacement;
}

bool Game::place() {
    Command c;
    c.type = CommandType::Place;
    c.what = static_cast<uint8_t>(*placing_);
    c.cx = placeX_;
    c.cy = placeY_;
    const Result r = world_->execute(me_, c);
    fail(r);
    return r == Result::Ok;
}

// The order the selection takes from this place on the screen: attack, board, draw oil, land or go there.
void Game::act(Vector2 m) {
    Vec2 ground;
    const bool onMap = groundAt(m, ground);
    const Unit* boat = world_->unit(entityAt(m, true, false));
    std::vector<EntityId> troops = selectedUnits();
    std::erase_if(troops, [&](EntityId id) { return data_[world_->unit(id)->type].berth() == 0; });
    if (boat && data_[boat->type].hold && !troops.empty()) {
        Command c;
        c.type = CommandType::Board;
        c.units = troops;
        c.target = boat->id;
        carryOut(c, boat->pos, theme::blue);
        return;
    }
    const EntityId enemy = entityAt(m, false, true);
    const Building* stop = world_->building(entityAt(m, true, false));
    const std::vector<EntityId> rigs = machines();
    int well = -1;
    if (!enemy && onMap && !rigs.empty())
        for (size_t i = 0; i < map_.wells.size(); ++i) if (distance(map_.wells[i].pos(), ground) < (in_.touch ? std::max(1.5f, rig_.distance * 0.06f) : 1.5f) && wellState(map_.wells[i]) == WellState::Free) well = static_cast<int>(i);
    if (well >= 0) {  // the machines draw oil there; whoever else is selected goes along
        Command c;
        c.type = CommandType::Haul;
        c.units = rigs;
        c.pos = map_.wells[static_cast<size_t>(well)].pos();
        std::vector<EntityId> rest = selectedUnits();
        std::erase_if(rest, [&](EntityId id) { return std::count(rigs.begin(), rigs.end(), id) > 0; });
        if (carryOut(c, c.pos, kOil) && !rest.empty()) { Command m; m.type = CommandType::Move; m.units = rest; m.pos = c.pos + Vec2{0, 3}; world_->execute(me_, m); }
    } else if (stop && data_[stop->type].pump && !rigs.empty() && rigs.size() == selectedUnits().size()) {
        say(pick("على هذه البئر محطة سحب: أرسل الآلة إلى بئر حرة", "This well has a pumping station: send the machine to a free one"), theme::red);
    } else if (stop && stop->done() && (data_[stop->type].pump || stop->type == BuildingType::Refinery) && !tankers().empty()) {
        Command c;
        c.type = CommandType::Haul;
        c.units = tankers();
        c.target = stop->id;
        const Result r = world_->execute(me_, c);
        fail(r);
        if (r == Result::Ok) { confirm(answer(c)); pulses_.push_back({stop->pos, kOil, 0}); }
    } else if (stop && stop->done() && data_[stop->type].pads && !aircraft().empty()) {
        Command c;
        c.type = CommandType::Retreat;
        c.units = aircraft();
        const Result r = world_->execute(me_, c);
        fail(r);
        if (r == Result::Ok) { confirm(answer(c)); pulses_.push_back({stop->pos, theme::blue, 0}); }
    } else if (stop && stop->done() && data_[stop->type].coast && !ships().empty()) {
        Command c;
        c.type = CommandType::Retreat;
        c.units = ships();
        carryOut(c, stop->pos, theme::blue);
    } else if (!enemy && onMap && !ships(true).empty() && map_.terrain(map_.index(ground)) != Terrain::Sea) {
        Command c;  // a place on land: put the troops ashore there; the escort sails along
        c.type = CommandType::Land;
        c.units = ships(true);
        c.pos = ground;
        std::vector<EntityId> rest = selectedUnits();
        std::erase_if(rest, [&](EntityId id) { return std::count(c.units.begin(), c.units.end(), id) > 0; });
        if (carryOut(c, ground, theme::blue) && !rest.empty()) { Command m; m.type = CommandType::Move; m.units = rest; m.pos = ground; world_->execute(me_, m); }
    } else if (enemy) {
        const Unit* u = world_->unit(enemy);
        orderAt(u ? u->pos : world_->building(enemy)->pos, enemy, false);
    } else if (onMap) orderAt(ground, 0, false);
}

void Game::battlefieldInput() {
    if (in_.touch) { touchField(); return; }
    const bool ui = overInterface();
    hovered_ = ui ? 0 : entityAt(in_.mouse, true, true);
    Vec2 ground;
    const bool onMap = !ui && groundAt(in_.mouse, ground);

    if (placing_) {
        aim(ground, onMap);
        if (in_.pressed(Input::Right)) { placing_.reset(); return; }
        if (in_.pressed(Input::Left) && onMap) {
            if (place() && !in_.shift()) placing_.reset();
        }
        return;
    }

    if (draft_) {  // every click is a stage
        if (!onMap) return;
        if (in_.pressed(Input::Left)) addStage(ground, draft_->tool == StageType::Attack ? entityAt(in_.mouse, false, true) : 0);
        else if (in_.pressed(Input::Right)) { if (draft_->stages.size() > draft_->from) draft_->stages.pop_back(); else draft_.reset(); }
        return;
    }
    if (in_.pressed(Input::Left) && !ui) {
        if (rallying_) {
            if (onMap) orderAt(ground, 0, false);
            rallying_ = false;
            return;
        }
        if (attackMove_) {
            if (onMap && in_.shift()) quickStage(ground, 0, true);
            else if (onMap) orderAt(ground, 0, true);
            attackMove_ = false;
            return;
        }
        if (landing_) {
            Command c;
            c.type = CommandType::Land;
            c.units = ships(true);
            c.pos = ground;
            if (onMap && !c.units.empty()) carryOut(c, ground, theme::blue);
            landing_ = false;
            return;
        }
        dragging_ = true;
        dragFrom_ = in_.mouse;
    }
    if (dragging_ && !in_.down(Input::Left)) {
        dragging_ = false;
        const Rectangle r{std::min(dragFrom_.x, in_.mouse.x), std::min(dragFrom_.y, in_.mouse.y), std::fabs(dragFrom_.x - in_.mouse.x), std::fabs(dragFrom_.y - in_.mouse.y)};
        if (r.width < 6 && r.height < 6) {
            selectAt(in_.mouse, in_.shift(), time_ - lastClick_ < 0.35 && dist(lastClickAt_, in_.mouse) < 8);
            lastClick_ = time_;
            lastClickAt_ = in_.mouse;
        } else selectBox(r, in_.shift());
    }
    if (in_.pressed(Input::Right) && !ui) {
        if (attackMove_ || landing_ || rallying_) { attackMove_ = landing_ = rallying_ = false; return; }
        if (in_.shift() && !planners().empty()) { if (onMap) quickStage(ground, entityAt(in_.mouse, false, true), false); return; }
        act(in_.mouse);
    }
}

void Game::toggleCountry() {
    country_ = !country_;
    if (country_) {
        tactical_ = rig_;
        tactical_.distance = std::min(want_, 120.0f);
        rig_.yaw = rig_.tilt = 0;
        want_ = 500;
        lookAt({static_cast<float>(map_.w) / 2 + (ui_.rtl ? -22.0f : 22.0f), static_cast<float>(map_.h) / 2});
    } else {
        want_ = tactical_.distance;
        rig_.target = tactical_.target;
        rig_.yaw = tactical_.yaw;
    }
}

// The whole army on the ground, all aircraft, the fleet.
void Game::gather(int kind) {
    selected_.clear();
    for (const Unit& u : world_->units()) if (u.alive && u.owner == me_ && (data_[u.type].weapon.armed() || data_[u.type].hold) && (data_[u.type].flies() ? 1 : data_[u.type].floats() ? 2 : 0) == kind) selected_.insert(u.id);
    greet();
}

void Game::goTo(Vec2 p) {
    lookAt(p);
    country_ = false;
    if (want_ > kTactical) want_ = 34;
}

void Game::hotkeys() {
    if (draft_) {
        if (in_.keyPressed(KEY_ESCAPE)) { draft_.reset(); return; }
        if (in_.keyPressed(KEY_ENTER) && !draft_->stages.empty()) { sendPlan(); return; }
        if (in_.keyPressed(KEY_BACKSPACE) && draft_->stages.size() > draft_->from) draft_->stages.pop_back();
        if (in_.keyPressed(KEY_TAB)) toggleCountry();
        if (in_.keyPressed(KEY_H)) goTo(home());
        if (in_.keyPressed(KEY_SPACE) && lastAlarm_ > 0) goTo(alarm_);
        return;
    }
    if (in_.keyPressed(KEY_L)) levels_ = !levels_;
    if (in_.keyPressed(KEY_ESCAPE)) {
        if (levels_ && facilities_) { facilities_ = false; return; }
        if (levels_ && inspecting_) { inspecting_ = false; return; }
        if (levels_) { levels_ = false; return; }
        if (placing_ || attackMove_ || landing_ || rallying_ || boxing_) { placing_.reset(); attackMove_ = landing_ = rallying_ = boxing_ = false; }
        else paused_ = true;
        return;
    }
    if (in_.keyPressed(KEY_F5) && !line_) save(false);
    if (in_.keyPressed(KEY_F9) && !line_) { loadNewest(); return; }
    const bool army = !selectedUnits().empty();
    if (in_.keyPressed(KEY_A) && army) attackMove_ = true;
    if (in_.keyPressed(KEY_S) && army) send(to(CommandType::Stop));
    if (in_.keyPressed(KEY_R) && army) send(to(CommandType::Retreat));
    if (in_.keyPressed(KEY_U) && !ships(true).empty()) landing_ = true;
    if (in_.keyPressed(KEY_P)) openPlan();
    if (in_.keyPressed(KEY_B)) pickProducers();
    if (in_.keyPressed(KEY_F)) gather(0);
    if (in_.keyPressed(KEY_G)) gather(1);
    if (in_.keyPressed(KEY_N)) gather(2);
    if (in_.keyPressed(KEY_H)) goTo(home());
    if (in_.keyPressed(KEY_SPACE) && lastAlarm_ > 0) goTo(alarm_);
    if (in_.keyPressed(KEY_TAB)) toggleCountry();
    if (line_) {}  // nobody sets the pace of a match online
    else if (in_.keyPressed(KEY_EQUAL) || in_.keyPressed(KEY_KP_ADD)) speed_ = std::min(4.0f, speed_ * 2);
    else if (in_.keyPressed(KEY_MINUS) || in_.keyPressed(KEY_KP_SUBTRACT)) speed_ = std::max(1.0f, speed_ / 2);
    for (int i = 1; i <= 9; ++i) {
        if (!in_.keyPressed(KEY_ZERO + i)) continue;
        auto& g = groups_[static_cast<size_t>(i)];
        if (in_.ctrl()) { g = selectedUnits(); continue; }
        std::erase_if(g, [&](EntityId id) { return !world_->unit(id); });
        if (g.empty()) continue;
        selected_ = std::set<EntityId>(g.begin(), g.end());
        if (lastGroup_ == i && time_ - lastGroupKey_ < 0.4) lookAt(world_->unit(g[0])->pos);
        lastGroup_ = i;
        lastGroupKey_ = time_;
    }
}

// ---------------------------------------------------------------- frame

Game::Exit Game::frame(float dt, float realDt) {
    time_ += dt;
    frameMs_ += (std::min(realDt, 0.2f) * 1000 - frameMs_) * 0.05f;
    camera_ = rig_.camera();
    updateNews(dt);
    if (glide_) glide(dt);
    else if (shot_) {
        if (line_) follow(dt);
        else {
            clock_ += std::min(dt, 0.25f) * speed_;
            for (int i = 0; i < 10 && clock_ >= kDt; ++i) { clock_ -= kDt; tick(); }
            clock_ = std::min(clock_, kDt);
            alpha_ = clock_ / kDt;
        }
    } else if (line_ && !world_->over()) {
        if (paused_) { if (in_.keyPressed(KEY_ESCAPE)) paused_ = false; }
        else {
            hotkeys();
            moveCamera(dt);
            camera_ = rig_.camera();
            battlefieldInput();
        }
        follow(dt);
    } else if (!paused_ && !world_->over()) {
        hotkeys();
        moveCamera(dt);
        camera_ = rig_.camera();
        battlefieldInput();
        clock_ += std::min(dt, 0.25f) * speed_;
        for (int i = 0; i < 10 && clock_ >= kDt; ++i) { clock_ -= kDt; tick(); }
        clock_ = std::min(clock_, kDt);
        alpha_ = clock_ / kDt;
        if (!in_.scripted() && world_->seconds() - saved_ > 120) save(true);
    } else if (paused_ && in_.keyPressed(KEY_ESCAPE)) paused_ = false;
    if (world_->over()) moveCamera(dt);
    glanceAtNews(dt);
    camera_ = eye().camera();

    if (levels_ && facilities_ && !paused_ && !world_->over()) {
        if (spin_) previewYaw_ = wrapAngle(previewYaw_ + dt * (2 * kPi / 12));
        render_.buildingPreview(facility_,facilityLevel_,me_,previewYaw_);
    } else if (levels_ && arsenal_ && !paused_ && !world_->over()) {
        if (!inspecting_ || spin_) previewYaw_ = wrapAngle(previewYaw_ + dt * (2 * kPi / 8));
        render_.turntable(choice_, choiceLevel_, me_, previewYaw_, inspecting_);
    }
    render_.begin(*world_, eye(), alpha_, halted() ? 0 : dt, me_, reveal_);
    if (shot_) markSides(shot_->at);
    else drawMarks(alpha_);
    if (mission() && !world_->over() && !shot_) drawGoalMarks(true);
    if (!shot_ && placing_ && (in_.touch || !overInterface())) render_.ghost(*world_, *placing_, placeX_, placeY_, placeResult_ == Result::Ok, me_);
    render_.end(*world_, alpha_, halted() ? 0 : dt);
    for (const Vec2& at : render_.crashes) if (reveal_ || world_->vision(me_, at) == 2) audio_.at(synth::Cue::Blast, at);
    render_.crashes.clear();

    if (glide_) {
        drawGlide();
        audio_.update(scene(), dt);
        return Exit::None;
    }
    if (shot_) {
        drawShot();
        audio_.update(scene(), dt);
        return Exit::None;
    }
    for (std::string* s : {&infoTitle_, &infoMore_, &infoFlight_}) s->clear();
    if (mission()) drawTheatre();
    drawOverlay(alpha_);
    if (!world_->over()) drawPlans();
    if (mission() && !world_->over()) drawGoalMarks(false);
    touchBoxes_.clear();
    if (in_.touch) { drawSmallBar(); drawSmallSide(); drawTouch(); }
    else { drawTopBar(); drawSidebar(); }
    if (mission() && !paused_ && !world_->over()) drawObjectives();
    if (line_ && !world_->over()) drawPlayers();
    if (draft_ && !paused_ && !world_->over()) drawPlanner();
    else if (!in_.touch || !placing_) drawSelection();
    drawMessages(dt);
    if (render_.ceremony > 0 && !levels_ && !paused_ && !world_->over() && !draft_) {
        const int level = world_->player(me_).tech;
        const Rectangle card{(ui_.w()-380)*.5f, 54, 380, 66};
        if (in_.touch) touchBoxes_.push_back(card);
        ui_.capture(card);
        ui_.panel(card);
        ui_.label(text::level(level) + pick("  ·  اكتملت الترقية", "  ·  Base upgraded"), card.x+10, card.y+5, 17, theme::gold, Ui::Start, true);
        const char* perks[] = {"","","درون الاستطلاع والزوارق","المدفعية والإصلاح الذاتي","خط إنتاج إضافي","حماية متقدمة","مدى ورؤية أفضل","خط ثالث ومراقبة المدن"};
        const char* perksEn[] = {"","","Scout drones and patrol boats","Artillery and self-repair","Extra production line","Active protection","Extended range and sight","Third line and city vision"};
        ui_.label(pick(perks[level], perksEn[level]),card.x+10,card.y+32,15,theme::text);
        ui_.bar({card.x+8,card.y+59,364,3},1-render_.ceremony/3.f,theme::blue);
        if (ui_.button("skip-upgrade",pick("تخطي","Skip"),{card.x+286,card.y+9,84,40},15)) render_.ceremony=0;
    }
    if (!levels_) facilities_ = inspecting_ = arsenal_ = false;
    if (levels_ && !paused_ && !world_->over()) drawLevels();
    if (!paused_ && !world_->over()) drawReports();
    for (Pulse& p : pulses_) p.age += dt;
    std::erase_if(pulses_, [](const Pulse& p) { return p.age > 0.7f; });
    const int pressed = ui_.presses;
    const Exit e = drawMenus();
    if (ui_.presses != pressed) audio_.play(synth::Cue::Click);
    audio_.update(scene(), dt);
    return e;
}

void Game::drawMarks(float alpha) {
    const auto mark = [&](const Unit& u, Color c) { render_.ring(render_.unitPos(u, alpha), data_[u.type].radius + 0.14f, c, 0.05f, u.flight != Flight::None && !u.aloft() ? render_.unitHeight(u, alpha) + 0.02f : -100); };  // on the concrete of its base
    if (rig_.distance < 130) {
        for (EntityId id : selected_) {
            if (const Unit* u = world_->unit(id)) mark(*u, {120, 240, 150, 230});
            if (const Building* b = world_->building(id)) {
                render_.ring(b->pos, static_cast<float>(data_[b->type].w) * 0.72f, {120, 240, 150, 230}, 0.07f);
                if (b->hasRally) render_.ring(b->rally, 0.4f, theme::blue, 0.1f);
                if (data_[b->type].weapon.armed()) render_.ring(b->pos, world_->def(*b).weapon.range + static_cast<float>(data_[b->type].w) / 2, {255, 196, 70, 120});
            }
        }
        for (EntityId id : {inspected_, hovered_ && !selected_.count(hovered_) ? hovered_ : 0u}) {
            const Unit* u = world_->unit(id);
            const Building* b = world_->building(id);
            if (!u && !b) continue;
            const PlayerId p = u ? u->owner : b->owner;
            const Color c = p == me_ ? Color{200, 220, 210, 140} : world_->allied(p, me_) ? Color{110, 180, 255, 200} : Color{255, 90, 70, 220};
            if (u) mark(*u, c);
            else render_.ring(b->pos, static_cast<float>(data_[b->type].w) * 0.72f, c, 0.05f);
        }
        if (placing_ && data_[*placing_].weapon.armed()) {  // what the new defence would cover
            const BuildingDef& d = data_[*placing_];
            render_.ring(Vec2{static_cast<float>(placeX_ * 2 + d.w - 1), static_cast<float>(placeY_ * 2 + d.h - 1)} * 0.5f, d.weapon.range + static_cast<float>(d.w) / 2, {255, 196, 70, 130});
        }
        if (const std::vector<EntityId> rigs = machines(); !placing_ && !rigs.empty())  // where the selected machines work or could work
            for (size_t i = 0; i < map_.wells.size(); ++i) {
                const Well& w = map_.wells[i];
                if (wellState(w) != WellState::Free || !world_->open(w.pos())) continue;
                const bool here = std::any_of(rigs.begin(), rigs.end(), [&](EntityId id) { return world_->unit(id)->well == static_cast<int>(i); });
                if (here || !worked(i)) render_.ring(w.pos(), here ? 1.55f : 1.3f, here ? Color{110, 230, 140, 230} : fade(kOil, 0.75f), here ? 0.1f : 0.07f);
            }
        if (placing_ && placing_ != BuildingType::OilPump && (in_.touch || !overInterface())) drawLand();
        if (placing_ == BuildingType::OilPump)
            for (const Well& w : map_.wells) {
                if (wellState(w) != WellState::Free) continue;
                const bool ok = world_->canPlace(me_, BuildingType::OilPump, w.cx, w.cy) != Result::NeedsUnit;
                render_.ring(w.pos(), 1.5f + 0.12f * static_cast<float>(std::sin(time_ * 4)), ok ? Color{110, 230, 140, 230} : fade(kOil, 0.8f), 0.1f);
            }
        else if (placing_ && data_[*placing_].coast)
            for (size_t i = 0; i < map_.sites.size(); ++i) { if (map_.sites[i].sea && world_->siteStates()[i].owner == me_) render_.ring(map_.sites[i].pos, map_.sites[i].radius() + World::kHarbourRange, {90, 160, 230, 110}, 0.08f); }
    }
    for (size_t i = 0; i < map_.sites.size(); ++i) {
        const Site& s = map_.sites[i];
        if (s.isProtected || rig_.distance > 200 || !world_->open(s.pos)) continue;
        const SiteState& st = world_->siteStates()[i];
        render_.ring(s.pos, World::kCaptureRadius, fade(Renderer::teamColor(st.owner), 0.55f), 0.09f);
        if (st.progress > 0) render_.ring(s.pos, World::kCaptureRadius * std::clamp(st.progress, 0.05f, 1.0f), Renderer::teamColor(st.capturer), 0.16f);
    }
    for (const Pulse& p : pulses_) render_.ring(p.at, (0.25f + (0.7f - p.age) * 1.1f) * std::max(1.0f, rig_.distance / 40), fade(p.color, 1 - p.age), 0.09f * std::max(1.0f, rig_.distance / 40));
}

void Game::drawOverlay(float alpha) {
    const float s = ui_.scale();
    const Rectangle view{-40, -40, static_cast<float>(GetScreenWidth()) + 80, static_cast<float>(GetScreenHeight()) + 80};
    const auto diamond = [](Vector2 c, float r, Color fill) {
        DrawPoly(c, 4, r + 2, 0, {0, 0, 0, 200});
        DrawPoly(c, 4, r, 0, fill);
    };
    // Far away, units and buildings are shown as map symbols.
    if (rig_.distance > kTactical) {
        for (const Building& b : world_->buildings()) {
            if (!b.alive || (!reveal_ && !world_->sees(me_, b))) continue;
            const Vector2 p = screen(b.pos);
            const float r = (b.type == BuildingType::Hq ? 8.0f : 4.0f) * s;
            DrawRectangleRec({p.x - r - 1, p.y - r - 1, 2 * r + 2, 2 * r + 2}, {0, 0, 0, 200});
            DrawRectangleRec({p.x - r, p.y - r, 2 * r, 2 * r}, Renderer::teamColor(b.owner));
        }
        for (const Unit& u : world_->units()) {
            if (!u.alive || (!reveal_ && !world_->sees(me_, u))) continue;
            const Vector2 p = screen(u, 0);
            if (selected_.count(u.id)) DrawPoly(p, 4, 7.5f * s + 3, 0, WHITE);
            if (data_[u.type].flies()) {  // an arrowhead in the direction of flight
                const Vector2 q = screen(render_.unitPos(u, alpha) + direction(u.heading) * 3, 0), o = screen(render_.unitPos(u, alpha), 0);
                const float n = std::max(0.01f, dist(q, o));
                const Vector2 f{(q.x - o.x) / n, (q.y - o.y) / n};
                for (const auto& [r, c] : {std::pair<float, Color>{8.5f * s, {0, 0, 0, 210}}, {6 * s, ColorBrightness(Renderer::teamColor(u.owner), 0.45f)}}) {
                    const Vector2 nose{p.x + f.x * r * 1.35f, p.y + f.y * r * 1.35f}, a{p.x - f.x * r - f.y * r * 0.9f, p.y - f.y * r + f.x * r * 0.9f}, b{p.x - f.x * r + f.y * r * 0.9f, p.y - f.y * r - f.x * r * 0.9f};
                    DrawTriangle(nose, a, b, c);
                    DrawTriangle(nose, b, a, c);
                }
                continue;
            }
            if (data_[u.type].floats()) {  // a hull seen from above, bow first
                const Vector2 q = screen(render_.unitPos(u, alpha) + direction(u.heading) * 3, 0);
                const float n = std::max(0.01f, dist(q, p));
                const Vector2 f{(q.x - p.x) / n, (q.y - p.y) / n};
                for (const auto& [r, c] : {std::pair<float, Color>{8 * s, {0, 0, 0, 210}}, {6 * s, ColorBrightness(Renderer::teamColor(u.owner), 0.4f)}}) {
                    const auto at = [&, k = r](float along, float across) { return Vector2{p.x + (f.x * along - f.y * across) * k, p.y + (f.y * along + f.x * across) * k}; };
                    const Vector2 hull[] = {at(1.6f, 0), at(0.5f, 0.55f), at(-1.3f, 0.45f), at(-1.3f, -0.45f), at(0.5f, -0.55f)};
                    for (int i = 1; i < 4; ++i) { DrawTriangle(hull[0], hull[i], hull[i + 1], c); DrawTriangle(hull[0], hull[i + 1], hull[i], c); }
                }
                continue;
            }
            diamond(p, (data_[u.type].armor == Armor::Infantry ? 4.0f : 5.5f) * s, ColorBrightness(Renderer::teamColor(u.owner), 0.25f));
        }
    } else {
        const auto badge = [&](float x, float y, float h, PlayerId owner) {  // whose it is, in front of the bar
            DrawRectangleRec({x - h - 3 * s - 1, y - 1.5f * s - 1, h + 3 * s + 1, h + 3 * s + 2}, {0, 0, 0, 220});
            DrawRectangleRec({x - h - 3 * s, y - 1.5f * s, h + 3 * s - 1, h + 3 * s}, Renderer::teamColor(owner));
        };
        for (const Unit& u : world_->units()) {
            if (!u.alive || (!reveal_ && !world_->sees(me_, u))) continue;
            const float part = u.hp / world_->def(u).hp;
            const UnitDef& d = world_->def(u);
            const bool marked = selected_.count(u.id) || u.id == hovered_ || u.id == inspected_;
            if (marked && u.aloft()) {  // the ring lies on the ground: a line leads up to the aircraft
                const Vector2 foot = screen(render_.unitPos(u, alpha)), top = screen(u, 0);
                const Color c = u.owner == me_ ? Color{120, 240, 150, 120} : world_->allied(u.owner, me_) ? Color{110, 180, 255, 140} : Color{255, 90, 70, 150};
                DrawLineEx(foot, top, std::max(1.0f, 1.2f * s), c);
                DrawCircleLinesV(top, dist(screen(u.pos), screen(u.pos + Vec2{0.8f, 0})), c);
            }
            if (!marked && part >= 0.999f) continue;
            const Vector2 p = screen(u, 0.75f);
            const float w = 34 * s, h = 5 * s;
            if (d.ammo && marked && u.owner == me_) {  // shots left, and fuel below them
                const float one = w / static_cast<float>(d.ammo);
                DrawRectangleRec({p.x - w / 2 - 1, p.y + h, w + 2, 9 * s}, {0, 0, 0, 190});
                for (int i = 0; i < static_cast<int>(u.ammo); ++i) DrawRectangleRec({p.x - w / 2 + one * static_cast<float>(i), p.y + h + 1, std::max(1.0f, one - 1.5f * s), 3 * s}, theme::gold);
                DrawRectangleRec({p.x - w / 2, p.y + h + 5 * s, w * u.fuel / d.fuel, 3 * s}, u.fuel < d.fuel * 0.25f ? theme::red : theme::blue);
            }
            if (d.hold && marked && u.owner == me_) {  // berths taken
                const float one = w / static_cast<float>(d.hold);
                DrawRectangleRec({p.x - w / 2 - 1, p.y + h, w + 2, 6 * s}, {0, 0, 0, 190});
                for (int i = 0; i < d.hold - world_->room(u); ++i) DrawRectangleRec({p.x - w / 2 + one * static_cast<float>(i), p.y + h + 1, std::max(1.0f, one - 1.5f * s), 4 * s}, theme::blue);
            }
            DrawRectangleRec({p.x - w / 2 - 1, p.y - 1, w + 2, h + 2}, {0, 0, 0, 190});
            DrawRectangleRec({p.x - w / 2, p.y, w * part, h}, health(part));
            badge(p.x - w / 2, p.y, h, u.owner);
            if (u.owner == me_ && selected_.count(u.id)) { DrawCircleV({p.x, p.y - 7 * s}, 4.6f * s, {0, 0, 0, 210}); DrawCircleV({p.x, p.y - 7 * s}, 3.2f * s, toneFor(doing(u))); }  // moves, fights, waits
            if (u.level > 1) ui_.labelPx(std::to_string(u.level), p.x + w / 2 + 7 * s, p.y + 2 * s, 13, theme::gold, true);
            if (u.owner == me_ && !u.supplied) ui_.labelPx("!", p.x + w / 2 + (u.level > 1 ? 16 : 7) * s, p.y + 2 * s, 15, theme::amber, true);
        }
        for (const Building& b : world_->buildings()) {
            if (!b.alive || (!reveal_ && !world_->sees(me_, b))) continue;
            const float part = b.done() ? b.hp / world_->def(b).hp : b.progress;
            if (b.done() && part >= 0.999f && !selected_.count(b.id) && b.id != hovered_ && !b.repairing && !b.upgrading()) continue;
            const Vector2 p = screen(b.pos, b.type == BuildingType::Hq ? 2.6f : 1.7f);
            const float w = 64 * s, h = 7 * s;
            DrawRectangleRec({p.x - w / 2 - 1, p.y - 1, w + 2, h + 2}, {0, 0, 0, 190});
            DrawRectangleRec({p.x - w / 2, p.y, w * part, h}, b.done() ? health(part) : theme::blue);
            badge(p.x - w / 2, p.y, h, b.owner);
            if (b.level > 1) ui_.labelPx(std::to_string(b.level), p.x + w / 2 + 9 * s, p.y + 3 * s, 15, theme::gold, true);
            if (b.upgrading()) { DrawRectangleRec({p.x - w / 2 - 1, p.y + h, w + 2, 6 * s}, {0, 0, 0, 190}); DrawRectangleRec({p.x - w / 2, p.y + h + 1, w * b.upgrade, 4 * s}, theme::blue); }
            if (b.repairing && std::fmod(time_, 0.8) < 0.5) ui_.labelPx("+", p.x, p.y - 12 * s, 22, theme::green, true);
        }
    }

    // City names, with the owner's colour. Sites are listed largest first; a name that would cover
    // an earlier one moves below, beside or further above its city.
    std::vector<Rectangle> taken;
    plates_.assign(map_.sites.size(), {});
    for (size_t i = 0; i < map_.sites.size(); ++i) {
        const Site& c = map_.sites[i];
        const Vector3 at{c.pos.x, render_.ground(c.pos) + (rig_.distance < kTactical ? 2.3f : 0), c.pos.y};
        const Vector3 to = Vector3Subtract(at, camera_.position);
        if (Vector3DotProduct(to, Vector3Subtract(camera_.target, camera_.position)) < 0) continue;
        Vector2 p = GetWorldToScreen(at, camera_);
        if (!CheckCollisionPointRec(p, view)) continue;
        const SiteState& st = world_->siteStates()[i];
        const float size = rig_.distance > 260 ? (c.tier == 1 ? 17.0f : 14.0f) : 18;
        const bool map = rig_.distance > kTactical;
        const float w = ui_.width(nameOf(c), size, true) * s, h = size * s;
        const Vector2 dot = p, spots[] = {{0, -14 * s}, {0, 15 * s}, {w / 2 + 9 * s, 0}, {-w / 2 - 9 * s, 0}, {0, -28 * s}};
        for (const Vector2& o : map ? std::vector<Vector2>(std::begin(spots), std::end(spots)) : std::vector<Vector2>{spots[0]}) {
            p = {dot.x + o.x, dot.y + o.y};
            const Rectangle r{p.x - w / 2, p.y - h / 2, w, h};
            if (std::none_of(taken.begin(), taken.end(), [&](const Rectangle& t) { return CheckCollisionRecs(r, t); })) break;
        }
        taken.push_back({p.x - w / 2, p.y - h / 2, w, h});
        const Color tone = c.isProtected ? theme::gold : !world_->open(c.pos) ? theme::dim : st.owner == kNeutral ? Color{232, 232, 226, 255} : ColorBrightness(Renderer::teamColor(st.owner), 0.6f);
        const std::string line = c.isProtected ? pick("منطقة محمية: لا قتال ولا بناء", "Protected: no combat, no building") : !world_->open(c.pos) ? pick("خارج مسرح هذه المهمة", "Outside this mission's theatre") : "+" + text::money(world_->siteIncome(i)) + pick(" في الثانية", " per second");
        if (!map) {
            const float wide = std::max(w, ui_.width(line, 13, false) * s) + 18 * s;
            DrawRectangleRec({p.x - wide / 2, p.y - 28 * s, wide, 41 * s}, {8, 11, 15, 185});
            const bool open = !c.isProtected && world_->open(c.pos);
            DrawRectangleRec({p.x - wide / 2, p.y + 13 * s, wide, 2 * s}, open && st.ready < 1 ? Color{40, 46, 54, 230} : tone);
            if (open && st.ready < 1) DrawRectangleRec({p.x - wide / 2, p.y + 12 * s, wide * st.ready, 4 * s}, readyColor(st.ready));  // how much of the city works
            plates_[i] = {p.x - wide / 2, p.y - 28 * s, wide, 44 * s};
        }
        if (map) { DrawCircleV(dot, 4.5f * s, {0, 0, 0, 200}); DrawCircleV(dot, 3 * s, tone); plates_[i] = {p.x - w / 2, p.y - h / 2, w, h}; }
        if (map && st.owner == me_ && world_->harmed(i) && std::fmod(time_, 1.0) < 0.6) DrawRing(dot, 6 * s, 8 * s, 0, 360, 24, theme::red);
        ui_.labelPx(nameOf(c), p.x, p.y, size, tone, true);
        if (!map) {
            ui_.labelPx(line, p.x, p.y - 17 * s, 13, theme::text, false);
        }
    }

    // Oil and gas fields: a drop on every well, the field's name over the middle of them.
    const auto ahead = [&](Vector3 at) { return Vector3DotProduct(Vector3Subtract(at, camera_.position), Vector3Subtract(camera_.target, camera_.position)) > 0; };
    for (size_t i = 0; i < map_.wells.size(); ++i) {
        const Well& w = map_.wells[i];
        const Vector3 at{w.pos().x, render_.ground(w.pos()) + (rig_.distance < kTactical ? 0.9f : 0), w.pos().y};
        if (!ahead(at)) continue;
        const Vector2 p = GetWorldToScreen(at, camera_);
        const WellState st = wellState(w) == WellState::Free && worked(i) ? WellState::Mine : wellState(w);
        if (!world_->open(w.pos()) || !CheckCollisionPointRec(p, view) || (rig_.distance < kTactical && st != WellState::Free)) continue;
        drop(p, (rig_.distance > 260 ? 2.6f : rig_.distance > kTactical ? 4.0f : 6.0f) * s, st == WellState::Free ? kOil : ColorBrightness(Renderer::teamColor(st == WellState::Mine ? me_ : wellOwner(w)), 0.3f));
    }
    if (rig_.distance < 330)
        for (const OilField& f : map_.fields) {
            const Vector3 at{f.pos.x, render_.ground(f.pos) + (rig_.distance < kTactical ? 1.6f : 0), f.pos.y};
            if (!ahead(at)) continue;
            const Vector2 p = GetWorldToScreen(at, camera_);
            const float size = rig_.distance > 200 ? 12.0f : 15.0f, w = ui_.width(text::field(f), size, true) * s, h = size * s;
            for (float lift : {-24.0f, 22.0f, -40.0f}) {
                const Rectangle r{p.x - w / 2, p.y + lift * s - h / 2, w, h};
                if (!CheckCollisionPointRec(p, view) || std::any_of(taken.begin(), taken.end(), [&](const Rectangle& t) { return CheckCollisionRecs(r, t); })) continue;
                taken.push_back(r);
                if (rig_.distance < kTactical) DrawRectangleRec({r.x - 7 * s, r.y - 3 * s, w + 14 * s, h + 7 * s}, {8, 11, 15, 170});
                ui_.labelPx(text::field(f), p.x, p.y + lift * s, size, kOil, true);
                break;
            }
        }

    if (dragging_ && dist(dragFrom_, in_.mouse) > 6) {
        const Rectangle r{std::min(dragFrom_.x, in_.mouse.x), std::min(dragFrom_.y, in_.mouse.y), std::fabs(dragFrom_.x - in_.mouse.x), std::fabs(dragFrom_.y - in_.mouse.y)};
        DrawRectangleRec(r, {110, 230, 140, 28});
        DrawRectangleLinesEx(r, std::max(1.0f, s), {130, 240, 160, 230});
    }
    if (in_.touch) return;  // a finger hides what is written under it: see drawTouch
    const Vector2 tip{in_.mouse.x, in_.mouse.y + 34 * s};
    if (placing_ && !overInterface()) {
        auto lines = placeWords();
        lines.insert(lines.begin(), {placeResult_ == Result::Ok ? pick("انقر للبناء", "Click to build") : text::result(placeResult_), placeResult_ == Result::Ok ? theme::green : theme::red});
        float wide = 0;
        for (const auto& [words, tone] : lines) wide = std::max(wide, ui_.width(words, 16, true) * s);
        DrawRectangleRec({tip.x - wide / 2 - 10 * s, tip.y - 13 * s, wide + 20 * s, (static_cast<float>(lines.size()) * 20 + 6) * s}, {8, 11, 15, 205});
        float down = tip.y;
        for (const auto& [words, tone] : lines) { ui_.labelPx(words, tip.x, down, 16, tone, true); down += 20 * s; }
    }
    if (attackMove_) ui_.labelPx(pick("هجوم متقدم: حدد الوجهة", "Attack-move: choose a destination"), tip.x, tip.y, 16, theme::red, true);
    if (landing_) ui_.labelPx(pick("إنزال: حدد المكان على الساحل", "Landing: choose a place on the shore"), tip.x, tip.y, 16, theme::blue, true);
}

void Game::drawTopBar() {
    const float w = ui_.w() - side();
    ui_.panel({0, 0, w, kTop}, false);
    const Player& me = world_->player(me_);
    float x = 16;
    const auto item = [&](const std::string& caption, const std::string& value, Color c) {
        x += ui_.label(caption, x, 13, 15, theme::dim) + 7;
        x += ui_.label(value, x, 8, 21, c, Ui::Start, true) + 26;
    };
    item(pick("الرصيد MC", "Credits MC"), text::money(me.ledger.balance()), theme::gold);
    const Money net = me.incomePerSecond - me.upkeepPerSecond;
    item(pick("صافي الدخل", "Net income"), (net >= 0 ? "+" : "") + text::fixed(static_cast<float>(net) / kCredit, 1), net >= 0 ? theme::green : theme::red);
    item(pick("النفط", "Oil"), "+" + text::fixed(static_cast<float>(me.oilPerSecond) / kCredit, 1), me.oilPerSecond > 0 ? kOil : theme::dim);
    item(pick("الكهرباء", "Power"), std::to_string(me.powerUsed) + "/" + std::to_string(me.powerMade), me.lowPower() ? theme::red : theme::blue);
    item(pick("الوحدات", "Units"), std::to_string(unitCount(me_)) + "/120", theme::text);
    x += ui_.label(pick("المدن", "Cities"), x, 13, 15, theme::dim) + 7;
    x += ui_.label(std::to_string(siteCount(me_)), x, 8, 21, ColorBrightness(Renderer::teamColor(me_), 0.3f), Ui::Start, true) + 5;
    if (!line_) {
        x += ui_.label(":", x, 7, 21, theme::dim, Ui::Start, true) + 5;
        x += ui_.label(std::to_string(siteCount(1)), x, 8, 21, ColorBrightness(Renderer::teamColor(1), 0.3f), Ui::Start, true);
    }
    x += 26;
    {
        const float from = x;
        item(pick("المستوى", "Level"), std::to_string(me.tech) + "/" + std::to_string(kLevels), theme::blue);
        const Rectangle r{from - 8, 5, x - from - 8, 33};
        if (ui_.hot("levels", r)) DrawRectangleLinesEx(ui_.px(r), std::max(1.0f, ui_.scale()), theme::gold);
        if (me.research >= 0) ui_.bar({r.x + 6, r.y + 29, r.width - 12, 3}, me.research, theme::blue);
        if (ui_.clicked(r) && !paused_ && !world_->over()) { levels_ = !levels_; audio_.play(synth::Cue::Click); }
    }
    item(pick("الوقت", "Time"), text::clock(world_->seconds()), theme::text);

    float right = w - 8;
    const auto button = [&](const char* name, const std::string& caption, float wide) { right -= wide; const bool hit = ui_.button(name, caption, {right, 7, wide, 30}, 15); right -= 6; return hit; };
    if (button("menu", pick("القائمة", "Menu"), 76)) paused_ = true;
    if (!line_ && button("speed", "×" + std::to_string(static_cast<int>(speed_)), 44)) speed_ = speed_ >= 4 ? 1 : speed_ * 2;
    if (button("country", country_ ? pick("القاعدة", "Tactical") : pick("الخريطة", "Country"), 82)) {
        toggleCountry();
    }
    if (me.lowPower()) ui_.labelPx(pick("نقص في الكهرباء: الإنتاج أبطأ والدفاعات متوقفة", "Low power: production is slower and defences are off"), ui_.px({w / 2, 0, 0, 0}).x, 62 * ui_.scale(), 17, theme::red, true);
    if (me.unpaid) ui_.labelPx(pick("لا يوجد رصيد لنفقات الجيش", "Not enough credits for army upkeep"), ui_.px({w / 2, 0, 0, 0}).x, 84 * ui_.scale(), 17, theme::amber, true);
}

void Game::drawMinimap(Rectangle r) {
    const Rectangle p = ui_.px(r);
    in_.widgets["minimap"] = p;
    const float kx = p.width / static_cast<float>(map_.w), ky = p.height / static_cast<float>(map_.h);
    const auto dot = [&](Vec2 at) { return Vector2{p.x + at.x * kx, p.y + at.y * ky}; };
    const Texture2D& map = render_.mapTexture();
    const Texture2D& fog = render_.fogTexture();
    DrawTexturePro(map, {0, 0, static_cast<float>(map.width), static_cast<float>(map.height)}, p, {0, 0}, 0, WHITE);
    DrawTexturePro(fog, {0, 0, static_cast<float>(fog.width), static_cast<float>(fog.height)}, p, {0, 0}, 0, WHITE);
    const float s = ui_.scale();
    for (const Well& w : map_.wells) if (wellState(w) == WellState::Free) { DrawCircleV(dot(w.pos()), 2.1f * s, {30, 18, 6, 230}); DrawCircleV(dot(w.pos()), 1.4f * s, kOil); }
    for (size_t i = 0; i < map_.sites.size(); ++i) {
        const Vector2 d = dot(map_.sites[i].pos);
        DrawCircleV(d, 4 * s, {0, 0, 0, 220});
        DrawCircleV(d, 3 * s, map_.sites[i].isProtected ? theme::gold : world_->siteStates()[i].owner == kNeutral ? Color{230, 230, 224, 255} : ColorBrightness(Renderer::teamColor(world_->siteStates()[i].owner), 0.25f));
    }
    const auto square = [&](Vec2 at, float size, PlayerId owner) { const Vector2 d = dot(at); DrawRectangleRec({d.x - size / 2, d.y - size / 2, size, size}, ColorBrightness(Renderer::teamColor(owner), 0.3f)); };
    for (const Building& b : world_->buildings()) if (b.alive && (reveal_ || world_->sees(me_, b))) square(b.pos, (b.type == BuildingType::Hq ? 7.0f : 4.0f) * s, b.owner);
    if (!reveal_) for (const auto& [id, m] : render_.remembered()) square(m.pos, (m.type == BuildingType::Hq ? 7.0f : 4.0f) * s, m.owner);
    for (const Unit& u : world_->units()) if (u.alive && (reveal_ || world_->sees(me_, u))) square(u.pos, 3 * s, u.owner);
    if (const MissionDef* m = mission()) {
        // Outside the theatre the map is dark.
        const Vector2 a = dot(m->from), b = dot(m->to);
        const Color dark{3, 5, 8, 165};
        DrawRectangleRec({p.x, p.y, p.width, a.y - p.y}, dark);
        DrawRectangleRec({p.x, b.y, p.width, p.y + p.height - b.y}, dark);
        DrawRectangleRec({p.x, a.y, a.x - p.x, b.y - a.y}, dark);
        DrawRectangleRec({b.x, a.y, p.x + p.width - b.x, b.y - a.y}, dark);
        DrawRectangleLinesEx({a.x, a.y, b.x - a.x, b.y - a.y}, std::max(1.0f, s), {120, 186, 240, 200});
        for (size_t i = 0; i < m->goals.size(); ++i)
            for (const Vec2& at : m->goals[i].condition() ? std::vector<Vec2>{} : world_->goalPlaces(i)) {
                DrawPoly(dot(at), 4, (6 + static_cast<float>(std::sin(time_ * 3.4))) * s, 0, {0, 0, 0, 220});
                DrawPoly(dot(at), 4, (4 + static_cast<float>(std::sin(time_ * 3.4))) * s, 0, m->goals[i].bonus ? theme::blue : theme::gold);
            }
    }
    if (world_->seconds() - lastAlarm_ < 6) {
        const float t = std::fmod(world_->seconds() - lastAlarm_, 1.0f);
        DrawCircleLinesV(dot(alarm_), (4 + 14 * t) * s, fade(theme::red, 1 - t));
    }
    // The camera's view of the ground.
    BeginScissorMode(static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.width), static_cast<int>(p.height));
    Vector2 corner[4];
    const float sw = static_cast<float>(GetScreenWidth()), sh = static_cast<float>(GetScreenHeight());
    const Vector2 at[4] = {{0, 0}, {sw, 0}, {sw, sh}, {0, sh}};
    for (int i = 0; i < 4; ++i) {
        const Ray ray = GetScreenToWorldRay(at[i], camera_);
        const float t = ray.direction.y < -0.02f ? (rig_.target.y - ray.position.y) / ray.direction.y : 2000;
        corner[i] = dot({ray.position.x + ray.direction.x * t, ray.position.z + ray.direction.z * t});
    }
    for (int i = 0; i < 4; ++i) DrawLineEx(corner[i], corner[(i + 1) % 4], std::max(1.0f, 1.4f * s), {255, 255, 255, 210});
    EndScissorMode();
    DrawRectangleLinesEx(p, std::max(1.0f, s), theme::goldDim);

    if (paused_ || world_->over() || !ui_.over(r)) return;
    const Vec2 here{(in_.mouse.x - p.x) / kx, (in_.mouse.y - p.y) / ky};
    if (!in_.down(Input::Left)) ordered_ = false;
    if (in_.touch && (field_ || (attackMove_ && !in_.tapped))) return;  // a finger that came over from the battlefield, or is about to give an order
    if (attackMove_ && in_.pressed(Input::Left) && map_.inside(here)) {  // as on the ground: A, then a click
        orderAt(here, 0, true);
        attackMove_ = false;
        ordered_ = true;
    }
    if (in_.down(Input::Left) && !dragging_ && !ordered_) {
        lookAt(here);
        if (country_ && in_.pressed(Input::Left)) { country_ = false; want_ = tactical_.distance; }
    }
    if (draft_) { if (in_.pressed(Input::Right) && map_.inside(here)) addStage(here, 0); return; }
    if (in_.pressed(Input::Right) && map_.inside(here) && in_.shift() && !planners().empty()) { quickStage(here, 0, attackMove_); attackMove_ = false; return; }
    if (in_.pressed(Input::Right) && map_.inside(here)) { orderAt(here, 0, attackMove_); attackMove_ = false; }
}

int Game::tile(const std::string& name, Rectangle r, const Texture2D& icon, const std::string& price, bool available, float progress, int count) {
    const bool hover = ui_.hot(name, r);
    const Rectangle p = ui_.px(r);
    DrawRectangleGradientV(static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.width), static_cast<int>(p.height), hover ? Color{66, 80, 94, 255} : Color{46, 56, 66, 255}, {20, 25, 31, 255});
    ui_.image(icon, {r.x, r.y + 1, r.width, r.width * 0.75f}, available ? WHITE : Color{170, 176, 184, 150});
    if (progress >= 0) {  // the shade lifts as work advances
        DrawRectangleRec({p.x, p.y, p.width, p.height * (1 - progress)}, {6, 10, 16, 150});
        ui_.bar({r.x + 4, r.y + r.height - 23, r.width - 8, 4}, progress, theme::blue);
    }
    DrawRectangleRec(ui_.px({r.x, r.y + r.height - 17, r.width, 17}), {6, 8, 11, 215});
    ui_.label(price, r.x + r.width / 2, r.y + r.height - 18, in_.touch ? 14.0f : 13.0f, available ? theme::gold : theme::dim, Ui::Centre, true);
    const Rectangle less{r.x, r.y, 27, 27};
    if (in_.touch && count > 0 && progress >= 0 && name.rfind("train:", 0) == 0) {  // takes one out of the queue again
        ui_.hot("less:" + name.substr(6), less);
        ui_.box({r.x + 2, r.y + 2, 21, 20}, {92, 30, 24, 240}, theme::red);
        DrawRectangleRec(ui_.px({r.x + 7, r.y + 11, 11, 2.5f}), WHITE);
        if (ui_.clicked(less) && !paused_ && !world_->over()) { audio_.play(synth::Cue::Click); return 2; }
    }
    if (count > 0) {
        ui_.box({r.x + r.width - 20, r.y + 2, 18, 17}, {18, 44, 70, 240}, theme::blue);
        ui_.label(std::to_string(count), r.x + r.width - 11, r.y + 1.5f, 13, WHITE, Ui::Centre, true);
    }
    DrawRectangleLinesEx(p, std::max(1.0f, std::round(ui_.scale())), hover && available ? theme::gold : available ? Color{92, 102, 114, 255} : Color{52, 58, 66, 255});
    if (!hover || paused_ || world_->over()) return 0;
    if (in_.pressed(Input::Left)) audio_.play(synth::Cue::Click);
    return in_.pressed(Input::Left) ? 1 : in_.pressed(Input::Right) ? 2 : 0;
}

int Game::buildTile(BuildingType type, Rectangle r) {
    const BuildingDef& d = data_.at(type, world_->player(me_).tech);
    const Player& me = world_->player(me_);
    const bool high = me.tech >= d.level, open = high && (!d.hasRequirement || world_->has(me_, d.requirement));
    float progress = -1;
    for (const Building& b : world_->buildings()) if (b.alive && b.owner == me_ && b.type == type && !b.done()) progress = std::max(progress, b.progress);
    const int hit = tile("build:" + d.id, r, render_.icon(type), high ? text::money(d.cost) : text::level(d.level), open && me.ledger.balance() >= d.cost, progress, world_->count(me_, type, false));
    if (placing_ == type) DrawRectangleLinesEx(ui_.px(r), 2 * ui_.scale(), theme::blue);
    return hit;
}

void Game::about(BuildingType type) {
    const BuildingDef& d = data_.at(type, world_->player(me_).tech);
    const bool open = !d.hasRequirement || world_->has(me_, d.requirement);
    infoTitle_ = nameOf(d);
    infoLine_ = text::money(d.cost) + " MC  ·  " + text::seconds(d.buildTime) + "  ·  " + (d.power ? pick("كهرباء ", "Power ") + (d.power > 0 ? "+" : "") + std::to_string(d.power) : "") + (d.income ? pick("  ·  دخل +", "  ·  Income +") + text::money(d.income) : "");
    infoText_ = text::about(type);
    infoMore_ = figures(d.weapon, 0);
    if (d.sonar > 0) infoMore_ = pick("سونار يكشف الغواصات حتى ", "Sonar finds submarines within ") + text::fixed(d.sonar, 0);
    if (d.pump) infoLine_ += pick("  ·  يضخ +", "  ·  Pumps +") + text::money(d.pump);
    infoNeed_ = world_->player(me_).tech < d.level ? pick("يتطلب: ", "Requires: ") + text::level(d.level) : open ? "" : pick("يتطلب: ", "Requires: ") + nameOf(data_[d.requirement]);
}

int Game::trainTile(UnitType type, Rectangle r) {
    const Building* from = producer(type);
    const UnitDef& d = data_.at(type, model_ ? modelFor(type) : from ? from->level : 1);
    const Player& me = world_->player(me_);
    const bool high = me.tech >= d.tech && (!from || from->level >= d.tech), open = from && high;
    float progress = -1;
    int queued = 0;
    for (const Building& b : world_->buildings()) {
        if (!b.alive || b.owner != me_) continue;
        for (size_t q = 0; q < b.queue.size(); ++q)
            if (b.queue[q].type == type && (!model_ || b.queue[q].level == modelFor(type))) { ++queued; if (static_cast<int>(q) < world_->def(b).lines) progress = std::max(progress, b.queue[q].progress); }
    }
    return tile("train:" + d.id, r, render_.icon(type), high ? text::money(d.cost) : text::level(d.tech), open && me.ledger.balance() >= d.cost, progress, queued);
}

void Game::about(UnitType type) {
    const Building* from = producer(type);
    const int level = std::max(data_[type].tech, model_ ? modelFor(type) : from ? from->level : 1);
    const UnitDef& d = data_.at(type, level);
    const Player& me = world_->player(me_);
    infoTitle_ = nameOf(d) + "  ·  " + text::level(level);
    infoLine_ = text::money(d.cost) + " MC  ·  " + text::seconds(d.buildTime / (from ? world_->def(*from).speed : 1)) + pick("  ·  نفقة ", "  ·  Upkeep ") + text::fixed(static_cast<float>(d.upkeep) / kCredit, 1);
    infoText_ = text::about(type);
    infoMore_ = figures(d.weapon, d.speed);
    if (d.flies()) infoFlight_ = pick("ذخيرة الطلعة ", "Shots per sortie ") + std::to_string(d.ammo) + pick("  ·  وقود ", "  ·  Fuel ") + text::seconds(d.fuel);
    if (d.pump) infoFlight_ = pick("تسحب +", "Draws +") + text::money(d.pump) + pick(" في الثانية  ·  الخزان ", " a second  ·  Tank ") + text::money(d.cargo) + " MC";
    if (d.floats()) infoFlight_ = d.hold ? pick("تحمل ", "Carries ") + std::to_string(d.hold) + pick(": مشاة 1، خفيفة 2، ثقيلة 3", ": infantry 1, light 2, heavy 3") : pick("سونار يكشف الغواصات حتى ", "Sonar finds submarines within ") + text::fixed(d.sonar, 0);
    infoNeed_ = !world_->has(me_, d.producer) ? pick("يتطلب: ", "Requires: ") + nameOf(data_[d.producer]) : me.tech < d.tech ? pick("يتطلب: ", "Requires: ") + text::level(d.tech)
                  : from && from->level < d.tech ? pick("طوّر أولًا: ", "Upgrade first: ") + nameOf(data_[d.producer]) + pick(" إلى المستوى ", " to level ") + std::to_string(d.tech) : "";
}

void Game::drawSidebar() {
    constexpr int across = 5;
    const float x0 = ui_.w() - side(), tw = 54.4f, th = 52, gap = 3;
    ui_.panel({x0, 0, side(), ui_.h()});
    drawMinimap({x0 + 8, 8, 284, 233});
    const auto heading = [&](const std::string& s, float y) {
        const float w = ui_.label(s, x0 + 10, y, 16, theme::gold, Ui::Start, true);
        DrawRectangleRec(ui_.px({x0 + 18 + w, y + 13, side() - 28 - w, 1}), theme::goldDim);
    };
    const auto at = [&](int i, float y) { return Rectangle{x0 + 8 + static_cast<float>(i % across) * (tw + gap), y + static_cast<float>(i / across) * (th + gap), tw, th}; };

    const bool base = !mission() || mission()->sides[0].base();
    if (!base) drawForce();
    else heading(pick("المباني", "Buildings"), 246);
    int i = 0;
    for (int t = 1; base && t < kBuildingTypes; ++t) {
        const BuildingType type = static_cast<BuildingType>(t);
        if (!world_->allowed(type)) continue;  // what this mission leaves out has no button
        const Rectangle r = at(i++, 269);
        if (buildTile(type, r) == 1) build(type);
        if (ui_.over(r)) about(type);
    }
    if (base && world_->mayResearch()) {  // the next level sits with the buildings
        techTile(at(i, 269));
    }

    if (base) {
        heading(pick("الوحدات", "Units"), 434);
        if (ui_.button("units:page", specialist_ ? pick("الأساسية  1", "Standard  1") : pick("المتخصصة  2", "Specialists  2"),
                       {x0 + 72, 432, 110, 23}, 15)) specialist_ = !specialist_;
        modelButton({x0 + side() - 114, 432, 106, 22});
    }
    i = 0;
    for (int t = 0; base && t < kUnitTypes; ++t) {
        const UnitType type = static_cast<UnitType>(t);
        if (!world_->allowed(type)) continue;
        if ((type > UnitType::Extractor) != specialist_) continue;
        const Rectangle r = at(i++, 457);
        const int hit = trainTile(type, r);
        if (hit == 1) train(type);
        if (hit == 2) untrain(type);
        if (ui_.over(r)) about(type);
    }

    // Details of whatever is under the mouse; otherwise a reminder of the controls.
    const float y = 680;
    ui_.box({x0 + 8, y, 284, 212}, {8, 11, 15, 200}, {58, 66, 76, 255});
    if (!infoTitle_.empty()) {
        ui_.label(infoTitle_, x0 + 18, y + 8, 20, theme::gold, Ui::Start, true);
        ui_.label(infoLine_, x0 + 18, y + 38, 15, theme::text);
        ui_.label(infoText_, x0 + 18, y + 64, 15, theme::dim);
        float next = y + 90;
        for (const std::string* line : {&infoMore_, &infoFlight_}) if (!line->empty()) { ui_.label(*line, x0 + 18, next, 14, theme::text); next += 22; }
        if (!infoNeed_.empty()) ui_.label(infoNeed_, x0 + 18, next + 4, 16, theme::red, Ui::Start, true);
        else ui_.label(pick("يسار: طلب · يمين: إلغاء", "Left: order · Right: cancel"), x0 + 18, y + 188, 13, theme::dim);
        return;
    }
    const std::pair<std::string, std::string> help[] = {
        {pick("زر يسار أو سحب", "Left click, drag"), pick("تحديد", "Select")}, {pick("زر يمين", "Right click"), pick("تحرك أو هجوم", "Move or attack")},
        base ? std::pair{pick("آلة السحب ثم يمين على بئر", "Extractor, right click a well"), pick("سحب النفط", "Draw oil")} : std::pair{pick("المسافة", "Space"), pick("مكان آخر حدث", "The last thing that happened")},
        {"A   S   R", pick("هجوم متقدم، توقف، انسحاب", "Attack-move, stop, retreat")}, {pick("العجلة، الأسهم", "Wheel, arrows"), pick("تقريب وتحريك", "Zoom and pan")},
        {"Q   E", pick("تدوير الكاميرا", "Turn the camera")}, {"Tab   H", pick("خريطة الدولة، المقر", "Country view, headquarters")}, {"F   G   N   Ctrl+1", pick("الجيش، الطيران، الأسطول، مجموعة", "Army, aircraft, fleet, group")}, {"P   B", pick("خطة بمراحل، مباني الإنتاج", "Plan in stages, all that produces")}};
    for (size_t k = 0; k < std::size(help); ++k) {
        ui_.label(help[k].first, x0 + 18, y + 8 + 22.5f * static_cast<float>(k), 14, theme::blue);
        ui_.label(help[k].second, x0 + side() - 18, y + 8 + 22.5f * static_cast<float>(k), 14, theme::dim, Ui::End);
    }
}

void Game::drawSelection() {
    const std::vector<EntityId> army = selectedUnits();
    const Building* own = selectedBuilding();
    const Unit* spyUnit = world_->unit(inspected_);
    const Building* spyBuilding = world_->building(inspected_);
    if (spyUnit && !reveal_ && !world_->sees(me_, *spyUnit)) spyUnit = nullptr;
    if (spyBuilding && !reveal_ && !world_->sees(me_, *spyBuilding)) spyBuilding = nullptr;
    const std::vector<const Building*> several = selectedBuildings();
    if (!army.empty() || !several.empty()) city_ = -1;
    if (army.empty() && several.empty() && !spyUnit && !spyBuilding) {
        inspected_ = 0;
        if (city_ >= 0) drawCity();
        return;
    }

    const Rectangle r = panelBox();
    ui_.panel(r);
    const float x = r.x + 14, y = r.y + 10, end = r.x + r.width - 12, tall = in_.touch ? 48.0f : 31.0f, low = y + (in_.touch ? 52.0f : 35.0f);
    const auto key = [&](const std::string& caption, const char* letter) { return in_.touch ? caption : caption + "  " + letter; };
    const auto one = [&](const Texture2D& icon, const std::string& name, PlayerId owner, int level, float hp, float max) {
        ui_.image(icon, {x - 4, y + 4, 124, 93});
        ui_.label(name, x + 128, y - 2, 21, theme::gold, Ui::Start, true);
        ui_.label((owner == me_ ? "" : who(owner) + "  ·  ") + text::level(level), end - (owner == me_ ? 200 : 0), y + 2, 15, owner == me_ ? theme::blue : world_->allied(owner, me_) ? theme::blue : theme::red, Ui::End);
        ui_.bar({x + 128, y + 30, 220, 9}, hp / max, health(hp / max));
        ui_.label(text::fixed(std::ceil(hp - 0.01f), 0) + "/" + text::fixed(max, 0), x + 358, y + 24, 14, theme::text);
    };

    if (!army.empty()) {
        std::array<int, kUnitTypes> n{};
        float hp = 0, max = 0;
        for (EntityId id : army) { const Unit& u = *world_->unit(id); ++n[static_cast<size_t>(u.type)]; hp += u.hp; max += world_->def(u).hp; }
        if (army.size() == 1) {
            const Unit& u = *world_->unit(army[0]);
            const UnitDef& d = world_->def(u);
            one(render_.icon(u.type), nameOf(d), me_, u.level, u.hp, d.hp);
            if (d.cargo) ui_.label(activity(u), x + 128, y + 46, 14, theme::text);
            else {
                ui_.label(figures(d.weapon, d.speed), x + 128, y + 46, 14, theme::text);
                ui_.label(activity(u), x + 128, y + (d.flies() ? 62 : 68), 14, theme::dim);
            }
            if (d.flies()) {
                const bool low = u.fuel < d.fuel * 0.25f;
                if (!d.ammo) ui_.label(pick("استطلاع", "Recon"), x + 128, y + 80, 14, theme::blue);
                else ui_.label(pick("ذخيرة ", "Ammo ") + std::to_string(static_cast<int>(u.ammo)) + "/" + std::to_string(d.ammo), x + 128, y + 80, 14, u.ammo < 1 ? theme::red : theme::gold);
                if (d.ammo) ui_.bar({x + 218, y + 88, 70, 6}, u.ammo / static_cast<float>(d.ammo), theme::gold);
                ui_.label(pick("وقود ", "Fuel ") + text::seconds(std::floor(u.fuel)), x + 300, y + 80, 14, low ? theme::red : theme::blue);
                ui_.bar({x + 378, y + 88, 62, 6}, u.fuel / d.fuel, low ? theme::red : theme::blue);
                if (!u.base) ui_.label(pick("بلا قاعدة جوية", "No air base"), x + 310, y + 62, 14, theme::red, Ui::Start, true);
            } else if (d.cargo) {
                ui_.label(pick("الحمولة ", "Load ") + text::money(u.cargo) + "/" + text::money(d.cargo) + " MC", x + 128, y + 66, 14, kOil);
                ui_.bar({x + 128, y + 90, 220, 6}, static_cast<float>(u.cargo) / static_cast<float>(d.cargo), kOil);
            } else if (d.hold) {  // what is on board
                const int left = world_->room(u);
                ui_.label(pick("على متنها ", "On board ") + std::to_string(d.hold - left) + "/" + std::to_string(d.hold), x + 316, y + 46, 14, left < d.hold ? theme::blue : theme::dim);
                float bx = x + 220;
                for (const Rider& k : u.riders) {
                    ui_.box({bx, y + 66, 26, 32}, {30, 37, 45, 255}, {80, 90, 102, 255});
                    ui_.image(render_.icon(k.type), {bx, y + 68, 26, 19.5f});
                    ui_.bar({bx + 2, y + 92, 22, 3}, k.hp / data_.at(k.type, k.level).hp, health(k.hp / data_.at(k.type, k.level).hp));
                    bx += 28;
                }
            } else if (!u.supplied) ui_.label(pick("بلا إمداد: الرصيد لا يغطي النفقات", "Out of supply: credits do not cover upkeep"), x + 220, y + 68, 14, theme::amber);
        } else {
            float cx = x;
            const float kinds = static_cast<float>(std::count_if(n.begin(), n.end(), [](int k) { return k > 0; })), step = std::min(70.0f, 436 / kinds), wide = step - 4;
            for (int t = 0; t < kUnitTypes; ++t) {
                if (!n[static_cast<size_t>(t)]) continue;
                const Rectangle c{cx, y + 2, wide, 58};
                const std::string id = "pick:" + data_.units[static_cast<size_t>(t)].id;
                const bool hover = ui_.hot(id, c);
                ui_.box(c, {30, 37, 45, 255}, hover ? theme::gold : Color{80, 90, 102, 255});
                ui_.image(render_.icon(static_cast<UnitType>(t)), {cx, y + (66 - wide) * 0.3f, wide, wide * 0.75f});
                ui_.label("×" + std::to_string(n[static_cast<size_t>(t)]), cx + wide - 5, y + 38, 15, WHITE, Ui::End, true);
                if (hover && in_.pressed(Input::Left) && !paused_)  // narrow the selection to this kind
                    std::erase_if(selected_, [&](EntityId e) { const Unit* u = world_->unit(e); return !u || static_cast<int>(u->type) != t; });
                cx += step;
            }
            ui_.bar({x, y + 70, 416, 8}, hp / max, health(hp / max));
            ui_.label(std::to_string(army.size()) + pick(" وحدة محددة", " units selected") + "  ·  " + groupLine(), x, y + 80, 14, theme::dim);
            if (const Plan* p = sharedPlan(); p && !in_.touch) ui_.label(planLine(*p), x, y + 103, 15, theme::gold, Ui::Start, true);
        }
        if (tankers().size() == army.size()) {
            // Only while one of them does something else: at work there is nothing to resume.
            if ((!mission() || mission()->sides[0].base()) && std::any_of(army.begin(), army.end(), [&](EntityId id) { return world_->unit(id)->order.type != OrderType::Haul; })) if (ui_.button("haul", machines().size() == army.size() ? pick("استئناف سحب النفط", "Resume drawing oil") : pick("استئناف نقل النفط", "Resume hauling"), {end - 186, y, 186, tall}, 16)) send(to(CommandType::Haul));
        } else if (army.size() == ships(true).size()) {
            if (ui_.button("unload", in_.touch ? pick("إنزال", "Land") : pick("إنزال القوات", "Land the troops") + "  U", {end - 186, y, in_.touch ? 90.0f : 186.0f, tall}, 16, landing_)) landing_ = true;
        } else if (ui_.button("attackmove", in_.touch ? pick("هجوم", "Attack") : pick("هجوم متقدم", "Attack-move") + "  A", {end - 186, y, in_.touch ? 90.0f : 186.0f, tall}, 16, attackMove_)) attackMove_ = true;
        const Plan* plan = sharedPlan();
        if (tankers().size() != army.size() && ui_.button("plan", in_.touch ? pick("خطة", "Plan") : (plan ? pick("تعديل الخطة", "Change the plan") : pick("خطة بمراحل", "Plan in stages")) + "  P", in_.touch ? Rectangle{end - 92, y, 92, tall} : Rectangle{end - 186, y + 70, 186, tall}, 16, plan != nullptr)) openPlan();
        if (ui_.button("stop", key(pick("توقف", "Stop"), "S"), {end - 186, low, 90, tall}, 16)) send(to(CommandType::Stop));
        const bool wing = aircraft().size() == army.size(), fleet = ships().size() == army.size();
        const Unit* boat = army.size() == 1 && data_[world_->unit(army[0])->type].hold ? world_->unit(army[0]) : nullptr;
        const bool refuge = !mission() || mission()->sides[0].base() || (!fleet && !wing && world_->has(me_, BuildingType::Repair));  // somewhere to go back to
        if (refuge && ui_.button("retreat", key(wing ? pick("هبوط", "Land") : fleet ? pick("إلى الميناء", "To port") : pick("انسحاب", "Retreat"), "R"), {end - 92, low, 92, tall}, 16)) send(to(CommandType::Retreat));
        if (!in_.touch) ui_.label(tankers().size() == army.size() ? (mission() && !mission()->sides[0].base() ? pick("زر يمين: تحرك إلى هناك", "Right click: drive there") : machines().size() == army.size() ? pick("زر يمين على بئر: اسحب منها", "Right click a well: draw oil there") : pick("زر يمين على مضخة: اعمل هناك", "Right click a pump: work there")) : wing ? pick("زر يمين على القاعدة: هبوط", "Right click the base: land") : boat ? (boat->riders.empty() ? pick("حدد قوات ثم زر يمين على السفينة", "Select troops, right click the ship") : pick("زر يمين على اليابسة: إنزال", "Right click on land: put ashore")) : pick("زر يمين على العدو: هجوم مركز  ·  مع Shift: مرحلة تالية", "Right click an enemy: focus fire  ·  with Shift: one more stage"), end, y + 107, 13, theme::dim, Ui::End);
        return;
    }
    if (several.size() > 1) {  // buildings: together they get one rally point
        std::array<int, kBuildingTypes> n{};
        int can = 0, have = 0;
        for (const Building* b : several) { ++n[static_cast<size_t>(b->type)]; can += World::gathers(data_[b->type], b->type); have += b->hasRally; }
        const float kinds = static_cast<float>(std::count_if(n.begin(), n.end(), [](int k) { return k > 0; })), step = std::min(70.0f, 436 / kinds), wide = step - 4;
        float cx = x;
        for (int t = 0; t < kBuildingTypes; ++t) {
            if (!n[static_cast<size_t>(t)]) continue;
            const Rectangle c{cx, y + 2, wide, 58};
            const bool hover = ui_.hot("pick:" + data_.buildings[static_cast<size_t>(t)].id, c);
            ui_.box(c, {30, 37, 45, 255}, hover ? theme::gold : Color{80, 90, 102, 255});
            ui_.image(render_.icon(static_cast<BuildingType>(t)), {cx, y + (66 - wide) * 0.3f, wide, wide * 0.75f});
            ui_.label("×" + std::to_string(n[static_cast<size_t>(t)]), cx + wide - 5, y + 38, 15, WHITE, Ui::End, true);
            if (hover && in_.pressed(Input::Left) && !paused_) std::erase_if(selected_, [&](EntityId e) { const Building* b = world_->building(e); return !b || static_cast<int>(b->type) != t; });
            cx += step;
        }
        ui_.label(std::to_string(several.size()) + pick(" مبانٍ محددة  ·  لها نقطة تجمع: ", " buildings selected  ·  with a rally point: ") + std::to_string(have), x, y + 68, 14, theme::text);
        if (can) ui_.label(in_.touch ? pick("نقطة واحدة تتجمع عندها وحداتها كلها", "One point where all their units gather") : pick("زر يمين على الأرض: نقطة تجمع واحدة لها كلها", "Right click the ground: one rally point for all of them"), x, y + 88, 13, theme::dim);
        if (can && ui_.button("rally", pick("نقطة التجمع", "Rally point"), {end - 186, y, 186, tall}, 16, rallying_)) rallying_ = !rallying_;
        if (have && ui_.button("norally", pick("إلغاء نقطة التجمع", "No rally point"), {end - 186, low, 186, tall}, 15)) {
            Command c; c.type = CommandType::SetRally; c.what = 1;
            for (const Building* b : several) if (b->hasRally) c.units.push_back(b->id);
            send(c);
        }
        return;
    }
    if (own) {
        const BuildingDef& d = world_->def(*own);
        one(render_.icon(own->type), nameOf(d), me_, own->level, own->hp, d.hp);
        if (!own->done()) ui_.label(pick("قيد البناء ", "Under construction ") + text::fixed(own->progress * 100, 0) + "%", x + 128, y + 48, 15, theme::blue);
        else if (own->upgrading()) {
            ui_.label(pick("تطوير إلى المستوى ", "Upgrading to level ") + std::to_string(own->level + 1) + "  ·  " + text::fixed(own->upgrade * 100, 0) + "%", x + 128, y + 46, 15, theme::blue, Ui::Start, true);
            ui_.bar({x + 128, y + 70, 220, 7}, own->upgrade, theme::blue);
            ui_.label(World::gathers(d, own->type) || own->type == BuildingType::Refinery ? pick("الإنتاج ينتظر حتى يكتمل", "Production waits until it is done") : pick("يعمل كالمعتاد أثناء التطوير", "It works as usual meanwhile"), x + 128, y + 80, 13, theme::dim);
        } else if (d.pump) {
            const int at = map_.wellAt(own->cx, own->cy);
            const Well* w = at < 0 ? nullptr : &map_.wells[static_cast<size_t>(at)];
            ui_.label(pick("النفط في الخزان ", "Oil in the tank ") + text::money(own->oil) + "/" + text::money(d.store) + " MC", x + 128, y + 46, 14, kOil);
            ui_.bar({x + 128, y + 69, 220, 6}, static_cast<float>(own->oil) / static_cast<float>(d.store), kOil);
            const float rate = static_cast<float>(d.pump) / kCredit * (w ? w->yield : 1) * world_->player(me_).powerFactor();
            ui_.label((w ? text::field(map_.fields[static_cast<size_t>(w->field)]) + "  ·  " : "") + pick("يضخ +", "Pumps +") + text::fixed(rate) + pick(" في الثانية", " per second"), x + 128, y + 79, 14, theme::dim);
        } else if (own->type == BuildingType::Refinery && own->queue.empty()) {
            int fleet = 0, rigs = 0;
            for (const Unit& u : world_->units()) if (u.alive && u.owner == me_ && world_->def(u).cargo) ++(data_[u.type].pump ? rigs : fleet);
            ui_.label(pick("آلات السحب: ", "Extractors: ") + std::to_string(rigs) + pick("  ·  الصهاريج: ", "  ·  Tankers: ") + std::to_string(fleet) + pick("  ·  المضخات: ", "  ·  Pumps: ") + std::to_string(world_->count(me_, BuildingType::OilPump, false)), x + 128, y + 46, 15, theme::text);
            ui_.label(pick("باعت حتى الآن ", "Sold so far ") + text::money(world_->player(me_).stats.oilSold) + " MC", x + 128, y + 68, 14, kOil);
        } else if (d.pads) {  // one box for each parking place; a click selects the aircraft
            float bx = x + 128;
            const auto box = [&](const Texture2D* icon, float part, bool here, Color edge) {
                const Rectangle c{bx, y + 46, 52, 46};
                ui_.box(c, {30, 37, 45, 255}, edge);
                if (icon) ui_.image(*icon, {c.x, c.y, 52, 39}, here ? WHITE : Color{150, 170, 200, 110});
                if (part >= 0) ui_.bar({c.x + 3, c.y + 38, 46, 5}, part, part >= 0.999f ? theme::green : theme::blue);
                bx += 56;
                return c;
            };
            EntityId chosen = 0;
            for (const Unit& u : world_->units()) {
                if (!u.alive || u.base != own->id) continue;
                const UnitDef& k = world_->def(u);
                const std::string id = "pad:" + std::to_string(u.pad);
                const bool hover = ui_.hot(id, {bx, y + 46, 52, 46}), here = u.flight == Flight::Parked;
                box(&render_.icon(u.type), here ? std::min(u.fuel / k.fuel, k.ammo ? u.ammo / static_cast<float>(k.ammo) : 1.0f) : -1, here, hover ? theme::gold : Color{80, 90, 102, 255});
                if (hover && in_.pressed(Input::Left) && !paused_) chosen = u.id;
            }
            for (size_t q = 0; q < own->queue.size(); ++q) box(&render_.icon(own->queue[q].type), own->queue[q].progress, false, static_cast<int>(q) >= d.lines ? Color{80, 90, 102, 255} : theme::blue);
            const int left = world_->freePads(*own);
            for (int i = 0; i < left; ++i) box(nullptr, -1, false, {52, 58, 66, 255});
            ui_.label(pick("خالية ", "Free ") + std::to_string(std::max(0, left)), bx + 6, y + 48, 14, left > 0 ? theme::text : theme::amber);
            ui_.label(pick("من ", "of ") + std::to_string(d.pads), bx + 6, y + 68, 14, theme::dim);
            if (chosen) { selected_ = {chosen}; greet(); }
        } else if (own->type == BuildingType::Barracks || own->type == BuildingType::Factory || own->type == BuildingType::Shipyard || !own->queue.empty()) {
            if (own->queue.empty()) ui_.label(in_.touch ? pick("جاهز للإنتاج", "Ready") : d.coast ? pick("جاهز. نقطة التجمع على البحر", "Ready. Its rally point lies at sea") : pick("جاهز للإنتاج", "Ready"), x + 128, y + 48, 14, theme::dim);
            for (size_t q = 0; q < own->queue.size(); ++q) {
                const Rectangle c{x + 128 + 56 * static_cast<float>(q), y + 46, 52, 46};
                const bool works = static_cast<int>(q) < d.lines;
                ui_.box(c, {30, 37, 45, 255}, works ? theme::blue : Color{80, 90, 102, 255});
                ui_.image(render_.icon(own->queue[q].type), {c.x, c.y, 52, 39});
                if (works) ui_.bar({c.x + 3, c.y + 38, 46, 5}, own->queue[q].progress, theme::blue);
            }
        } else ui_.label(d.weapon.armed() ? figures(d.weapon, 0) : text::about(own->type), x + 128, y + 48, 14, theme::text);
        const bool hurt = own->done() && own->hp < d.hp, gathers = own->done() && World::gathers(d, own->type), rally = in_.touch && gathers;
        if (gathers && !in_.touch) {
            if (ui_.button("producers", own->hasRally ? pick("المصانع", "All") + "  B" : pick("كل مباني الإنتاج", "All that produce") + "  B", {end - 186, y + 70, own->hasRally ? 90.0f : 186.0f, tall}, 15)) { pickProducers(); return; }
            if (own->hasRally && ui_.button("norally", pick("إلغاء التجمع", "No rally"), {end - 92, y + 70, 92, tall}, 14)) { Command c; c.type = CommandType::SetRally; c.target = own->id; c.what = 1; send(c); }
            ui_.label(pick("زر يمين على الأرض: نقطة التجمع  ·  Shift ونقرة: مبنى آخر معه", "Right click the ground: rally point  ·  Shift and click: one more building"), end, y + 107, 13, theme::dim, Ui::End);
        }
        const bool sells = own->type != BuildingType::Hq, rises = own->done() && own->level < world_->player(me_).tech;
        if (rally && ui_.button("rally", rises ? pick("التجمع", "Rally") : pick("نقطة التجمع", "Rally point"), {end - (rises ? 92 : 186), y, rises ? 92.0f : 186.0f, tall}, 16, rallying_)) rallying_ = !rallying_;
        if (rises) {
            const Rectangle at{end - 186, y, rally ? 90.0f : 186.0f, tall};
            const std::string to = std::to_string(own->level + 1), price = text::money(data_.upgradeCost(own->type, own->level + 1));
            const bool hit = ui_.button("upgrade", own->upgrading() ? (rally ? pick("إلغاء", "Cancel") : pick("إلغاء التطوير", "Cancel upgrade")) : rally ? pick("تطوير ", "Upgrade ") + to : pick("تطوير ", "Upgrade ") + to + "  ·  " + price, at, 16, own->upgrading() || upgradeArmed_ == own->id);
            if (upgradeArmed_ != own->id) upgradeArmed_ = 0;
            const bool first = hit && in_.touch && !own->upgrading() && !upgradeArmed_;
            if (hit && !first) { upgrade(*own, own->upgrading()); upgradeArmed_ = 0; }
            if (first) upgradeArmed_ = own->id;
            if (!own->upgrading() && (in_.touch ? upgradeArmed_ == own->id : ui_.over(at))) drawUpgrade(*own, r);
        } else if (own->done()) ui_.label(pick("أعلى مستوى", "Highest level"), end - (rally ? 93 : 93), y + 6 + (rally ? -40.0f : 0.0f), 16, theme::gold, Ui::Centre, true);
        if (hurt && ui_.button("repair", own->repairing ? (sells ? pick("إيقاف", "Stop") : pick("إيقاف الإصلاح", "Stop repairs")) : pick("إصلاح", "Repair"), {end - 186, low, sells ? 90.0f : 186.0f, tall}, 16, own->repairing)) {
            Command c; c.type = CommandType::Repair; c.target = own->id; send(c);
        }
        if (sells) {
            const std::string worth = text::money(static_cast<Money>(static_cast<float>(data_.at(own->type, own->paidLevel).cost) * 0.5f * own->hp / d.hp));
            if (ui_.button("sell", sellArmed_ ? pick("تأكيد البيع", "Confirm sale") : pick("بيع  +", "Sell  +") + worth, {end - (hurt ? 92 : 186), low, hurt ? 92.0f : 186.0f, tall}, hurt ? 14.0f : 16.0f, sellArmed_)) {
                if (sellArmed_) { Command c; c.type = CommandType::Sell; c.target = own->id; send(c); sellArmed_ = false; selected_.clear(); }
                else sellArmed_ = true;
            }
        }
        return;
    }
    if (spyUnit) {
        const UnitDef& d = world_->def(*spyUnit);
        one(render_.icon(spyUnit->type), nameOf(d), spyUnit->owner, spyUnit->level, spyUnit->hp, d.hp);
        ui_.label(figures(d.weapon, d.speed), x + 128, y + 48, 14, theme::text);
    } else {
        const BuildingDef& d = world_->def(*spyBuilding);
        one(render_.icon(spyBuilding->type), nameOf(d), spyBuilding->owner, spyBuilding->level, spyBuilding->hp, d.hp);
        ui_.label(text::about(spyBuilding->type), x + 128, y + 48, 14, theme::text);
    }
}

void Game::drawMessages(float dt) {
    const float x = (in_.touch ? kColumn : 0) + 12;
    float y = kTop + 14;
    newsBox_ = {x, y, 0, 0};
    // On a phone long ones are broken, so that they end before the box in the other corner.
    const float room = in_.touch ? ui_.w() - side() - x - 46 - (mission() ? goalsBox_.width : line_ ? playersBox_.width : 0) : 4000;
    size_t skip = in_.touch && messages_.size() > 3 ? messages_.size() - 3 : 0;
    for (Message& m : messages_) {
        if (!halted()) m.age += dt;
        if (skip) { --skip; continue; }
        const float a = std::clamp((9 - m.age) / 1.5f, 0.0f, 1.0f);
        const std::vector<std::string> lines = in_.touch ? ui_.lines(m.text, 17, room, true) : std::vector<std::string>{m.text};
        float w = 0;
        for (const std::string& l : lines) w = std::max(w, ui_.width(l, 17, true));
        const float h = 27 + 23 * static_cast<float>(lines.size() - 1);
        DrawRectangleRec(ui_.px({x, y, w + 24, h}), fade({8, 11, 15, 190}, a));
        DrawRectangleRec(ui_.px({x, y, 3, h}), fade(m.color, a));
        for (size_t i = 0; i < lines.size(); ++i) ui_.label(lines[i], x + 14, y + 1 + 23 * static_cast<float>(i), 17, fade(m.color, a), Ui::Start, true);
        y += h + 4;
        newsBox_ = {x, newsBox_.y, std::max(newsBox_.width, w + 24), y - newsBox_.y};
    }
    std::erase_if(messages_, [](const Message& m) { return m.age > 9; });
    if (in_.keyDown(KEY_F3)) ui_.label(text::fixed(1000 / frameMs_, 0) + " fps  " + text::fixed(frameMs_) + " ms", 16, ui_.h() - 30, 15, theme::dim);
}

Game::Exit Game::drawMenus() {
    if (!paused_ && !world_->over()) { giveUp_ = goingUp_ = false; return Exit::None; }
    if (line_ && world_->over()) return drawOnlineEnd();
    if (line_) return drawOnlineMenu();
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {4, 7, 11, 150});
    const float cx = ui_.w() / 2;
    if (world_->over() && mission()) return drawMissionEnd();
    if (world_->over()) {
        const bool won = world_->winner() == me_;
        const float top = in_.touch ? (ui_.h() - 500) / 2 : 190;
        ui_.panel({cx - 330, top, 660, 500});
        ui_.label(won ? pick("انتصار", "VICTORY") : pick("هزيمة", "DEFEAT"), cx, top + 16, 56, won ? theme::gold : theme::red, Ui::Centre, true);
        ui_.label(won ? pick("دُمّر مقر قيادة القوة القرمزية", "The Crimson Force headquarters is destroyed") : pick("سقط مقر قيادتك", "Your headquarters has fallen"), cx, top + 94, 19, theme::text, Ui::Centre);
        const PlayerStats &a = world_->player(me_).stats, &b = world_->player(1).stats;
        const std::tuple<std::string, int, int> rows[] = {
            {pick("وحدات أُنتجت", "Units built"), a.unitsBuilt, b.unitsBuilt}, {pick("وحدات خُسرت", "Units lost"), a.unitsLost, b.unitsLost},
            {pick("مبانٍ اكتملت", "Buildings completed"), a.buildingsBuilt, b.buildingsBuilt}, {pick("مبانٍ خُسرت", "Buildings lost"), a.buildingsLost, b.buildingsLost},
            {pick("مدن سُيطر عليها", "Cities taken"), a.sitesTaken, b.sitesTaken}, {pick("نفط بيع (MC)", "Oil sold (MC)"), static_cast<int>(a.oilSold / kCredit), static_cast<int>(b.oilSold / kCredit)}};
        ui_.label(text::force(0), cx + 60, top + 140, 16, theme::green, Ui::Centre, true);
        ui_.label(text::force(1), cx + 210, top + 140, 16, theme::red, Ui::Centre, true);
        float y = top + 170;
        for (const auto& [name, mine, theirs] : rows) {
            ui_.label(name, cx - 280, y, 18, theme::dim);
            ui_.label(text::number(mine), cx + 60, y, 19, theme::text, Ui::Centre, true);
            ui_.label(text::number(theirs), cx + 210, y, 19, theme::text, Ui::Centre, true);
            y += 33;
        }
        ui_.label(pick("مدة المعركة ", "Battle time ") + text::clock(world_->seconds()), cx, y + 6, 17, theme::dim, Ui::Centre);
        if (ui_.button("again", pick("معركة جديدة", "New battle"), {cx - 280, top + 426, 270, 48}, 20)) return Exit::Again;
        if (ui_.button("tomenu", pick("القائمة الرئيسية", "Main menu"), {cx + 10, top + 426, 270, 48}, 20)) return Exit::Menu;
        return Exit::None;
    }
    if (mission() && !in_.touch) {
        const float x = cx + 206;
        ui_.panel({x, 146, 420, goalsHeight_ * 1.12f + 74});
        ui_.label(pick(mission()->nameAr, mission()->nameEn), x + 20, 158, 24, theme::gold, Ui::Start, true);
        goalsHeight_ = drawGoals(x + 20, 202, 380, 16);
    }
    const float top = in_.touch ? (ui_.h() - 588) / 2 : 121, step = in_.touch ? 47.5f : 49;
    ui_.panel({cx - 190, top, 380, in_.touch ? 588.0f : 615.0f});
    ui_.label(pick("إيقاف مؤقت", "Paused"), cx, top + (in_.touch ? 4 : 12), 32, theme::gold, Ui::Centre, true);
    float y = top + (in_.touch ? 56 : 68);
    const auto place = [&] { const Rectangle r{cx - 160, y, 320, step - 6}; y += step; return r; };
    const auto row = [&](const char* name, const std::string& caption) { return ui_.button(name, caption, place(), 19); };
    if (row("resume", pick("متابعة المعركة", "Resume"))) paused_ = false;
    if (row("save", pick("حفظ المعركة", "Save the battle") + (in_.touch ? "" : "  F5"))) { save(false); paused_ = false; }
    if (files_.exists()) { if (row("load", pick("تحميل آخر حفظ", "Load the last save") + (in_.touch ? "" : "  F9"))) { loadNewest(); return Exit::None; } }
    else ui_.label(pick("لا توجد معركة محفوظة", "There is no saved battle"), cx, place().y + 10, 17, theme::dim, Ui::Centre);
    const bool a = ui_.slider("effects", pick("المؤثرات", "Effects"), place(), audio_.effects), b = ui_.slider("alerts", pick("التنبيهات", "Alerts"), place(), audio_.alerts), c = ui_.slider("music", pick("الموسيقى", "Music"), place(), audio_.music);
    bool changed = (a || b || c) && in_.pressed(Input::Left);
    const Rectangle two = place();
    if (cameraButton({two.x, two.y, 126, two.height})) changed = true;
    const std::string notices[] = {pick("الاشتباكات", "Battles"), pick("المهم فقط", "Major only"), pick("بلا نوافذ", "No popups")};
    if (ui_.button("reports:mode", notices[reportsMode], {two.x + 130, two.y, 102, two.height}, 15)) {
        reportsMode = (reportsMode + 1) % 3;
        std::erase_if(reports_, [](const Report& r) { return r.what == News::Attack && !presentation::show(reportsMode, r.severity); });
        changed = true;
    }
    if (ui_.button("language", pick("English", "العربية"), {two.x + 236, two.y, 84, two.height}, 18)) { text::lang = text::lang == text::Lang::Ar ? text::Lang::En : text::Lang::Ar; ui_.rtl = text::lang == text::Lang::Ar; changed = true; }
    if (row("reports:interval", pick("تكرار الإنذار كل ", "Repeat alarm every ") + std::to_string(alertInterval) + pick(" ث", " s"))) {
        alertInterval = alertInterval == 15 ? 30 : alertInterval == 30 ? 60 : 15;
        changed = true;
    }
    if (pictureRow(place())) changed = true;
    if (row("restart", mission() ? pick("بدء المهمة من جديد", "Restart the mission") : pick("بدء المعركة من جديد", "Restart the battle"))) return Exit::Again;
    if (row("tomenu", pick("القائمة الرئيسية", "Main menu"))) { save(true); return Exit::Menu; }
    if (changed || in_.released(Input::Left)) keepSettings();
    return Exit::None;
}

// ---------------------------------------------------------------- scripts

bool Game::locate(const std::string& where, Vector2& out) const {
    char kind[32] = {}, name[32] = {};
    float a = 0, b = 0;
    if (std::sscanf(where.c_str(), "hq %f %f", &a, &b) == 2) { const Building* h = hq(me_); if (!h) return false; out = screen(h->pos + Vec2{a, b}); return true; }
    if (std::sscanf(where.c_str(), "cell %f %f", &a, &b) == 2) { out = screen({a, b}); return true; }
    if (std::sscanf(where.c_str(), "%31s %31s", kind, name) != 2) return false;
    const std::string k = kind, n = name;
    if (k == "site") { const Site* s = map_.site(n); if (!s) return false; out = screen(s->pos); return true; }
    if (k == "map") { const Site* s = map_.site(n); const Rectangle p = in_.widgets["minimap"]; if (!s) return false; out = {p.x + s->pos.x / static_cast<float>(map_.w) * p.width, p.y + s->pos.y / static_cast<float>(map_.h) * p.height}; return true; }
    if (k == "well") {  // the free one nearest to the camera, or "well <field>"
        const Well* best = nullptr;
        const Vec2 eye{rig_.target.x, rig_.target.z};
        for (const Well& w : map_.wells) if (wellState(w) == WellState::Free && (n == "near" || map_.fields[static_cast<size_t>(w.field)].id == n) && (!best || distance(w.pos(), eye) < distance(best->pos(), eye))) best = &w;
        if (best) out = screen(best->pos());
        return best != nullptr;
    }
    if (k == "goal") for (size_t i = 0; mission() && i < mission()->goals.size(); ++i) if (mission()->goals[i].id == n && !world_->goalPlaces(i).empty()) { out = screen(world_->goalPlaces(i)[0]); return true; }
    if (k == "own") for (const Building& x : world_->buildings()) if (x.alive && x.owner == me_ && data_[x.type].id == n) { out = screen(x.pos); return true; }
    if (k == "unit") for (const Unit& x : world_->units()) if (x.alive && x.owner == me_ && data_[x.type].id == n) { out = screen(x, 0.18f); return true; }
    if (k == "enemy") {  // the one nearest to the camera
        const Unit* best = nullptr;
        const Vec2 eye{rig_.target.x, rig_.target.z};
        for (const Unit& x : world_->units()) if (x.alive && x.owner != me_ && world_->sees(me_, x) && (n == "any" || data_[x.type].id == n) && (!best || distance(x.pos, eye) < distance(best->pos, eye))) best = &x;
        if (best) { out = screen(*best, 0.18f); return true; }
    }
    if (k == "enemy") for (const Building& x : world_->buildings()) if (x.alive && x.owner != me_ && world_->sees(me_, x) && data_[x.type].id == n) { out = screen(x.pos); return true; }
    return false;
}

bool Game::compare(double have, const std::string& op, double want) {
    return op == "==" ? std::fabs(have - want) < 1e-6 : op == ">" ? have > want : op == "<" ? have < want : op == ">=" ? have >= want : op == "<=" ? have <= want : false;
}

double Game::metric(const std::string& n) const {
    const Player& me = world_->player(me_);
    if (n == "facilityLevel") return levels_ && facilities_ && render_.preview().id ? facilityLevel_ : 0;
    if (n == "facilityType") return facilities_ ? int(facility_) : -1;
    if (n == "inspecting") return levels_ && arsenal_ && inspecting_;
    if (n == "previewSpin") return spin_;
    if (n == "previewLevel") return levels_ && arsenal_ && render_.preview().id ? choiceLevel_ : 0;
    if (n == "landmarks") return render_.landmarkCount();
    if (n == "ceremony") return render_.ceremony;
    if (n == "money") return static_cast<double>(me.ledger.balance()) / kCredit;
    if (n == "units") return unitCount(me_);
    if (n == "enemies") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && world_->foe(me_, u.owner) && world_->sees(me_, u); return c; }
    if (n == "selected") return static_cast<double>(selected_.size());
    if (n == "sites") return siteCount(me_);
    if (n == "tech") return me.tech;
    if (n == "level") { if (const Building* b = selectedBuilding()) return b->level; const auto ids = selectedUnits(); return ids.empty() ? 0 : world_->unit(ids[0])->level; }  // of what is selected
    if (n == "upgrading") { int c = 0; for (const Building& b : world_->buildings()) c += b.alive && b.owner == me_ && b.upgrading(); return c; }
    if (n == "levels") return levels_;  // the window is open
    if (n == "city") return city_;            // the window of a city is open: its number
    if (n == "ready") return city_ >= 0 ? static_cast<double>(world_->siteStates()[static_cast<size_t>(city_)].ready) : -1;
    if (n.rfind("ready:", 0) == 0) { const Site* s = map_.site(n.substr(6)); return s ? static_cast<double>(world_->siteStates()[static_cast<size_t>(s - map_.sites.data())].ready) : -1; }
    if (n == "harmed") { int c = 0; for (size_t i = 0; i < map_.sites.size(); ++i) c += world_->siteStates()[i].owner == me_ && world_->siteStates()[i].ready < 0.7f; return c; }  // own cities in a poor state
    if (n == "allowed") return placing_ && placeResult_ == Result::Ok;                          // the building may stand here
    if (n == "levelling") return placing_ ? static_cast<double>(world_->cost(*placing_, placeX_, placeY_, world_->player(me_).tech) - data_.at(*placing_, world_->player(me_).tech).cost) / kCredit : 0;
    if (n == "queue") { size_t c = 0; for (const Building& b : world_->buildings()) if (b.alive && b.owner == me_) c += b.queue.size(); return static_cast<double>(c); }
    if (n == "moving") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner == me_ && u.order.type != OrderType::Idle; return c; }
    if (n == "rally") { int c = 0; for (const Building& b : world_->buildings()) c += b.alive && b.owner == me_ && b.hasRally; return c; }
    if (n == "buildings") return static_cast<double>(selectedBuildings().size());  // selected ones
    if (n == "draft") return draft_ ? static_cast<double>(draft_->stages.size()) : -1;
    if (n == "plans") return static_cast<double>(world_->plans().size());
    if (n == "planned") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner == me_ && u.plan; return c; }
    if (n == "stage" || n == "stages") { for (const Plan& p : world_->plans()) if (p.owner == me_) return n == "stage" ? p.now + 1 : static_cast<double>(p.stages.size()); return 0; }  // of the first plan
    if (n == "paused") return paused_;
    if (n == "reportsMode") return reportsMode;
    if (n == "alarmInterval") return alertInterval;
    if (n == "reports") return static_cast<double>(reports_.size());
    if (n == "attackers") return reports_.empty() ? 0 : reports_[0].strength;
    if (n == "live") return glanced_;           // the window has a picture
    if (n == "shot") return shot_ ? static_cast<double>(shot_->what) : -1;
    if (n == "camera") return cinema;
    if (n == "attacking") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner == me_ && u.order.type == OrderType::AttackMove; return c; }
    if (n == "placing") return placing_.has_value();
    if (n == "over") return world_->over();
    if (n == "won") return won();
    if (n == "online") return online();
    if (n == "me") return me_;
    if (n == "players") return static_cast<double>(world_->playerCount());
    if (n == "standing") { int c = 0; for (PlayerId p = 0; p < world_->playerCount(); ++p) c += !world_->player(p).defeated; return c; }
    if (n == "allies") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner != me_ && world_->allied(u.owner, me_); return c; }
    if (n == "speed") return static_cast<double>(speed_);
    if (n == "distance") return static_cast<double>(rig_.distance);
    if (n == "camx") return static_cast<double>(rig_.target.x);
    if (n == "camy") return static_cast<double>(rig_.target.z);
    if (n == "yaw") return static_cast<double>(rig_.yaw);
    if (n == "seconds") return static_cast<double>(world_->seconds());
    if (n == "rich") return render_.rich();
    if (n == "ms") return static_cast<double>(frameMs_);
    if (n == "share") return static_cast<double>(render_.share);
    if (n == "effects") return audio_.effects;
    if (n == "music") return audio_.music;
    if (n == "alerts") return audio_.alerts;
    if (n == "attackwarnings") return audio_.count("alarm") + audio_.count("siren");
    if (n.rfind("sound:", 0) == 0) return audio_.count(n.substr(6));
    if (n == "oil") return static_cast<double>(me.oilPerSecond) / kCredit;
    if (n == "oilsold") return static_cast<double>(me.stats.oilSold) / kCredit;
    if (n == "hauling") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner == me_ && u.order.type == OrderType::Haul; return c; }
    if (n.rfind("sentto:", 0) == 0) { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner == me_ && u.well >= 0 && map_.fields[static_cast<size_t>(map_.wells[static_cast<size_t>(u.well)].field)].id == n.substr(7); return c; }
    if (n == "pumping") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner == me_ && world_->pumping(u); return c; }
    if (n == "aloft" || n == "parked" || n == "enemyair") { int c = 0; for (const Unit& u : world_->units()) c += u.alive && (n == "enemyair" ? u.owner != me_ && u.aloft() && world_->sees(me_, u) : u.owner == me_ && (n == "aloft" ? u.aloft() : u.flight == Flight::Parked)); return c; }
    if (n == "ammo") { double c = 0; for (EntityId id : aircraft()) c += static_cast<double>(world_->unit(id)->ammo); return c; }  // of the selected aircraft
    if (n == "riders") { size_t c = 0; for (const Unit& u : world_->units()) if (u.alive && u.owner == me_) c += u.riders.size(); return static_cast<double>(c); }
    if (n == "fleet") return static_cast<double>(ships().size());  // selected ships
    if (n == "killed") return world_->player(1).stats.unitsLost;
    if (n == "razed") return world_->player(1).stats.buildingsLost;
    if (n == "arabic") return text::lang == text::Lang::Ar;
    if (n == "stars") return world_->stars();
    if (n == "progress") return files_.progress().total();
    if (n == "ending") return mission() ? static_cast<double>(world_->progress().ending) : -1;  // 1 won, 2 base lost, 3 force lost, 4 goal failed, 5 time up
    if (n == "goals") return goalsOpen_;
    if (n == "gliding") return glide_.has_value();
    if (n == "rewards") return static_cast<double>(me.ledger.total(LedgerReason::Reward)) / kCredit;
    if (n == "mission") { for (size_t i = 0; mission() && i < campaign_.missions.size(); ++i) if (&campaign_.missions[i] == mission()) return static_cast<double>(i + 1); return 0; }
    if (n.rfind("goal:", 0) == 0) { for (size_t i = 0; mission() && i < mission()->goals.size(); ++i) if (mission()->goals[i].id == n.substr(5)) return static_cast<double>(world_->progress().goals[i].status); return -1; }  // 0 hidden, 1 open, 2 done, 3 failed
    for (int t = 0; t < kBuildingTypes; ++t) if ("done:" + data_.buildings[static_cast<size_t>(t)].id == n) return world_->count(me_, static_cast<BuildingType>(t), false);
    for (int t = 0; t < kBuildingTypes; ++t) if (data_.buildings[static_cast<size_t>(t)].id == n) return world_->count(me_, static_cast<BuildingType>(t), true);
    for (int t = 0; t < kUnitTypes; ++t) if (data_.units[static_cast<size_t>(t)].id == n) { int c = 0; for (const Unit& u : world_->units()) c += u.alive && u.owner == me_ && static_cast<int>(u.type) == t; return c; }
    return -999;
}

void Game::command(const std::string& verb, const std::vector<std::string>& a) {
    const auto num = [&](size_t i, double fallback) { return i < a.size() ? std::atof(a[i].c_str()) : fallback; };
    if (verb == "cinema") cinema = static_cast<int>(num(0, 2));
    else if (verb == "film") { shot_ = Shot{static_cast<News>(num(0, 2)), {rig_.target.x, rig_.target.z}, "", "", static_cast<float>(num(1, 0))}; shotEye_ = shotRig(); }  // film <kind> [direction]: for pictures only, what the camera looks at
    else if (verb == "watchnews") { for (int i = 0; i < num(0, 60) * kTicksPerSecond && !world_->over() && static_cast<double>(metric(a.size() > 1 ? a[1] : "reports")) < num(2, 1); ++i) { render_.settle(); tick(); } }  // watchnews <seconds> [metric least]: runs until it is so
    else if (verb == "homecity" && !a.empty() && map_.site(a[0])) homeCity_ = a[0];  // where the next battle begins
    else if (verb == "level" && !line_) world_->grant(me_, static_cast<int>(num(0, 2)));  // level <1-7>: scripts about later weapons begin there
    else if (verb == "graphics") render_.wanted = !a.empty() && a[0] != "light";
    else if (verb == "share") render_.share = std::clamp(static_cast<float>(num(0, 1)), 0.2f, 1.0f);  // how finely the world is drawn
    else if (verb == "sim") simulate(static_cast<float>(num(0, 1)));
    else if (verb == "look") {  // look <site or x y> [distance]: for screenshots only
        const Site* s = a.empty() ? nullptr : map_.site(a[0]);
        if (!a.empty() && a[0] == "hq") { if (const Building* b = hq(me_)) lookAt(b->pos); }
        else if (!a.empty() && a[0] == "enemyhq") { if (const Building* b = hq(1)) lookAt(b->pos); }
        else if (!a.empty() && a[0] == "own") { for (const Building& b : world_->buildings()) if (a.size() > 1 && b.alive && b.owner == me_ && data_[b.type].id == a[1]) { lookAt(b.pos); break; } }
        else if (!a.empty() && a[0] == "unit") { for (const Unit& u : world_->units()) if (a.size() > 1 && u.alive && u.owner == me_ && data_[u.type].id == a[1]) { lookAt(u.pos); break; } }
        else if (!a.empty() && a[0] == "goal") { for (size_t i = 0; mission() && a.size() > 1 && i < mission()->goals.size(); ++i) if (mission()->goals[i].id == a[1] && !world_->goalPlaces(i).empty()) lookAt(world_->goalPlaces(i)[0]); }
        else if (s) lookAt(s->pos);
        else if (!a.empty() && map_.field(a[0])) lookAt(map_.field(a[0])->pos);
        else lookAt({static_cast<float>(num(0, 0)), static_cast<float>(num(1, 0))});
        const size_t next = !a.empty() && (a[0] == "own" || a[0] == "goal") ? 2 : s || (!a.empty() && (a[0] == "hq" || a[0] == "enemyhq" || map_.field(a[0]))) ? 1 : 2;
        want_ = rig_.distance = static_cast<float>(num(next, 34));
        rig_.target.y = render_.ground({rig_.target.x, rig_.target.z});
        country_ = false;
    } else if (verb == "chase") {  // chase <unit type> [distance owner]: look at an aircraft where it flies
        for (const Unit& u : world_->units())
            if (u.alive && !a.empty() && data_[u.type].id == a[0] && u.owner == static_cast<PlayerId>(num(2, 0)) && (u.flight != Flight::Parked)) {
                lookAt(u.pos);
                want_ = rig_.distance = static_cast<float>(num(1, 12));
                rig_.target.y = render_.unitHeight(u, alpha_);
                country_ = false;
                break;
            }
    } else if (verb == "orbit") { rig_.yaw = static_cast<float>(num(0, 0)); rig_.tilt = static_cast<float>(num(1, 0)); }
    else if (verb == "exhibit" && a.size() >= 4) {  // exhibit building|unit|town <number> <dx> <dy> [yaw owner damage done level]
        Renderer::Exhibit x;
        (a[0] == "building" ? x.building : a[0] == "unit" ? x.unit : x.town) = static_cast<int>(num(1, 0));
        if (x.building >= kBuildingTypes || x.unit >= kUnitTypes) return;
        x.pos = Vec2{rig_.target.x, rig_.target.z} + Vec2{static_cast<float>(num(2, 0)), static_cast<float>(num(3, 0))};
        x.yaw = static_cast<float>(num(4, 0)); x.owner = static_cast<PlayerId>(num(5, 0)); x.damage = static_cast<float>(num(6, 0)); x.done = static_cast<float>(num(7, 1)); x.level = std::clamp(static_cast<int>(num(8, 1)), 1, kLevels);
        render_.exhibits.push_back(x);
    } else if (verb == "clear") render_.exhibits.clear();
    else if (verb == "cue") audio_.play(static_cast<synth::Cue>(num(0, 0)), 1, static_cast<float>(num(1, 0.5)));  // cue <number> <pan>
    else if (verb == "pilot" && !a.empty() && a[0] == "off") pilot_.reset();
    else if (verb == "pilot") pilot_ = std::make_unique<AiPlayer>(me_, a.empty() || a[0] == "hard" ? Difficulty::Hard : Difficulty::Normal, 99);
    else if (verb == "battle") {  // run until shots are exchanged in sight, then look there
        for (int i = 0; i < num(0, 600) * kTicksPerSecond && !world_->over(); ++i) {
            render_.settle();
            tick();
            for (const Event& e : world_->events()) {
                if (e.type != EventType::Shot) continue;
                int near[2] = {0, 0};
                // Include both ends of a visible engagement. A ranged volley may begin
                // well outside the opposing formation, especially with the new launchers.
                if (!reveal_ && world_->vision(me_, e.pos) != 2 && world_->vision(me_, e.to) != 2) continue;
                for (const Unit& u : world_->units()) {
                    if (!u.alive || (u.owner != me_ && !reveal_ && !world_->sees(me_, u))) continue;
                    if (std::min(distance(u.pos, e.pos), distance(u.pos, e.to)) < 9) ++near[u.owner == me_ ? 0 : 1];
                }
                if (std::min(near[0], near[1]) < num(1, 6)) continue;
                lookAt((e.pos + e.to) * 0.5f);
                want_ = rig_.distance = static_cast<float>(num(2, 22));
                rig_.target.y = render_.ground({rig_.target.x, rig_.target.z});
                return;
            }
        }
        std::printf("SCRIPT: no battle was seen\n");
        ++failures;
    } else if (verb == "strike") {  // strike <seconds> <distance> <warhead number>: run until such a shot is fired from or at an aircraft, or by a ship (-1: until an aircraft is shot down), then look there
        for (int i = 0; i < num(0, 600) * kTicksPerSecond && !world_->over(); ++i) {
            render_.settle();
            tick();
            for (const Event& e : world_->events()) {
                const bool fall = num(2, 6) < 0;
                if (e.type != (fall ? EventType::UnitDied : EventType::Shot) || (std::max(e.high, e.low) < 1 && num(2, 6) < 7) || (!fall && e.warhead != static_cast<Warhead>(num(2, 6))) || (!reveal_ && world_->vision(me_, e.pos) < 2)) continue;
                lookAt(fall ? e.pos : (e.pos + e.to) * 0.5f);
                want_ = rig_.distance = static_cast<float>(num(1, 22));
                rig_.target.y = render_.ground({rig_.target.x, rig_.target.z}) + std::max(e.high, e.low) * 0.4f;
                return;
            }
        }
        std::printf("SCRIPT: no such shot was seen\n");
        ++failures;
    } else if (verb == "texts") failures += longTexts(campaign_);
    else if (verb == "opening") openingView();
    else if (verb == "reveal") reveal_ = num(0, 1) != 0;
    else if (verb == "print") { for (const std::string& n : a) std::printf("%s=%.2f ", n.c_str(), metric(n)); std::printf("\n"); }
    else if (verb == "expect" && a.size() == 3) {  // expect <metric> <op> <value>
        const double have = metric(a[0]), want = std::atof(a[2].c_str());
        const bool ok = compare(have, a[1], want);
        std::printf("%s expect %s %s %s (is %.2f)\n", ok ? "ok  " : "FAIL", a[0].c_str(), a[1].c_str(), a[2].c_str(), have);
        failures += !ok;
    } else { std::printf("SCRIPT: unknown command '%s'\n", verb.c_str()); ++failures; }
}
