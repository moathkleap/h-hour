// What a mission adds to a battle on the screen: objectives, marks, news, the opening view and the result.
// Nothing here decides anything; it shows what World::progress() says.
#include <algorithm>
#include <cmath>
#include "Game.h"
#include "raymath.h"

using namespace gc;
using text::pick;
using Status = MissionState::Status;
using Ending = MissionState::Ending;

namespace {
constexpr float kTop = 44;
Color fade(Color c, float a) { c.a = static_cast<unsigned char>(static_cast<float>(c.a) * std::clamp(a, 0.0f, 1.0f)); return c; }
const std::string& words(const Goal& g) { return pick(g.ar, g.en); }
}  // namespace

void Game::begin(const MissionDef& m, Difficulty d, uint64_t seed) {
    Setup setup;
    setup.seed = seed;
    setup.mission = &m;
    setup.level = d;
    world_ = std::make_unique<World>(data_, map_, setup);
    ai_ = std::make_unique<AiPlayer>(static_cast<PlayerId>(1), m.commander(d), seed * 2 + 2);
    difficulty_ = d;
    offline();
    enter(false);
    if (!in_.scripted()) openingView();
}

// The place the player starts from: headquarters, or the middle of the troops.
Vec2 Game::home() const {
    if (const Building* b = hq(me_)) return b->pos;
    Vec2 sum;
    float n = 0;
    for (const Unit& u : world_->units()) if (u.alive && u.owner == me_) { sum = sum + u.pos; ++n; }
    const Unit* near = nullptr;  // a real one, so that the view never opens on empty desert between two groups
    for (const Unit& u : world_->units()) if (n > 0 && u.alive && u.owner == me_ && (!near || distance(u.pos, sum * (1 / n)) < distance(near->pos, sum * (1 / n)))) near = &u;
    return near ? near->pos : Vec2{rig_.target.x, rig_.target.z};
}

// ---------------------------------------------------------------- the opening view

// From the first objective across the country to the player's own forces. The battle waits; any key or click ends it.
void Game::openingView() {
    glide_.reset();
    for (size_t i = 0; mission() && i < mission()->goals.size() && !glide_; ++i)
        for (const Vec2& p : world_->goalPlaces(i))
            if (distance(p, home()) > 18) { glide_ = Glide{p, home(), 0}; break; }
    if (glide_) { lookAt(glide_->from); want_ = rig_.distance = 30; }
}

void Game::glide(float dt) {
    constexpr float kLook = 1.6f, kFly = 3.6f;
    Glide& g = *glide_;
    g.age += dt;
    const float t = std::clamp((g.age - kLook) / kFly, 0.0f, 1.0f), e = t * t * (3 - 2 * t);
    lookAt(g.from + (g.to - g.from) * e);
    want_ = rig_.distance = 30 + 4 * e + std::sin(PI * e) * std::min(70.0f, distance(g.from, g.to) * 0.45f);
    rig_.target.y = render_.ground({rig_.target.x, rig_.target.z});
    if (t >= 1 || in_.pressed(Input::Left) || in_.pressed(Input::Right) || in_.keyPressed(KEY_ESCAPE) || in_.keyPressed(KEY_SPACE) || in_.keyPressed(KEY_ENTER)) {
        lookAt(g.to + Vec2{0, 2});
        want_ = rig_.distance = 34;
        glide_.reset();
    }
}

void Game::drawGlide() {
    const float h = 96, w = ui_.w();
    DrawRectangleRec(ui_.px({0, 0, w, h}), BLACK);
    DrawRectangleRec(ui_.px({0, ui_.h() - h, w, h}), BLACK);
    ui_.capture({0, 0, w, ui_.h()});
    const MissionDef& m = *mission();
    const float a = std::clamp(glide_->age / 0.6f, 0.0f, 1.0f);
    ui_.label(pick(m.nameAr, m.nameEn), w / 2, 20, 38, fade(theme::gold, a), Ui::Centre, true);
    ui_.label(pick(m.placeAr, m.placeEn), w / 2, ui_.h() - 72, 22, fade(theme::text, a), Ui::Centre);
    ui_.label(in_.touch ? pick("المس الشاشة للتخطي", "Touch to skip") : pick("انقر للتخطي", "Click to skip"), w - 20, ui_.h() - 34, 14, theme::dim, Ui::End);
}

// ---------------------------------------------------------------- news

void Game::missionNews(const Event& e) {
    const MissionDef& m = *mission();
    switch (e.type) {
    case EventType::GoalSet:
        say(pick("هدف جديد: ", "New objective: ") + words(m.goals[e.what]), theme::gold);
        goalsOpen_ = goalsOpen_ || in_.touch;
        goalsUntil_ = world_->seconds() + 10;
        break;
    case EventType::GoalDone: {
        const Goal& g = m.goals[e.what];
        say(pick("تحقق الهدف: ", "Objective complete: ") + words(g) + (g.reward ? "  +" + text::money(g.reward) + " MC" : ""), theme::green);
        break;
    }
    case EventType::GoalFailed: say(pick("فشل الهدف: ", "Objective failed: ") + words(m.goals[e.what]), theme::red); break;
    case EventType::Message:
        say(pick(m.cues[e.what].ar, m.cues[e.what].en), m.cues[e.what].what == Cue::What::Warn ? theme::amber : theme::blue);
        if (!messages_.empty()) messages_.back().age = -5;  // more to read than in a short note
        break;
    case EventType::Reinforced:
        say(in_.touch ? pick("وصلت تعزيزات. زر «آخر حدث» ينقلك إليها", "Reinforcements have arrived. “Last event” takes you to them") : pick("وصلت تعزيزات. زر المسافة ينقلك إليها", "Reinforcements have arrived. Space takes you to them"), theme::green);
        alarm_ = e.pos;
        lastAlarm_ = world_->seconds();
        break;
    case EventType::GameOver: {
        newBest_ = false;
        if (world_->stars() == 0) break;
        Progress p = files_.progress();
        int& best = p.stars[m.id][static_cast<size_t>(world_->level())];
        newBest_ = world_->stars() > best;
        best = std::max(best, world_->stars());
        files_.keep(p);
        break;
    }
    default: break;
    }
}

// ---------------------------------------------------------------- objectives

// The list of objectives; returns the height it takes.
float Game::drawGoals(float x, float y, float wide, float size) {
    const MissionDef& m = *mission();
    const float s = ui_.scale(), y0 = y;
    const size_t n = m.goals.size();
    bool headed = false;
    for (size_t k = 0; k < 2 * n; ++k) {  // the main ones first
        const size_t i = k % n;
        const Goal& g = m.goals[i];
        const MissionState::GoalState& p = world_->progress().goals[i];
        if (p.status == Status::Hidden || g.bonus != (k >= n)) continue;
        if (g.bonus && !headed) {
            ui_.label(pick("إضافية", "Bonus"), x, y + 1, size - 2, theme::blue, Ui::Start, true);
            y += size + 8;
            headed = true;
        }
        const bool open = p.status == Status::Open;
        std::string count;
        using K = Goal::Kind;
        if (open) switch (g.kind) {
            case K::Survive: count = text::clock(static_cast<float>(p.need - p.have)); break;
            case K::Sell: count = text::number(p.have); break;
            case K::Keep: count = pick("بقي ", "") + std::to_string(p.have) + pick("", " left"); break;
            case K::Hold: break;
            case K::Take: case K::Destroy: if (p.need > 1) count = std::to_string(p.have) + "/" + std::to_string(p.need); break;
            default: count = std::to_string(std::min(p.have, p.need)) + "/" + std::to_string(p.need);
        }
        const Color tone = p.status == Status::Done ? theme::green : p.status == Status::Failed ? theme::red : g.bonus ? theme::blue : theme::gold;
        const Vector2 c{ui_.px({x + 9, 0, 0, 0}).x, (y + size * 0.66f) * s};
        const float r = 5.5f * s, line = std::max(2.0f, 2.2f * s);
        if (p.status == Status::Done) { DrawLineEx({c.x - r, c.y}, {c.x - r * 0.25f, c.y + r * 0.8f}, line, tone); DrawLineEx({c.x - r * 0.25f, c.y + r * 0.8f}, {c.x + r, c.y - r * 0.8f}, line, tone); }
        else if (p.status == Status::Failed) { DrawLineEx({c.x - r, c.y - r}, {c.x + r, c.y + r}, line, tone); DrawLineEx({c.x + r, c.y - r}, {c.x - r, c.y + r}, line, tone); }
        else DrawPoly(c, 4, r, 0, tone);
        if (!count.empty()) ui_.label(count, x + wide, y, size, WHITE, Ui::End, true);
        y += ui_.paragraph(words(g), x + 24, y, size, open ? theme::text : fade(tone, 0.85f), wide - 26 - (count.empty() ? 0 : ui_.width(count, size, true) + 10)) + 5;
    }
    return y - y0;
}

// Top corner beside the sidebar. A click on its title folds it up.
void Game::drawObjectives() {
    const MissionDef& m = *mission();
    const float wide = in_.touch ? 300 : 336, x = ui_.w() - side() - wide - 10, y = kTop + 10;
    if (in_.touch && goalsUntil_ > 0 && world_->seconds() > goalsUntil_) { goalsOpen_ = false; goalsUntil_ = 0; }  // there is little room: they fold up by themselves
    goalsBox_ = {x, y, wide, goalsOpen_ ? goalsHeight_ + 48 : 34};
    const Rectangle p = ui_.px(goalsBox_);
    DrawRectangleRec(p, {8, 11, 15, static_cast<unsigned char>(in_.touch ? 235 : 205)});
    DrawRectangleRec({p.x, p.y, p.width, 2 * ui_.scale()}, theme::gold);
    ui_.capture(goalsBox_);
    const bool hover = ui_.hot("objectives", {x, y, wide, 32});
    in_.widgets["goals"] = p;
    if (hover && in_.pressed(Input::Left) && !paused_) { goalsOpen_ = !goalsOpen_; goalsUntil_ = 0; audio_.play(synth::Cue::Click); }
    ui_.label(pick(m.nameAr, m.nameEn), x + 10, y + 5, 17, hover ? WHITE : theme::gold, Ui::Start, true);
    const float left = m.limit > 0 ? m.limit - world_->seconds() : 0;
    if (m.limit > 0) ui_.label(pick("بقي ", "Left ") + text::clock(std::max(0.0f, left)), x + wide - 10, y + 6, 15, left < 120 ? theme::red : theme::text, Ui::End, true);
    else if (world_->seconds() <= m.par) { ui_.star(x + wide - 18, y + 17, 7, true); ui_.label(text::clock(m.par - world_->seconds()), x + wide - 32, y + 6, 15, theme::dim, Ui::End, true); }
    if (goalsOpen_) goalsHeight_ = drawGoals(x + 10, y + 38, wide - 20, 15);
}

// Gold marks on the ground, over it, and at the edge of the picture when the place is out of sight.
void Game::drawGoalMarks(bool ground) {
    const MissionDef& m = *mission();
    const float s = ui_.scale(), beat = static_cast<float>(std::sin(time_ * 3.4));
    const Rectangle view = ui_.px({0, kTop, ui_.w() - side(), ui_.h() - kTop});
    for (size_t i = 0; i < m.goals.size(); ++i) {
        const Goal& g = m.goals[i];
        const std::vector<Vec2> places = world_->goalPlaces(i);
        const Color tone = g.bonus ? theme::blue : theme::gold;
        if (ground) {
            if (rig_.distance < 200 && !g.condition()) for (const Vec2& p : places) render_.ring(p, g.kind == Goal::Kind::Reach ? g.radius : 2.7f + 0.2f * beat, fade(tone, 0.75f), 0.12f);
            continue;
        }
        if (g.condition()) continue;
        Vector2 nearest{};
        float gap = 1e9f;
        for (const Vec2& p : places) {
            const Vector3 at{p.x, render_.ground(p) + (rig_.distance < 78 ? 3.4f : 0), p.y};
            const bool ahead = Vector3DotProduct(Vector3Subtract(at, camera_.position), Vector3Subtract(camera_.target, camera_.position)) > 0;
            Vector2 q = GetWorldToScreen(at, camera_);
            const Vector2 mid{view.x + view.width / 2, view.y + view.height / 2};
            if (!ahead) q = {2 * mid.x - q.x, 2 * mid.y - q.y};
            if (ahead && CheckCollisionPointRec(q, view)) {
                const float r = (8 + beat) * s, lift = rig_.distance < 78 ? 0 : -16 * s;
                DrawPoly({q.x, q.y + lift}, 4, r + 2.5f * s, 0, {0, 0, 0, 210});
                DrawPoly({q.x, q.y + lift}, 4, r, 0, tone);
                DrawPoly({q.x, q.y + lift}, 4, r * 0.42f, 0, {20, 16, 8, 255});
                gap = -1;
            } else if (const float d = distance(p, {rig_.target.x, rig_.target.z}); d < gap) { gap = d; nearest = q; }
        }
        if (gap < 0 || gap > 1e8f || g.bonus) continue;
        // An arrow at the border points to the nearest one.
        const Rectangle in{view.x + 26 * s, view.y + 26 * s, view.width - 52 * s, view.height - 52 * s};
        const Vector2 mid{in.x + in.width / 2, in.y + in.height / 2}, d{nearest.x - mid.x, nearest.y - mid.y};
        const float k = std::min(in.width / 2 / std::max(1.0f, std::fabs(d.x)), in.height / 2 / std::max(1.0f, std::fabs(d.y)));
        Vector2 c{mid.x + d.x * k, mid.y + d.y * k};
        for (const Rectangle& box : {goalsBox_, newsBox_}) {  // not on top of what is written there
            const Rectangle b = ui_.px(box);
            if (box.width > 0 && CheckCollisionPointRec(c, {b.x - 50 * s, b.y - 30 * s, b.width + 100 * s, b.height + 65 * s})) c.y = b.y + b.height + 40 * s;
        }
        const float n = std::max(1.0f, std::hypot(d.x, d.y)), r = (11 + beat) * s;
        const Vector2 f{d.x / n, d.y / n};
        for (const auto& [z, col] : {std::pair<float, Color>{r + 4 * s, {0, 0, 0, 210}}, {r, tone}}) {
            const Vector2 nose{c.x + f.x * z * 1.2f, c.y + f.y * z * 1.2f}, a{c.x - f.x * z * 0.8f - f.y * z, c.y - f.y * z * 0.8f + f.x * z}, b{c.x - f.x * z * 0.8f + f.y * z, c.y - f.y * z * 0.8f - f.x * z};
            DrawTriangle(nose, a, b, col);
            DrawTriangle(nose, b, a, col);
        }
        ui_.labelPx(text::number(static_cast<long long>(gap * map_.cellMetres / 1000)) + pick(" كم", " km"), c.x - f.x * 34 * s, c.y - f.y * 26 * s, 14, tone, true);
    }
}

// The border of the area this mission takes place in.
void Game::drawTheatre() {
    const MissionDef& m = *mission();
    if (rig_.distance < 45) return;
    const Vec2 corner[] = {m.from, {m.to.x, m.from.y}, m.to, {m.from.x, m.to.y}};
    for (int i = 0; i < 4; ++i) {
        const Vec2 a = corner[i], b = corner[(i + 1) % 4];
        const int n = std::max(2, static_cast<int>(distance(a, b) / 6));
        for (int k = 0; k < n; k += 2) {
            Vector2 q[2];
            bool ahead = true;
            for (int e = 0; e < 2; ++e) {
                const Vec2 p = a + (b - a) * (static_cast<float>(k + e) / static_cast<float>(n));
                const Vector3 at{p.x, render_.ground({std::clamp(p.x, 0.0f, static_cast<float>(map_.w) - 1), std::clamp(p.y, 0.0f, static_cast<float>(map_.h) - 1)}), p.y};
                ahead = ahead && Vector3DotProduct(Vector3Subtract(at, camera_.position), Vector3Subtract(camera_.target, camera_.position)) > 0;
                q[e] = GetWorldToScreen(at, camera_);
            }
            if (ahead) DrawLineEx(q[0], q[1], std::max(1.5f, 2 * ui_.scale()), {120, 186, 240, 170});
        }
    }
}

// Beside the map of a mission without a base: the troops at hand by type instead of things to build.
void Game::drawForce() {
    const int across = in_.touch ? 4 : 5;
    const float x0 = ui_.w() - side(), tw = in_.touch ? 62 : 54.4f, th = in_.touch ? 66 : 52, gap = in_.touch ? 4 : 3;
    struct Kind { int count = 0, hold = 0; float hp = 0; };
    std::array<Kind, kUnitTypes> field{}, aboard{};
    for (const Unit& u : world_->units()) {
        if (!u.alive || u.owner != me_) continue;
        Kind& k = field[static_cast<size_t>(u.type)];
        ++k.count;
        k.hp += u.hp / world_->def(u).hp;
        for (const auto& r : u.riders) { ++aboard[static_cast<size_t>(r.type)].count; aboard[static_cast<size_t>(r.type)].hp += r.hp / data_.at(r.type, r.level).hp; }
    }
    float y = in_.touch ? in_.widgets["minimap"].height / ui_.scale() + 14 : 246;
    for (const bool ships : {false, true}) {
        const auto& all = ships ? aboard : field;
        if (std::none_of(all.begin(), all.end(), [](const Kind& k) { return k.count > 0; })) continue;
        const float w = ui_.label(ships ? pick("على متن السفن", "On board the ships") : pick("قواتك", "Your troops"), x0 + 10, y, 16, theme::gold, Ui::Start, true);
        DrawRectangleRec(ui_.px({x0 + 18 + w, y + 13, side() - 28 - w, 1}), theme::goldDim);
        int i = 0;
        for (int t = 0; t < kUnitTypes; ++t) {
            const Kind& k = all[static_cast<size_t>(t)];
            if (!k.count) continue;
            const UnitDef& d = data_.units[static_cast<size_t>(t)];
            const float part = k.hp / static_cast<float>(k.count);
            const Rectangle r{x0 + 8 + static_cast<float>(i % across) * (tw + gap), y + 23 + static_cast<float>(i / across) * (th + gap), tw, th};
            ++i;
            const int hit = tile((ships ? "aboard:" : "force:") + d.id, r, render_.icon(static_cast<UnitType>(t)), "×" + std::to_string(k.count), true, -1, 0);
            ui_.bar({r.x + 4, r.y + r.height - 23, r.width - 8, 4}, part, part > 0.6f ? theme::green : part > 0.3f ? theme::amber : theme::red);
            if (hit == 1) {  // all of this type, or the ships that carry them
                selected_.clear();
                for (const Unit& u : world_->units())
                    if (u.alive && u.owner == me_ && (ships ? std::any_of(u.riders.begin(), u.riders.end(), [&](const auto& x) { return static_cast<int>(x.type) == t; }) : static_cast<int>(u.type) == t)) selected_.insert(u.id);
            }
            if (in_.touch && in_.held && ui_.over(r) && !field_) card_ = "force";
            if (!ui_.over(r)) continue;
            infoTitle_ = pick(d.nameAr, d.nameEn);
            infoLine_ = pick("العدد ", "Number ") + std::to_string(k.count) + pick("  ·  الحالة ", "  ·  Condition ") + std::to_string(static_cast<int>(part * 100 + 0.5f)) + "%";
            infoText_ = text::about(static_cast<UnitType>(t));
            infoNeed_ = "";
            infoMore_ = ships ? pick("نقرة تحدد السفن التي تحملها", "A click selects the ships that carry them") : pick("نقرة تحددها كلها", "A click selects them all");
        }
        y += 23 + static_cast<float>((i + across - 1) / across) * (th + gap) + 12;
    }
    ui_.paragraph(pick("هذه المهمة بلا قاعدة: لا بناء ولا إنتاج. رصيدك يموّن القوات، فحافظ عليها وأصلحها حيث يوجد مركز إصلاح.", "This mission has no base: nothing can be built or trained. Your credits keep the troops supplied, so look after them and repair wherever there is a repair centre."),
                  x0 + 12, y + 2, 14, theme::dim, side() - 26);
}

// ---------------------------------------------------------------- the result

Game::Exit Game::drawMissionEnd() {
    const MissionDef& m = *mission();
    const MissionState& p = world_->progress();
    const bool won = p.ending == Ending::Won;
    const bool low = in_.touch;  // little height: the objectives stand beside the stars, not under them
    const float cx = ui_.w() / 2, wide = low ? 960 : 720, top = low ? (ui_.h() - 540) / 2 : 96, mid = low ? cx - 236 : cx, step = low ? 146 : 190, foot = low ? top + 402 : 640;
    ui_.panel({cx - wide / 2, top, wide, low ? 540.0f : 704.0f});
    ui_.label(won ? pick("انتصار", "VICTORY") : pick("هزيمة", "DEFEAT"), mid, top + 10, 52, won ? theme::gold : theme::red, Ui::Centre, true);
    std::string why;
    switch (p.ending) {
    case Ending::Won: why = pick("تحققت كل الأهداف الرئيسية", "Every main objective is complete"); break;
    case Ending::BaseLost: why = pick("سقط مقر قيادتك", "Your headquarters has fallen"); break;
    case Ending::ForceLost: why = pick("لم تبقَ لك قوات", "None of your troops are left"); break;
    case Ending::GoalFailed: why = pick("فشل هدف رئيسي: ", "A main objective failed: ") + (p.cause >= 0 ? words(m.goals[static_cast<size_t>(p.cause)]) : ""); break;
    case Ending::TimeUp: why = pick("انتهى الوقت", "Time has run out"); break;
    case Ending::None: break;
    }
    ui_.label(pick(m.nameAr, m.nameEn), mid, top + 80, 22, theme::text, Ui::Centre, true);
    if (low) { const auto rows = ui_.lines(why, 17, 440); for (size_t i = 0; i < rows.size(); ++i) ui_.label(rows[i], mid, top + 112 + 24 * static_cast<float>(i), 17, theme::dim, Ui::Centre); }
    else ui_.label(why, cx, 206, 17, theme::dim, Ui::Centre);
    const int stars = world_->stars();
    const bool bonus = std::all_of(m.goals.begin(), m.goals.end(), [&](const Goal& g) { return !g.bonus || p.goals[static_cast<size_t>(&g - m.goals.data())].status == Status::Done; });
    const bool lit[] = {won, won && bonus, won && world_->seconds() <= m.par};
    const std::string rules[] = {pick("كسب المهمة", "Mission won"), pick("كل الأهداف الإضافية", "All bonus objectives"), pick("خلال ", "Within ") + text::clock(m.par)};
    for (int i = 0; i < 3; ++i) {
        const float x = mid + (static_cast<float>(i) - 1) * step;
        ui_.star(x, top + (low ? 240 : 172), 25, lit[i]);
        ui_.label(rules[i], x, top + (low ? 272 : 202), low ? 14.0f : 15.0f, lit[i] ? theme::text : theme::dim, Ui::Centre);
    }
    if (newBest_ && stars) ui_.label(pick("أفضل نتيجة لك على هذا المستوى", "Your best result at this level"), mid, top + (low ? 304 : 226), 15, theme::green, Ui::Centre, true);

    if (low) drawGoals(cx + 14, top + 24, 444, 16);
    else drawGoals(cx - wide / 2 + 40, 354, wide - 80, 16);
    const PlayerStats& a = world_->player(me_).stats;
    const std::pair<std::string, std::string> facts[] = {
        {pick("الوقت", "Time"), text::clock(world_->seconds())}, {pick("خسائرك", "Your losses"), text::number(a.unitsLost)}, {pick("خسائر العدو", "Enemy losses"), text::number(world_->player(1).stats.unitsLost)},
        {pick("مبانٍ دُمّرت للعدو", "Enemy buildings razed"), text::number(world_->player(1).stats.buildingsLost)}, {pick("المكافآت MC", "Rewards MC"), text::money(world_->player(me_).ledger.total(LedgerReason::Reward))}};
    for (size_t i = 0; i < std::size(facts); ++i) {
        const float x = cx + (static_cast<float>(i) - 2) * (low ? 180 : 134);
        ui_.label(facts[i].second, x, foot, 22, theme::gold, Ui::Centre, true);
        ui_.label(facts[i].first, x, foot + (low ? 26 : 30), 14, theme::dim, Ui::Centre);
    }
    const Rectangle r[] = {{cx - 330, foot + (low ? 68 : 82), 212, 52}, {cx - 106, foot + (low ? 68 : 82), 212, 52}, {cx + 118, foot + (low ? 68 : 82), 212, 52}};
    if (won ? ui_.button("next", pick("متابعة الحملة", "Continue the campaign"), r[0], 18, true) : ui_.button("again", pick("أعد المحاولة", "Try again"), r[0], 18, true)) return won ? Exit::Next : Exit::Again;
    if (won ? ui_.button("again", pick("العب المهمة ثانية", "Play it again"), r[1], 18) : ui_.button("next", pick("شاشة الحملة", "Campaign"), r[1], 18)) return won ? Exit::Again : Exit::Next;
    if (ui_.button("tomenu", pick("القائمة الرئيسية", "Main menu"), r[2], 18)) return Exit::Menu;
    return Exit::None;
}

// Everything the campaign file says, in both languages, has to fit where it is shown. For test scripts.
int Game::longTexts(const Campaign& c) {
    const text::Lang now = text::lang;
    const bool rtl = ui_.rtl;
    int bad = 0;
    for (const text::Lang l : {text::Lang::Ar, text::Lang::En}) {
        text::lang = l;
        ui_.rtl = l == text::Lang::Ar;
        const auto check = [&](const std::string& s, float have, float room) { if (have > room) { std::printf("SCRIPT: too long by %.0f: %s\n", static_cast<double>(have - room), s.c_str()); ++bad; } };
        for (const MissionDef& m : c.missions) {
            check(pick(m.nameAr, m.nameEn), ui_.width(pick(m.nameAr, m.nameEn), 20, true), 220);
            check(pick(m.placeAr, m.placeEn), ui_.width(pick(m.placeAr, m.placeEn), 14), 285);
            float h = 72 + 72 + 200;  // titles, headings, stars and buttons of the briefing
            for (const std::string& p : l == text::Lang::Ar ? m.briefAr : m.briefEn) h += ui_.lines(p, 16, 442).size() * 16 * 1.42f + 7;
            for (const Goal& g : m.goals) {
                h += static_cast<float>(ui_.lines(words(g), 15, 350).size()) * 15 * 1.42f + 5;
                check(words(g), static_cast<float>(ui_.lines(words(g), 15, 230).size()), 3);
            }
            check(m.id + " briefing", h, 776);
            for (const Cue& q : m.cues) if (q.what != Cue::What::Wave) check(pick(q.ar, q.en), ui_.width(pick(q.ar, q.en), 17, true), ui_.w() - side() - 336 - 60);
        }
    }
    text::lang = now;
    ui_.rtl = rtl;
    return bad;
}
