// What happens far from the player's eyes: a small window with a live picture of a place that is attacked, and an event
// camera that shows the great moments for a few seconds. Both only show what the player's side can see anyway. The
// battle never waits for them, any key or click ends a shot, and none begins while the player is giving orders.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "Game.h"
#include "raymath.h"
#include "rlgl.h"

using namespace gc;
using text::pick;

namespace {
template <class T> std::string nameOf(const T& t) { return pick(t.nameAr, t.nameEn); }
constexpr float kReach = 11;  // an attack or battle is what happens within so many cells
Color fade(Color c, float a) { c.a = static_cast<unsigned char>(static_cast<float>(c.a) * std::clamp(a, 0.0f, 1.0f)); return c; }
float smooth(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }
}  // namespace

// ---------------------------------------------------------------- places and forces

std::string Game::placeOf(Vec2 at) const {
    const Site* near = nullptr;
    for (const Site& s : map_.sites) if (!near || distance(s.pos, at) < distance(near->pos, at)) near = &s;
    if (!near) return "";
    return (distance(near->pos, at) < near->radius() + 9 ? pick("منطقة ", "the area of ") : pick("موقعًا قرب ", "a position near ")) + nameOf(*near);
}

void Game::size(Report& r) const {
    r.seen = {};
    Vec2 centre{};
    PlayerId foe = kNeutral;
    for (const Unit& u : world_->units()) {
        const UnitDef& d = data_[u.type];
        if (!u.alive || !world_->foe(me_, u.owner) || !d.weapon.armed() || distance(u.pos, r.at) > kReach || (!reveal_ && !world_->sees(me_, u))) continue;
        centre = centre + u.pos;
        foe = u.owner;
        ++r.seen[d.floats() ? Fleet : d.hovers() ? Rotors : d.flies() ? Jets : u.type == UnitType::Artillery || u.type == UnitType::Rockets || u.type == UnitType::Lance ? Guns : u.type == UnitType::AntiTank || u.type == UnitType::AntiAir ? Rockets
                 : d.armor == Armor::Heavy || u.type == UnitType::LightTank ? Tanks : d.move == MoveClass::Foot ? Foot : Wheels];
    }
    r.strength = 0;
    for (int n : r.seen) r.strength += n;
    const Vec2 offset = r.strength ? centre * (1.f / static_cast<float>(r.strength)) - r.at : Vec2{};
    r.bearing = length(offset) < 1 ? pick("غير محدد", "Unclear") :
        std::abs(offset.x) > std::abs(offset.y) ? (offset.x > 0 ? pick("شرق", "East") : pick("غرب", "West")) :
        (offset.y > 0 ? pick("جنوب", "South") : pick("شمال", "North"));
    r.severity = presentation::threat(r.strength, r.base, r.hq);
    const int armour = r.seen[Tanks] + r.seen[Wheels], sky = r.seen[Rotors] + r.seen[Jets], men = r.seen[Foot] + r.seen[Rockets];
    const auto most = [&](int n) { return n * 5 >= r.strength * 3; };
    const std::string place = placeOf(r.at);
    r.title = !r.strength ? pick("قصف من مصدر غير مرئي على ", "Fire from out of sight on ") + place
        : most(armour) ? pick("قوات مدرعة معادية تهاجم ", "Enemy armour attacks ") + place
        : most(sky) ? pick("غارة جوية معادية على ", "Enemy air raid on ") + place
        : most(r.seen[Fleet]) ? pick("سفن معادية تقصف ", "Enemy warships shell ") + place
        : most(r.seen[Guns]) ? pick("مدفعية معادية تقصف ", "Enemy artillery shells ") + place
        : most(men) ? pick("قوات مشاة معادية تهاجم ", "Enemy infantry attacks ") + place
        : pick("قوات معادية مشتركة تهاجم ", "A mixed enemy force attacks ") + place;
    if (line_ && foe != kNeutral) r.title += "  ·  " + who(foe);

    const std::string names[kForces] = {pick("مشاة", "infantry"), pick("وحدات صاروخية", "missile units"), pick("مدرعات", "armoured vehicles"), pick("دبابات", "tanks"), pick("مدفعية", "artillery"), pick("مروحيات", "helicopters"), pick("طائرات", "aircraft"), pick("سفن", "warships")};
    std::vector<std::string> list;
    for (size_t k : {size_t{Tanks}, size_t{Wheels}, size_t{Rockets}, size_t{Guns}, size_t{Jets}, size_t{Rotors}, size_t{Fleet}, size_t{Foot}}) if (r.seen[k] && list.size() < 3) list.push_back(names[k]);
    // What of the player's stands there.
    const Building* hit = nullptr;
    for (const Building& b : world_->buildings()) if (b.alive && b.owner == me_ && distance(b.pos, r.at) < 8 && (!hit || distance(b.pos, r.at) < distance(hit->pos, r.at))) hit = &b;
    const std::string where = !hit ? pick("قرب قواتك", "near your forces")
        : hit->type == BuildingType::Refinery || hit->type == BuildingType::OilPump ? pick("قرب المنشآت النفطية", "near the oil works")
        : hit->type == BuildingType::Hq ? pick("قرب مقر القيادة", "near your headquarters") : pick("بالقرب من المنشآت العسكرية", "near the military installations");
    r.text = "";
    for (size_t i = 0; i < list.size(); ++i) r.text += (i == 0 ? "" : i + 1 == list.size() ? pick(" و", " and ") : pick("، ", ", ")) + list[i];
    r.text = list.empty() ? pick("لا يُرى المهاجم. الإصابات ", "The attacker is out of sight. Hits ") + where : pick("تم رصد ", "Sighted: ") + r.text + " " + where;
}

// ---------------------------------------------------------------- when to show what

bool Game::looking(Vec2 at) const {
    return !country_ && rig_.distance < kTactical && distance({rig_.target.x, rig_.target.z}, at) < 4 + rig_.distance * 0.35f;
}

bool Game::calm() const {
    return time_ - lastDeed_ > 2 && !draft_ && !placing_ && !attackMove_ && !landing_ && !rallying_ && !boxing_ && !dragging_ && !panning_ && !paused_ && !glide_ && !world_->over() && !world_->player(me_).defeated;
}

int Game::defenders(Vec2 at) const {
    int n = 0;
    for (const Unit& u : world_->units()) n += u.alive && u.owner == me_ && distance(u.pos, at) < kReach;
    return n;
}

// Of all who fight around a place, and what stands there.
Vec2 Game::middle(Vec2 at) const {
    Vec2 own, foes;
    float n = 0, m = 0;
    for (const Unit& u : world_->units()) {
        if (!u.alive || distance(u.pos, at) > kReach) continue;
        if (u.owner == me_) { own = own + u.pos; ++n; }
        else if (world_->foe(me_, u.owner) && (reveal_ || world_->sees(me_, u))) { foes = foes + u.pos; ++m; }
    }
    for (const Building& b : world_->buildings()) if (b.alive && b.owner == me_ && distance(b.pos, at) < kReach) { own = own + b.pos * 2; n += 2; }
    own = n > 0 ? own * (1 / n) : at;
    return m > 0 ? (own + foes * (1 / m)) * 0.5f : own;
}

void Game::attacked(const Event& e) {
    const float now = world_->seconds();
    if (reportsMode == 2) return;
    const Building* b = world_->building(e.id);
    const bool hq = b && b->type == BuildingType::Hq;
    for (Report& r : reports_)
        if (r.what == News::Attack && distance(r.at, e.pos) < kReach + 3) {
            r.last = now;
            if (hq) { r.hq = true; r.victim = nameOf(data_[b->type]); r.severity = 3; }
            r.base = r.base || isBuildingId(e.id);
            return;
        }
    if (looking(e.pos)) return;  // the player sees it
    for (const auto& [at, until] : shunned_) if (now < until && distance(at, e.pos) < 2 * kReach) return;
    if (!isBuildingId(e.id)) {  // a scout or two in trouble are worth a message, not a window
        const Unit* hit = world_->unit(e.id);
        if ((!hit || !data_[hit->type].hold) && defenders(e.pos) < 3) return;
    }
    Report r;
    r.hq = hq;
    if (b) r.victim = nameOf(data_[b->type]);
    else if (const Unit* u = world_->unit(e.id)) r.victim = nameOf(data_[u->type]);
    r.at = middle(e.pos);
    r.began = r.last = now;
    r.yaw = static_cast<float>(e.id % 628) / 100;
    r.base = isBuildingId(e.id);
    size(r);
    if (!presentation::show(reportsMode, r.severity)) return;
    reports_.insert(reports_.begin(), r);
    if (reports_.size() > 3) reports_.pop_back();
    glanceAge_ = 1;
}

void Game::cover(News what, Vec2 at, const std::string& title, const std::string& text, bool great) {
    const float now = world_->seconds();
    if (cinema == 0 || shot_ || looking(at) || world_->over()) return;
    for (const auto& [p, until] : covered_) if (now < until && distance(p, at) < 2 * kReach) return;
    const bool full = cinema == 2 && great && calm() && now - lastShot_ > wait_;
    if (!full && (what == News::Assault || now - lastSmall_ < 20)) return;  // an attack has its window already
    covered_.push_back({at, now + 120});
    lastSmall_ = now;
    const float yaw = static_cast<float>(world_->now() % 628) / 100;
    if (full) {
        if (in_.scripted()) std::printf("  [%d:%02d] SHOT %d %s\n", static_cast<int>(now) / 60, static_cast<int>(now) % 60, static_cast<int>(what), title.c_str());
        shot_ = Shot{what, at, title, text, yaw};
        shotEye_ = shotRig();
        lastShot_ = now;
        wait_ = 60;
        return;
    }
    Report r;
    r.what = what;
    r.at = at;
    r.title = title;
    r.text = text;
    r.began = r.last = now;
    r.yaw = yaw;
    reports_.insert(reports_.begin(), r);
    if (reports_.size() > 3) reports_.pop_back();
    glanceAge_ = 1;
}

void Game::watchNews(const Event& e) {
    const bool mine = e.owner == me_, foe = world_->foe(me_, e.owner), seen = reveal_ || world_->vision(me_, e.pos) == 2;
    switch (e.type) {
    case EventType::UnderAttack: if (mine) attacked(e); break;
    case EventType::SiteTaken: {
        const Site& s = map_.sites[e.what];
        if (s.tier > 2) break;
        if (mine) cover(News::City, s.pos, nameOf(s) + pick(" تحت سيطرتك", " is yours"), pick("القوات تدخل المدينة", "Your forces enter the city"), s.tier == 1);
        else if (owners_[e.what] == me_) cover(News::CityLost, s.pos, pick("سقطت ", "Lost: ") + nameOf(s), pick("العدو يسيطر على المدينة", "The enemy holds the city"), s.tier == 1);
        break;
    }
    case EventType::BuildingDestroyed: {
        const BuildingType t = static_cast<BuildingType>(e.what);
        if (t == BuildingType::Turret || t == BuildingType::Power || t == BuildingType::OilPump || t == BuildingType::Repair || (!mine && !(foe && seen))) break;
        cover(mine ? News::Lost : News::Razed, e.pos, (mine ? pick("دُمّرت منشأة لك: ", "Your facility is destroyed: ") : pick("دُمّرت منشأة معادية: ", "Enemy facility destroyed: ")) + nameOf(data_[t]), pick("في ", "In ") + placeOf(e.pos));
        break;
    }
    case EventType::Shot:
        if (e.warhead == Warhead::Bomb && seen) {
            const Unit* u = world_->unit(e.id);
            if (u && (u->owner == me_ || world_->foe(me_, u->owner))) cover(News::Raid, e.to, u->owner == me_ ? pick("قاذفاتك فوق الهدف", "Your bombers are over the target") : pick("قاذفات معادية تلقي حمولتها", "Enemy bombers drop their load"), pick("في ", "In ") + placeOf(e.to));
        }
        break;
    case EventType::Reinforced: cover(News::Arrival, e.pos, pick("وصول قوة جديدة", "A new force arrives"), pick("تعزيزات في ", "Reinforcements in ") + placeOf(e.pos)); break;
    case EventType::Landed: if (mine) cover(News::Arrival, e.pos, pick("قواتك تنزل على الساحل", "Your troops go ashore"), pick("في ", "In ") + placeOf(e.pos)); break;
    default: break;
    }
}

void Game::watchField() {
    const float now = world_->seconds();
    std::erase_if(shunned_, [&](const auto& s) { return now >= s.second; });
    std::erase_if(covered_, [&](const auto& s) { return now >= s.second; });
    for (Report& r : reports_) {
        if (r.what != News::Attack || now - r.last > 6) continue;  // afterwards it keeps telling what was seen
        const Report old = r;
        r.at = r.at + (middle(r.at) - r.at) * 0.3f;  // it follows the fight
        size(r);
        if (r.strength == 0 && old.strength > 0) { r.seen = old.seen; r.strength = old.strength; r.title = old.title; r.text = old.text; r.severity = std::max(r.severity, old.severity); }
        const Site* city = nullptr;
        for (const Site& s : map_.sites) if (s.tier == 1 && distance(s.pos, r.at) < s.radius() + 6) city = &s;
        if (r.big || r.strength < (city ? 5 : 8) || (!r.base && defenders(r.at) < 5)) continue;
        r.big = true;
        cover(News::Assault, r.at, city && r.base ? pick("هجوم على ", "Attack on ") + nameOf(*city) : pick("هجوم كبير", "Major attack"), r.title);
        if (shot_) return;
    }
    if (cinema == 0 || fighting_ < 0.5f || now - lastSmall_ < 20) return;
    // A great battle: many of both sides close to each other.
    for (const Unit& u : world_->units()) {
        if (!u.alive || u.owner != me_ || !u.target || !data_[u.type].weapon.armed()) continue;
        int own = 0, foes = 0;
        for (const Unit& v : world_->units()) {
            if (!v.alive || !data_[v.type].weapon.armed() || distance(v.pos, u.pos) > kReach) continue;
            if (world_->foe(me_, v.owner)) foes += reveal_ || world_->sees(me_, v); else own += v.owner == me_ || world_->allied(me_, v.owner);
        }
        if (own + foes < 16 || std::min(own, foes) < 6) continue;
        cover(News::Battle, middle(u.pos), pick("معركة كبرى", "A great battle"), pick("في ", "In ") + placeOf(u.pos) + "  ·  " + std::to_string(own) + pick(" ضد ", " against ") + std::to_string(foes));
        return;
    }
}

// ---------------------------------------------------------------- the camera

CameraRig Game::framed(Vec2 at, float dist, float yaw, float pitch) const {
    CameraRig r;
    r.target = {at.x, render_.ground(at) + 0.4f, at.y};
    r.distance = dist;
    r.yaw = yaw;
    r.lowest = 0.3f;
    for (; pitch < 1.3f; pitch += 0.07f) {
        r.tilt = pitch - 0.86f;
        const Camera3D c = r.camera();
        bool clear = true;
        for (float t = 0.25f; t <= 1.01f && clear; t += 0.15f) {
            const Vector3 p = Vector3Lerp(c.target, c.position, t);
            clear = render_.ground({p.x, p.z}) + 0.5f < p.y;
        }
        if (clear) break;
    }
    return r;
}

// Low and turning around a fight, high above a city or an air raid, coming closer to what arrives or burns.
CameraRig Game::shotRig() const {
    const float t = shot_->age / shot_->life, e = smooth(t);
    switch (shot_->what) {
    case News::Raid: case News::City: case News::CityLost: return framed(shot_->at, 25 - 6 * e, shot_->yaw + 0.5f * t, 0.85f - 0.2f * e);
    case News::Arrival: return framed(shot_->at, 17 - 5 * e, shot_->yaw + 0.25f * t, 0.5f);
    case News::Finale: return framed(shot_->at, 11 + 15 * e, shot_->yaw + 1.1f * t, 0.42f + 0.2f * e);
    case News::Lost: case News::Razed: return framed(shot_->at, 12 + 5 * e, shot_->yaw + 0.45f * t, 0.48f + 0.15f * e);
    default: return framed(shot_->at, 17 - 4 * e, shot_->yaw + 0.55f * t, 0.46f);
    }
}

void Game::markSides(Vec2 at) {
    for (const Unit& u : world_->units()) {
        if (!u.alive || u.aloft() || distance(u.pos, at) > kReach + 4 || (!reveal_ && !world_->sees(me_, u))) continue;
        const bool foe = world_->foe(me_, u.owner);
        if (foe || u.owner == me_ || world_->allied(me_, u.owner)) render_.ring(render_.unitPos(u, alpha_), data_[u.type].radius + 0.14f, foe ? Color{255, 84, 66, 190} : Color{104, 222, 140, 170}, 0.045f);
    }
}

// Before the picture is drawn: old news goes, and a shot moves on or ends.
void Game::updateNews(float dt) {
    bool deed = in_.wheel != 0 || in_.fingers > 0 || in_.tapped;
    for (const Input::Button b : {Input::Left, Input::Right, Input::Middle}) deed = deed || in_.down(b) || in_.pressed(b);
    if (!in_.scripted() && GetKeyPressed()) deed = true;
    for (const int k : {KEY_ESCAPE, KEY_SPACE, KEY_ENTER, KEY_A, KEY_S, KEY_P, KEY_F, KEY_W, KEY_D, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_TAB, KEY_H}) deed = deed || in_.keyDown(k);
    if (deed) lastDeed_ = time_;
    if (world_->over() && (!shot_ || shot_->what != News::Finale)) { shot_.reset(); reports_.clear(); render_.unwatch(); return; }
    if (shot_) {
        shot_->age += dt;
        if ((deed && shot_->age > (shot_->what == News::Finale ? 1.0f : 0.15f)) || shot_->age >= shot_->life) {
            if (shot_->age < shot_->life * 0.6f) wait_ = 120;  // not wanted now: the next one comes later
            shot_.reset();
            lastShot_ = world_->seconds();
        } else shotEye_ = shotRig();
        return;
    }
    const float now = world_->seconds();
    std::erase_if(reports_, [&](Report& r) {
        if (looking(r.at)) r.looked += dt; else r.looked = 0;
        if (r.looked > 2.5f) return true;
        return now - r.last > (r.what == News::Attack ? 25.0f : 9.0f);  // it waits for a player who is far away
    });
}

// The live picture in the window: about twenty times a second, half as often on a phone, and only while it is open.
void Game::glanceAtNews(float dt) {
    if (reports_.empty() || shot_ || glide_ || paused_) { render_.unwatch(); if (reports_.empty()) glanced_ = false; return; }
    glanceAge_ += dt;
    if (glanceAge_ < (in_.touch ? 0.1f : 0.05f)) return;
    glanceAge_ = 0;
    const Report& r = reports_[0];
    const float age = static_cast<float>(time_);
    const CameraRig rig = framed(r.at, 15 + 2 * std::sin(age * 0.23f), r.yaw + age * 0.05f, 0.62f);
    glanced_ = render_.glance(*world_, rig, alpha_, me_, reveal_, in_.touch ? 320 : 448, in_.touch ? 180 : 252, [&] { markSides(r.at); });
}

// ---------------------------------------------------------------- on the screen

void Game::drawReports() {
    reportBox_ = {};
    if (reports_.empty()) return;
    const Report r = reports_[0];
    const bool small = in_.touch, bad = r.what == News::Attack || r.what == News::CityLost || r.what == News::Lost;
    const float wide = small ? 230 : 312, picture = (wide - 12) * 9 / 16, letters = small ? 14 : 16;
    const std::vector<std::string> title = ui_.lines(r.title, letters, wide - 20, true), text = ui_.lines(r.text, letters - 2, wide - 20);
    const float line = letters + 7, more = small ? 30 : 26;
    const float words = line * static_cast<float>(title.size()) + (line - 3) * static_cast<float>(small ? 0 : text.size());
    const float actions = r.what == News::Attack ? 60.f : 0.f;
    const float high = 30 + actions + picture + words + 14 + more * static_cast<float>(reports_.size() - 1);
    const float x = small ? kColumn + 10 : 10, y = small ? panelBox().y - high - 8 : ui_.h() - high - 10;
    const Color tone = bad ? theme::red : theme::gold;
    const float blink = bad && world_->seconds() - r.last < 6 ? 0.55f + 0.45f * std::sin(static_cast<float>(time_) * 6) : 1;
    reportBox_ = {x, y, wide, high};
    touchBoxes_.push_back(ui_.px(reportBox_));
    ui_.capture(reportBox_);
    ui_.panel(reportBox_);
    DrawRectangleRec(ui_.px({x + 2, y + 2, wide - 4, 24}), fade(tone, 0.22f * blink));
    ui_.label(r.what == News::Attack ? pick("تحذير", "WARNING") : pick("خبر من الميدان", "FROM THE FIELD"), x + 12, y + 3, 16, fade(tone, 0.4f + 0.6f * blink), Ui::Start, true);
    ui_.label(text::fixed(std::max(0.0f, world_->seconds() - r.last), 0) + pick(" ث", " s"), x + wide - 40, y + 4, 14, theme::dim, Ui::End);

    const Rectangle frame{x + 6, y + 30, wide - 12, picture}, p = ui_.px(frame);
    if (glanced_) {
        const Texture2D& t = render_.glanced();
        DrawRectangleRec(p, BLACK);
        rlDrawRenderBatchActive();
        rlDisableColorBlend();  // smoke leaves holes in the picture's own transparency
        DrawTexturePro(t, {0, 0, static_cast<float>(t.width), -static_cast<float>(t.height)}, p, {0, 0}, 0, WHITE);
        rlDrawRenderBatchActive();
        rlEnableColorBlend();
    } else DrawRectangleRec(p, {14, 18, 24, 255});
    // The attackers by kind, on the lower edge of the picture.
    constexpr UnitType faces[kForces] = {UnitType::Rifle, UnitType::AntiTank, UnitType::Ifv, UnitType::Mbt, UnitType::Artillery, UnitType::Helicopter, UnitType::Fighter, UnitType::Destroyer};
    float ix = x + 10;
    const float side = small ? 26 : 32;
    if (r.what == News::Attack)
        for (size_t i = 0; i < kForces; ++i) {
            if (!r.seen[i] || ix + side + 26 > x + wide - 8) continue;
            const std::string n = "×" + std::to_string(r.seen[i]);
            DrawRectangleRec(ui_.px({ix, y + 30 + picture - side - 4, side + 26, side}), {96, 20, 14, 215});
            ui_.image(render_.icon(faces[i]), {ix, y + 30 + picture - side - 4, side, side});
            ui_.label(n, ix + side + 2, y + 30 + picture - side / 2 - 14, 14, theme::text, Ui::Start, true);
            ix += side + 30;
        }
    DrawRectangleLinesEx(p, std::max(1.0f, ui_.scale()), fade(tone, 0.5f + 0.5f * blink));
    float ty = y + 34 + picture;
    for (const std::string& l : title) { ui_.label(l, x + 10, ty, letters, theme::text, Ui::Start, true); ty += line; }
    if (!small) for (const std::string& l : text) { ui_.label(l, x + 10, ty, letters - 2, theme::dim, Ui::Start); ty += line - 3; }

    if (r.what == News::Attack) {
        const bool quiet = world_->seconds() - r.last > 6;
        const std::string level = quiet ? pick("هدوء", "Quiet") : r.responding ? pick("دعم", "Sent") :
            r.severity == 3 ? pick("حرج", "Critical") : r.severity == 2 ? pick("خطر", "High") : pick("محدود", "Low");
        ui_.label(level + " · " + r.bearing + " · " + r.victim, x + 9, ty, small ? 11 : 14, quiet ? theme::dim : theme::gold);
        ty += 23;
        const float bw = (wide - 20) / 3;
        const auto button = [&](int n, const char* id, const std::string& label) {
            return ui_.button(id, label, {x + 6 + (bw + 4) * static_cast<float>(n), ty, bw, 32}, small ? 13 : 15);
        };
        const bool select = button(0, "report:select", pick("تحديد", "Select"));
        const bool defend = button(1, "report:defend", pick("نجدة", "Assist"));
        if (select || defend) {
            Command order;
            order.type = CommandType::AttackMove;
            order.pos = r.at;
            for (const Unit& u : world_->units()) {
                if (presentation::reserve(u, data_[u.type], me_, r.at)) order.units.push_back(u.id);
                if (order.units.size() == 24) break;
            }
            if (order.units.empty()) say(pick("لا توجد قوات احتياط قريبة", "No idle troops nearby"), theme::amber);
            else if (select) { selected_.clear(); selected_.insert(order.units.begin(), order.units.end()); greet(); }
            else { send(order); reports_.front().responding = true; }
            return;
        }
        if (button(2, "report:map", pick("الخريطة", "Map"))) { if (!country_) toggleCountry(); return; }
    }

    const Rectangle close{x + wide - 30, y + 1, 28, 26};
    if (ui_.button("report:close", "×", close, 17)) {
        shunned_.push_back({r.at, world_->seconds() + 45});
        reports_.erase(reports_.begin());
        glanced_ = false;
        glanceAge_ = 1;
        return;
    }
    ui_.hot("report", frame);
    if (ui_.clicked({x, y + 27, wide, high - 27 - actions - more * static_cast<float>(reports_.size() - 1)})) {
        goTo(r.at);
        reports_.erase(reports_.begin());
        glanced_ = false;
        glanceAge_ = 1;
        return;
    }
    // Other places under attack: a click brings one of them into the window.
    float ry = y + high - 6 - more * static_cast<float>(reports_.size() - 1);
    for (size_t i = 1; i < reports_.size(); ++i, ry += more) {
        const Rectangle row{x + 6, ry, wide - 12, more - 3};
        const bool on = ui_.hot("report:" + std::to_string(i), row);
        ui_.box(row, on ? Color{40, 50, 62, 255} : Color{20, 26, 33, 255}, fade(reports_[i].what == News::Attack ? theme::red : theme::gold, 0.5f));
        std::string s = reports_[i].title;
        if (ui_.width(s, 13) > wide - 28) s = ui_.lines(s, 13, wide - 40).front() + " …";
        ui_.label(s, x + 14, ry + 2, 13, theme::text);
        if (ui_.clicked(row)) { std::rotate(reports_.begin(), reports_.begin() + static_cast<std::ptrdiff_t>(i), reports_.begin() + static_cast<std::ptrdiff_t>(i) + 1); glanceAge_ = 1; break; }
    }
}

void Game::drawShot() {
    const Shot& s = *shot_;
    const float w = ui_.w(), h = ui_.h(), in = smooth(s.age / 0.35f), out = smooth((s.life - s.age) / 0.3f), show = std::min(in, out);
    const float bar = (in_.touch ? 58.0f : 88.0f) * show;
    const bool bad = s.what == News::Assault || s.what == News::CityLost || s.what == News::Lost || (s.what == News::Finale && !s.good);
    DrawRectangleRec(ui_.px({0, 0, w, h}), fade(BLACK, 1 - std::min(smooth(s.age / 0.22f), smooth((s.life - s.age) / 0.2f))));
    DrawRectangleRec(ui_.px({0, 0, w, bar}), BLACK);
    DrawRectangleRec(ui_.px({0, h - bar, w, bar}), BLACK);
    ui_.capture({0, 0, w, h});
    const float big = (in_.touch ? 24.0f : 32.0f) * (s.what == News::Finale ? 1.3f : 1.0f);
    ui_.label(s.title, w / 2, in_.touch ? 12 : 22, big, fade(bad ? theme::red : theme::gold, show), Ui::Centre, true);
    ui_.label(s.text, w / 2, h - (in_.touch ? 46 : 70), in_.touch ? 16 : 20, fade(theme::text, show), Ui::Centre, s.what == News::Finale);
    ui_.label(in_.touch ? pick("المس الشاشة للتخطي", "Touch to skip") : pick("أي زر للتخطي", "Any key to skip"), w - 20, h - 26, 14, fade(theme::dim, show), Ui::End);
    DrawRectangleRec(ui_.px({0, h - 3, w * s.age / s.life, 3}), fade(theme::gold, 0.7f * show));
}

bool Game::cameraButton(Rectangle r) {
    const std::string words[] = {pick("اللقطات: لا", "Event cam: off"), pick("اللقطات: نافذة", "Event cam: small"), pick("اللقطات: كاملة", "Event cam: full")};
    if (!ui_.button("camera", words[std::clamp(cinema, 0, 2)], r, 14)) return false;
    cinema = (cinema + 2) % 3;
    return true;
}
