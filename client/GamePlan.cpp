// Plans of several stages: preparing them on the map, changing them while they are carried out, and showing how far a
// group has come. The battle itself carries them out (core/src/Plan.cpp); here they are only drawn up and sent.
#include <algorithm>
#include <cmath>
#include "Game.h"
#include "raymath.h"

using namespace gc;
using text::pick;

namespace {
Color fade(Color c, float a) { c.a = static_cast<unsigned char>(static_cast<float>(c.a) * std::clamp(a, 0.0f, 1.0f)); return c; }
constexpr Color kGo{104, 222, 140, 255}, kStrike{244, 96, 80, 255}, kGuard{96, 172, 244, 255}, kLook{244, 196, 88, 255};
Color toneOf(StageType t) { return t == StageType::Attack ? kStrike : t == StageType::Defend ? kGuard : t == StageType::Recon ? kLook : kGo; }
std::string wordOf(StageType t) {
    switch (t) {
    case StageType::Attack: return pick("هجوم", "Attack");
    case StageType::Defend: return pick("دفاع", "Defend");
    case StageType::Recon: return pick("استطلاع", "Recon");
    default: return pick("تحرك", "Move");
    }
}
std::string timeOf(int tens) { return tens < 6 ? std::to_string(tens * 10) + pick(" ث", " s") : std::to_string(tens / 6) + pick(" د", " min"); }
}  // namespace

// The plan all of the selected units share, if there is one.
const Plan* Game::sharedPlan() const {
    const std::vector<EntityId> ids = planners();
    if (ids.empty()) return nullptr;
    const uint16_t id = world_->unit(ids[0])->plan;
    for (EntityId u : ids) if (world_->unit(u)->plan != id) return nullptr;
    return world_->plan(id);
}

std::vector<EntityId> Game::planners() const {
    std::vector<EntityId> v = selectedUnits();
    std::erase_if(v, [&](EntityId id) { return data_[world_->unit(id)->type].cargo > 0; });
    return v;
}

void Game::openPlan() {
    if (planners().empty()) return;
    draft_.emplace();
    draft_->units = planners();
    attackMove_ = landing_ = rallying_ = boxing_ = false;
    if (const Plan* p = sharedPlan()) {
        draft_->stages = p->stages;
        draft_->home = p->home;
        draft_->from = p->now;
        draft_->pick = std::min<int>(p->now, static_cast<int>(p->stages.size()) - 1);
    }
}

void Game::addStage(Vec2 at, EntityId enemy) {
    Draft& d = *draft_;
    if (d.stages.size() >= static_cast<size_t>(World::kStagesMax)) { say(pick("الخطة ممتلئة: عشر مراحل هي الحد الأقصى", "The plan is full: ten stages at most"), theme::red); return; }
    Stage s;
    s.type = d.tool;
    s.pos = at;
    s.clear = s.type == StageType::Attack;
    s.hold = s.type == StageType::Defend ? 3 : 0;
    if (enemy && s.type == StageType::Attack) {
        s.target = enemy;
        if (const Unit* u = world_->unit(enemy)) s.pos = u->pos;
        if (const Building* b = world_->building(enemy)) s.pos = b->pos;
    }
    d.stages.push_back(s);
    d.pick = static_cast<int>(d.stages.size()) - 1;
    audio_.play(synth::Cue::Click);
    pulses_.push_back({s.pos, toneOf(s.type), 0});
}

void Game::sendPlan() {
    Command c;
    c.type = CommandType::SetPlan;
    c.units = draft_->units;
    c.stages = draft_->stages;
    c.what = draft_->home;
    c.cx = draft_->from;
    const Result r = world_->execute(me_, c);
    fail(r);
    if (r != Result::Ok) return;
    confirm(synth::Cue::Mission);
    say(draft_->from ? pick("عُدّلت الخطة، والتنفيذ مستمر", "The plan is changed and goes on") : pick("بدأ تنفيذ الخطة", "The plan is under way"), theme::green);
    draft_.reset();
}

// Shift and a right click: one more stage behind what the group is doing now.
void Game::quickStage(Vec2 at, EntityId enemy, bool attack) {
    Command c;
    c.type = CommandType::SetPlan;
    c.units = planners();
    if (c.units.empty()) return;
    if (const Plan* p = sharedPlan()) {
        c.stages = p->stages;
        c.what = p->home;
        c.cx = p->now;
    } else if (const Order& o = world_->unit(c.units[0])->order; o.type == OrderType::Move || o.type == OrderType::AttackMove || o.type == OrderType::Attack) {
        Stage s;
        s.type = o.type == OrderType::Move ? StageType::Move : StageType::Attack;
        s.pos = o.goal;
        s.target = o.type == OrderType::Attack ? o.target : 0;
        c.stages.push_back(s);
    }
    if (c.stages.size() >= static_cast<size_t>(World::kStagesMax)) { say(pick("الخطة ممتلئة: عشر مراحل هي الحد الأقصى", "The plan is full: ten stages at most"), theme::red); return; }
    Stage s;
    s.type = enemy || attack ? StageType::Attack : StageType::Move;
    s.pos = at;
    s.target = enemy;
    c.stages.push_back(s);
    carryOut(c, at, toneOf(s.type));
}

Rectangle Game::planBox() const {
    const Rectangle r = panelBox();
    const float high = in_.touch ? 172 : 190;
    return {r.x, ui_.h() - high - 8, r.width, high};
}

// The board on which a plan is drawn up. It takes the place of the selection.
void Game::drawPlanner() {
    Draft& d = *draft_;
    std::erase_if(d.units, [&](EntityId id) { return !world_->unit(id); });
    if (d.units.empty()) { draft_.reset(); return; }
    if (const Plan* p = world_->plan(world_->unit(d.units[0])->plan); p && d.from < p->now && p->now <= d.stages.size()) d.from = p->now;  // it goes on meanwhile
    const Rectangle r = planBox();
    ui_.panel(r);
    const float x = r.x + 10, high = in_.touch ? 32.0f : 34.0f;
    float y = r.y + (in_.touch ? 6 : 10);
    const std::pair<StageType, const char*> tools[] = {{StageType::Move, "plan:move"}, {StageType::Attack, "plan:attack"}, {StageType::Defend, "plan:defend"}, {StageType::Recon, "plan:recon"}};
    for (int i = 0; i < 4; ++i) {
        const Rectangle b{x + 96 * static_cast<float>(i), y, 92, high};
        if (ui_.button(tools[i].second, wordOf(tools[i].first), b, 16, d.tool == tools[i].first)) d.tool = tools[i].first;
        DrawRectangleRec(ui_.px({b.x + 1, b.y + b.height - 4, b.width - 2, 3}), fade(toneOf(tools[i].first), d.tool == tools[i].first ? 1 : 0.55f));
    }
    if (ui_.button("plan:end", d.home ? pick("ثم: العودة إلى نقطة التجمع", "Then: back to the rally point") : pick("ثم: الدفاع عن آخر موقع", "Then: hold the last place"), {x + 392, y, 248, high}, 15)) d.home = !d.home;
    y += high + 6;
    if (d.stages.empty()) {
        ui_.label(pick("اختر نوع المرحلة، ثم المس مكانها على الخريطة. كرر ذلك لكل مرحلة", "Choose the kind of stage, then its place on the map. Repeat for every stage"), x + 4, y + 12, 16, theme::text);
    }
    for (size_t i = 0; i < d.stages.size(); ++i) {
        const Stage& s = d.stages[i];
        const Rectangle b{x + 64 * static_cast<float>(i), y, 60, in_.touch ? 44.0f : 46.0f};
        const std::string name = "stage:" + std::to_string(i + 1);
        const bool past = i < d.from, hover = ui_.hot(name, b);
        ui_.box(b, d.pick == static_cast<int>(i) ? Color{34, 62, 90, 255} : Color{30, 37, 45, 255}, hover ? theme::gold : d.pick == static_cast<int>(i) ? theme::blue : Color{80, 90, 102, 255});
        DrawRectangleRec(ui_.px({b.x + 1, b.y + 1, 58, 3}), fade(toneOf(s.type), past ? 0.3f : 1));
        ui_.label(std::to_string(i + 1) + " " + wordOf(s.type), b.x + 30, b.y + 6, 13, past ? theme::dim : theme::text, Ui::Centre, true);
        const std::string when = past ? pick("تمت", "done") : s.type == StageType::Attack ? (s.target ? pick("هدف", "target") : pick("تطهير", "clear")) : s.hold ? timeOf(s.hold) : s.clear ? pick("تطهير", "clear") : pick("وصول", "arrive");
        ui_.label(when, b.x + 30, b.y + 25, 12, theme::dim, Ui::Centre);
        if (hover && in_.pressed(Input::Left)) d.pick = static_cast<int>(i);
    }
    y += (in_.touch ? 44 : 46) + 6;
    d.pick = std::min(d.pick, static_cast<int>(d.stages.size()) - 1);
    if (d.pick >= static_cast<int>(d.from)) {
        Stage& s = d.stages[static_cast<size_t>(d.pick)];
        const bool end = static_cast<size_t>(d.pick) + 1 == d.stages.size() && !d.home;
        if (s.type == StageType::Attack) ui_.label(s.target ? pick("التالي بعد تدمير الهدف", "On once the target is destroyed") : pick("التالي بعد خلو المكان من العدو", "On once no enemy is left there"), x + 4, y + (high - 18) / 2, 15, theme::text);
        else if (end) ui_.label(pick("آخر مرحلة: يبقون هناك حتى أمر جديد", "The last stage: they stay until told otherwise"), x + 4, y + (high - 18) / 2, 15, theme::text);
        else {
            if (ui_.button("stage:when", s.clear ? pick("بعد خلو المكان", "Once it is clear") : pick("عند الوصول", "On arrival"), {x, y, 150, high}, 15, s.clear)) s.clear = !s.clear;
            if (ui_.button("stage:hold", s.hold ? pick("ينتظرون ", "Stay ") + timeOf(s.hold) : pick("دون انتظار", "No waiting"), {x + 154, y, 140, high}, 15, s.hold > 0)) s.hold = s.hold == 0 ? 3 : s.hold == 3 ? 6 : s.hold == 6 ? 18 : 0;
        }
        if (ui_.button("stage:drop", pick("حذف", "Remove"), {x + 298, y, 84, high}, 15)) { d.stages.erase(d.stages.begin() + d.pick); d.pick = static_cast<int>(d.stages.size()) - 1; }
    } else if (d.pick >= 0) ui_.label(pick("هذه المرحلة انتهت", "This stage is over"), x + 4, y + (high - 18) / 2, 15, theme::dim);
    const float toolsY = y + high + 6;
    if (d.pick >= static_cast<int>(d.from)) {
        const auto shift = [&](int step) {
            std::swap(d.stages[static_cast<size_t>(d.pick)], d.stages[static_cast<size_t>(d.pick + step)]);
            d.pick += step;
        };
        if (d.pick > static_cast<int>(d.from) && ui_.button("stage:earlier", pick("تقديم", "Earlier"), {x, toolsY, 86, high}, 15)) shift(-1);
        if (d.pick + 1 < static_cast<int>(d.stages.size()) && ui_.button("stage:later", pick("تأخير", "Later"), {x + 90, toolsY, 86, high}, 15)) shift(1);
        auto& limit = d.stages[static_cast<size_t>(d.pick)].timeout;
        auto& support = d.stages[static_cast<size_t>(d.pick)].support;
        if (ui_.button("stage:support", support ? pick("دعم +", "Allies +") + std::to_string(support) : pick("بلا دعم", "No wait"),
                       {x + 319, toolsY, 124, high}, 15, support > 0)) support = support == 0 ? 1 : support == 1 ? 3 : support == 3 ? 6 : 0;
        const auto minutes = std::to_string(limit ? limit : 12);
        if (ui_.button("stage:limit", pick("مهلة ", "Limit ") + minutes + pick(" د", " min"), {x + 180, toolsY, 135, high}, 15))
            limit = limit == 0 ? 1 : limit == 1 ? 3 : limit == 3 ? 6 : 0;
    }
    if (const Plan* active = sharedPlan()) {
        if (ui_.button("plan:pause", active->paused ? pick("استئناف", "Resume") : pick("تعليق", "Pause"), {x + 447, toolsY, 93, high}, 16)) {
            Command c;
            c.type = CommandType::PausePlan;
            c.target = active->id;
            c.what = !active->paused;
            send(c);
            return;
        }
        if (ui_.button("plan:stop", pick("إيقاف الخطة", "Stop plan"), {x + 544, toolsY, 96, high}, 16)) {
            Command c;
            c.type = CommandType::Stop;
            for (const Unit& u : world_->units()) if (u.alive && u.plan == active->id && u.owner == me_) c.units.push_back(u.id);
            send(c);
            draft_.reset();
            return;
        }
    }
    const bool go = !d.stages.empty() && ui_.button("plan:go", d.from ? pick("نفّذ التعديل", "Apply") : pick("ابدأ الخطة", "Start the plan"), {x + 392, y, 150, high}, 17, true);
    if (ui_.button("plan:cancel", pick("إلغاء", "Cancel"), {x + 546, y, 94, high}, 16)) { draft_.reset(); return; }
    if (go) sendPlan();
}

// Stages on the map, joined in their order: what is over is grey, what the group is at now stands out.
void Game::drawStages(const std::vector<Stage>& stages, size_t now, bool home, Vec2 back, Vec2 from) {
    const float s = ui_.scale();
    const auto point = [&](Vec2 p, Vector2& out) {
        const Vector3 at{p.x, render_.ground(p) + 0.1f, p.y};
        if (Vector3DotProduct(Vector3Subtract(at, camera_.position), Vector3Normalize(Vector3Subtract(camera_.target, camera_.position))) < 1) return false;
        out = GetWorldToScreen(at, camera_);
        return true;
    };
    const auto road = [&](Vec2 a, Vec2 b, Color c) {
        const int n = std::clamp(static_cast<int>(distance(a, b) / rig_.distance * 60), 6, 80);
        for (int i = 0; i < n; i += 2) {
            Vector2 p, q;
            if (!point(a + (b - a) * (static_cast<float>(i) / static_cast<float>(n)), p) || !point(a + (b - a) * (static_cast<float>(i + 1) / static_cast<float>(n)), q)) continue;
            DrawLineEx(p, q, 4 * s, {0, 0, 0, static_cast<unsigned char>(c.a / 2)});
            DrawLineEx(p, q, 2.2f * s, c);
        }
    };
    Vec2 last = from;
    for (size_t i = now; i < stages.size(); ++i) { road(last, stages[i].pos, fade(toneOf(stages[i].type), i == now ? 0.95f : 0.6f)); last = stages[i].pos; }
    if (home && (back.x > 0 || back.y > 0)) road(last, back, fade(kGo, 0.6f));
    for (size_t i = 0; i < stages.size(); ++i) {
        Vector2 p;
        if (!point(stages[i].pos, p)) continue;
        const Color c = i < now ? Color{120, 128, 136, 200} : toneOf(stages[i].type);
        const float r = (i == now ? 13.0f : 11.0f) * s;
        if (i == now) DrawCircleLinesV(p, r + (3 + 2 * static_cast<float>(std::sin(time_ * 4))) * s, c);
        DrawCircleV(p, r + 1.5f * s, {0, 0, 0, 210});
        DrawCircleV(p, r, {18, 24, 31, 240});
        DrawRing(p, r - 2.5f * s, r, 0, 360, 24, c);
        ui_.labelPx(std::to_string(i + 1), p.x, p.y, 15, i < now ? theme::dim : WHITE, true);
        if (rig_.distance < 200) ui_.labelPx(wordOf(stages[i].type), p.x, p.y + r + 9 * s, 13, c, true);
    }
}

void Game::drawPlans() {
    if (draft_) {
        Vec2 mid{};
        float n = 0;
        for (EntityId id : draft_->units) if (const Unit* u = world_->unit(id)) { mid = mid + u->pos; ++n; }
        if (n > 0) drawStages(draft_->stages, draft_->from, false, {}, mid * (1 / n));
        return;
    }
    std::map<uint16_t, std::pair<Vec2, float>> groups;
    for (EntityId id : selected_)
        if (const Unit* u = world_->unit(id); u && u->owner == me_ && u->plan) { auto& g = groups[u->plan]; g.first = g.first + u->pos; ++g.second; }
    for (const auto& [id, g] : groups) if (const Plan* p = world_->plan(id)) drawStages(p->stages, p->now, p->home, p->now >= p->stages.size() ? p->back : Vec2{}, g.first * (1 / g.second));
    // From the chosen buildings to where their units gather.
    const float s = ui_.scale();
    for (const Building* b : selectedBuildings()) {
        if (!b->hasRally) continue;
        const auto at = [&](Vec2 p) { return Vector3{p.x, render_.ground(p) + 0.1f, p.y}; };
        const Vector3 ahead = Vector3Normalize(Vector3Subtract(camera_.target, camera_.position));
        if (Vector3DotProduct(Vector3Subtract(at(b->pos), camera_.position), ahead) < 1 || Vector3DotProduct(Vector3Subtract(at(b->rally), camera_.position), ahead) < 1) continue;
        const Vector2 p = GetWorldToScreen(at(b->pos), camera_), q = GetWorldToScreen(at(b->rally), camera_);
        DrawLineEx(p, q, 3.5f * s, {0, 0, 0, 120});
        DrawLineEx(p, q, 1.8f * s, fade(theme::blue, 0.8f));
        DrawRectangleRec({q.x - s, q.y - 26 * s, 2.4f * s, 26 * s}, {225, 230, 236, 255});  // a flag
        DrawTriangle({q.x + 1.4f * s, q.y - 26 * s}, {q.x + 1.4f * s, q.y - 13 * s}, {q.x + 17 * s, q.y - 19.5f * s}, theme::blue);
    }
}

Game::Doing Game::doing(const Unit& u) const {
    if (u.target && u.order.type != OrderType::Move && u.order.type != OrderType::Retreat) return Doing::Fighting;
    if (u.duty == Duty::Fight) return Doing::Fighting;
    if (u.duty == Duty::Wait) return Doing::Waiting;
    if (u.order.type != OrderType::Idle) return Doing::Moving;
    return Doing::Ready;
}
Color Game::toneFor(Doing d) { return d == Doing::Fighting ? kStrike : d == Doing::Moving ? kGo : d == Doing::Waiting ? kLook : Color{150, 172, 196, 255}; }

std::string Game::groupLine() const {
    int n[4] = {};
    for (EntityId id : selectedUnits()) ++n[static_cast<int>(doing(*world_->unit(id)))];
    const std::string words[] = {pick("تتحرك ", "moving "), pick("تشتبك ", "fighting "), pick("تنتظر ", "waiting "), pick("في مواقعها ", "in place ")};
    std::string s;
    for (int i = 0; i < 4; ++i) if (n[i]) s += (s.empty() ? "" : "  ·  ") + words[i] + std::to_string(n[i]);
    return s;
}

std::string Game::planLine(const Plan& p) const {
    if (p.paused) return pick("الخطة معلّقة", "Plan paused");
    if (p.paused) return pick("الخطة معلّقة", "Plan paused");
    if (p.now >= p.stages.size()) return p.home ? pick("انتهت الخطة: العودة إلى نقطة التجمع", "Plan done: back to the rally point") : pick("انتهت الخطة: الدفاع عن الموقع", "Plan done: holding the place");
    return pick("الخطة ", "Plan ") + std::to_string(p.now + 1) + "/" + std::to_string(p.stages.size()) + ": " + wordOf(p.stages[p.now].type);
}
