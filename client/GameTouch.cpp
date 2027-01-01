// The battle on a phone or tablet: fingers instead of a mouse, and an interface with room for them.
// A tap selects, or gives the selection the order that a right click gives on a computer. One finger moves the
// view, two fingers zoom, a finger that rests and then moves draws a box, and one that only rests shows what is there.
#include <algorithm>
#include <cmath>
#include "Game.h"
#include "raymath.h"

using namespace gc;
using text::pick;

namespace {
constexpr float kTop = 44, kChip = 60;  // height of the bar at the top; of a button at the edge with the gap below it
const std::string& nameOf(const BuildingDef& d) { return pick(d.nameAr, d.nameEn); }
float dist(Vector2 a, Vector2 b) { return std::hypot(a.x - b.x, a.y - b.y); }
int tabOf(const UnitDef& d) { return d.flies() ? 2 : d.floats() ? 3 : 1; }
}  // namespace

// ---------------------------------------------------------------- fingers

// The ground stays under the fingers.
void Game::touchCamera() {
    if (in_.began) {
        field_ = !overInterface();
        carrying_ = false;
        if (field_ && placing_) {  // the building is picked up
            const BuildingDef& d = data_[*placing_];
            const Vec2 centre = Vec2{static_cast<float>(placeX_ * 2 + d.w), static_cast<float>(placeY_ * 2 + d.h)} * 0.5f;
            const Vector2 at = screen(centre), edge = screen(centre + Vec2{static_cast<float>(d.w) * 0.8f, 0});
            carrying_ = dist(at, in_.mouse) < std::max(34 * ui_.scale(), dist(at, edge));
            grip_ = {in_.mouse.x - at.x, in_.mouse.y - at.y};
        }
    }
    if (!field_ || dragging_) return;
    if (in_.fingers < 2 && !(in_.fingers == 1 && in_.moved && !carrying_ && !boxing_)) return;
    const auto plane = [&](Vector2 m, Vec2& out) {
        const Ray ray = GetScreenToWorldRay(m, camera_);
        if (ray.direction.y > -0.05f) return false;
        const float t = (rig_.target.y - ray.position.y) / ray.direction.y;
        out = {ray.position.x + ray.direction.x * t, ray.position.z + ray.direction.z * t};
        return true;
    };
    Vec2 was, is;
    if (!plane({in_.middle.x - in_.pan.x, in_.middle.y - in_.pan.y}, was)) return;
    if (in_.spread != 1) {
        want_ = rig_.distance = std::clamp(rig_.distance / in_.spread, kNearest, kFurthest);
        country_ = false;
        camera_ = rig_.camera();
    }
    if (!plane(in_.middle, is)) return;
    Vec2 step = was - is;
    if (const float n = length(step), most = rig_.distance; n > most) step = step * (most / n);
    rig_.target.x += step.x;
    rig_.target.z += step.y;
}

void Game::touchField() {
    hovered_ = 0;
    if (placing_) {
        dragging_ = false;
        Vec2 g;
        if (carrying_ && in_.fingers == 1 && (in_.moved || in_.held)) { if (groundAt({in_.mouse.x - grip_.x, in_.mouse.y - grip_.y}, g)) ghost_ = g; }
        else if (in_.tapped && field_ && groundAt(in_.mouse, g)) ghost_ = g;
        aim(ghost_, map_.inside(ghost_));
        return;
    }
    const bool armed = attackMove_ || landing_ || rallying_ || draft_;
    if (!dragging_ && field_ && !armed && in_.fingers == 1 && ((boxing_ && in_.began) || in_.held)) {
        dragging_ = true;
        dragFrom_ = in_.from;
    }
    if (dragging_) {
        if (in_.fingers > 1 || in_.tapped) dragging_ = false;
        else if (in_.fingers == 1) return;
        else {
            dragging_ = false;
            const Rectangle r{std::min(dragFrom_.x, in_.mouse.x), std::min(dragFrom_.y, in_.mouse.y), std::fabs(dragFrom_.x - in_.mouse.x), std::fabs(dragFrom_.y - in_.mouse.y)};
            if (std::max(r.width, r.height) > in_.slack) { selectBox(r, false); boxing_ = false; }
            else selectAt(dragFrom_, false, false);  // it only rested there: show what it is
            return;
        }
    }
    if (!in_.tapped || !field_) return;
    const bool twice = time_ - lastClick_ < 0.45 && dist(lastClickAt_, in_.mouse) < in_.slack * 1.6f;
    lastClick_ = time_;
    lastClickAt_ = in_.mouse;
    tapAt(in_.mouse, twice);
}

void Game::tapAt(Vector2 m, bool twice) {
    Vec2 ground;
    const bool onMap = groundAt(m, ground);
    if (draft_) { if (onMap) addStage(ground, draft_->tool == StageType::Attack ? entityAt(m, false, true) : 0); return; }
    if (attackMove_ || rallying_) {
        if (onMap) orderAt(ground, 0, attackMove_);
        attackMove_ = rallying_ = false;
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
    const std::vector<EntityId> army = selectedUnits();
    if (boxing_) { selectAt(m, true, false); return; }  // one more, or one less
    const EntityId mine = entityAt(m, true, false);
    const Unit* u = world_->unit(mine);
    const Building* b = world_->building(mine);
    if (army.empty() || (u && twice)) { selectAt(m, false, twice); return; }
    // One's own things are selected, unless the selection has some business there.
    const bool boards = u && data_[u->type].hold && std::any_of(army.begin(), army.end(), [&](EntityId id) { return data_[world_->unit(id)->type].berth() > 0; });
    const bool work = b && b->done() && (((data_[b->type].pump || b->type == BuildingType::Refinery) && !tankers().empty()) || (data_[b->type].pads && !aircraft().empty()) || (data_[b->type].coast && !ships().empty()));
    if (mine && !boards && !work) selectAt(m, false, false);
    else act(m);
}

// A first place for the building: the nearest one to the middle of the view that will do.
void Game::suggest() {
    const BuildingDef& d = data_[*placing_];
    const Vec2 eye{rig_.target.x, rig_.target.z};
    float gap = 1e9f;
    ghost_ = eye;
    const auto attempt = [&](int cx, int cy) {
        const Vec2 at{static_cast<float>(cx) + static_cast<float>(d.w) / 2, static_cast<float>(cy) + static_cast<float>(d.h) / 2};
        const float far = distance(at, eye);
        if (far < gap && world_->canPlace(me_, *placing_, cx, cy) == Result::Ok) { gap = far; ghost_ = at; }
    };
    const auto around = [&](Vec2 c, int reach) {
        for (int r = 0; r <= reach && gap > 1e8f; ++r)
            for (int y = -r; y <= r; ++y)
                for (int x = -r; x <= r; x += std::abs(y) == r ? 1 : std::max(1, 2 * r)) attempt(static_cast<int>(c.x) + x, static_cast<int>(c.y) + y);
    };
    if (d.pump) {
        for (const Well& w : map_.wells) attempt(w.cx, w.cy);
        if (gap > 1e8f) for (const Well& w : map_.wells) if (const float far = distance(w.pos(), eye); far < gap && wellState(w) == WellState::Free) { gap = far; ghost_ = w.pos(); }
    } else if (d.coast) {
        for (size_t i = 0; i < map_.sites.size(); ++i)
            if (map_.sites[i].sea && world_->siteStates()[i].owner == me_) { const float was = gap; const Vec2 found = ghost_; gap = 1e9f; around(map_.sites[i].pos, static_cast<int>(map_.sites[i].radius() + World::kHarbourRange)); if (gap > was) { gap = was; ghost_ = found; } }
    } else {
        around(eye, 12);
        around(home(), 24);
    }
    const Vector2 at = screen(ghost_);
    const Rectangle view = ui_.px({kColumn + 30, kTop + 40, ui_.w() - side() - kColumn - 60, ui_.h() - kTop - 230});
    if (gap < 1e8f && (rig_.distance > kTactical || !CheckCollisionPointRec(at, view))) goTo(ghost_);
    aim(ghost_, true);
}

// ---------------------------------------------------------------- the interface

void Game::drawSmallBar() {
    const float w = ui_.w() - side();
    ui_.panel({0, 0, w, kTop}, false);
    const Player& me = world_->player(me_);
    float right = w - 6;
    const auto button = [&](const char* name, const std::string& caption, float wide) { right -= wide; const bool hit = ui_.button(name, caption, {right, 2, wide, 39}, 16); right -= 6; return hit; };
    if (button("menu", pick("القائمة", "Menu"), 84)) paused_ = true;
    if (!line_ && button("speed", "×" + std::to_string(static_cast<int>(speed_)), 52)) speed_ = speed_ >= 4 ? 1 : speed_ * 2;
    if (button("country", country_ ? pick("القاعدة", "Tactical") : pick("الخريطة", "Country"), 88)) toggleCountry();
    float x = 14;
    const auto item = [&](const std::string& caption, const std::string& value, Color c) {
        const float wide = ui_.width(caption, 14) + 6 + ui_.width(value, 20, true);
        if (x + wide > right - 4) return;  // the most important ones come first
        x += ui_.label(caption, x, 13, 14, theme::dim) + 6;
        x += ui_.label(value, x, 8, 20, c, Ui::Start, true) + 16;
    };
    item("MC", text::money(me.ledger.balance()), theme::gold);
    const Money net = me.incomePerSecond - me.upkeepPerSecond;
    item(pick("الدخل", "Income"), (net >= 0 ? "+" : "") + text::fixed(static_cast<float>(net) / kCredit, 1), net >= 0 ? theme::green : theme::red);
    item(pick("الكهرباء", "Power"), std::to_string(me.powerUsed) + "/" + std::to_string(me.powerMade), me.lowPower() ? theme::red : theme::blue);
    item(pick("الوحدات", "Units"), std::to_string(unitCount(me_)), theme::text);
    {
        const float from = x;
        item(pick("المستوى", "Level"), std::to_string(me.tech) + "/" + std::to_string(kLevels), theme::blue);
        const Rectangle r{from - 6, 2, x - from - 4, 39};
        if (x > from) {
            ui_.hot("levels", r);
            DrawRectangleLinesEx(ui_.px(r), std::max(1.0f, ui_.scale()), theme::goldDim);
            if (ui_.clicked(r) && !paused_ && !world_->over()) { levels_ = !levels_; audio_.play(synth::Cue::Click); }
        }
    }
    item(pick("المدن", "Cities"), std::to_string(siteCount(me_)) + (line_ ? "" : ":" + std::to_string(siteCount(1))), theme::text);
    item(pick("الوقت", "Time"), text::clock(world_->seconds()), theme::text);
    item(pick("النفط", "Oil"), "+" + text::fixed(static_cast<float>(me.oilPerSecond) / kCredit, 1), me.oilPerSecond > 0 ? kOil : theme::dim);
    const float middle = ui_.px({(w + kColumn) / 2, 0, 0, 0}).x;
    if (me.lowPower()) ui_.labelPx(pick("نقص في الكهرباء: الإنتاج أبطأ والدفاعات متوقفة", "Low power: production is slower and defences are off"), middle, 62 * ui_.scale(), 17, theme::red, true);
    if (me.unpaid) ui_.labelPx(pick("لا يوجد رصيد لنفقات الجيش", "Not enough credits for army upkeep"), middle, 84 * ui_.scale(), 17, theme::amber, true);
}

void Game::drawSmallSide() {
    constexpr int across = 4;
    const float x0 = ui_.w() - side(), h = ui_.h(), tw = 62, gap = 4;
    ui_.panel({x0, 0, side(), h});
    const float mapHigh = std::clamp(h - 372, 186.0f, 213.0f), mapWide = mapHigh * static_cast<float>(map_.w) / static_cast<float>(map_.h);
    drawMinimap({x0 + (side() - mapWide) / 2, 6, mapWide, mapHigh});
    if (in_.began) card_.clear();
    const float y = 6 + mapHigh + 6;
    const bool base = !mission() || mission()->sides[0].base();
    if (!base) drawForce();
    else {
        // Buildings, army, aircraft, fleet: those this battle allows.
        const std::string names[] = {pick("مبانٍ", "Build"), pick("جيش", "Army"), pick("طيران", "Air"), pick("أسطول", "Navy")};
        bool any[4] = {true, false, false, false};
        float busy[4] = {-1, -1, -1, -1};
        for (int t = 0; t < kUnitTypes; ++t) if (world_->allowed(static_cast<UnitType>(t))) any[tabOf(data_.units[static_cast<size_t>(t)])] = true;
        for (const Building& b : world_->buildings()) {
            if (!b.alive || b.owner != me_) continue;
            if (!b.done()) busy[0] = std::max(busy[0], b.progress);
            if (!b.queue.empty()) { float& f = busy[tabOf(data_[b.queue[0].type])]; f = std::max(f, b.queue[0].progress); }
        }
        const int tabs = static_cast<int>(std::count(any, any + 4, true));
        const float wide = (side() - 16 - gap * static_cast<float>(tabs - 1)) / static_cast<float>(tabs);
        float x = x0 + 8;
        for (int i = 0; i < 4; ++i) {
            if (!any[i]) continue;
            const Rectangle r{x, y, wide, 40};
            if (ui_.button("tab:" + std::to_string(i), names[i], r, 16, tab_ == i) && !paused_) { tab_ = i; audio_.play(synth::Cue::Click); }
            if (busy[i] >= 0) ui_.bar({r.x + 5, r.y + 33, r.width - 10, 4}, busy[i], theme::blue);
            x += wide + gap;
        }
        if (!any[tab_]) tab_ = 0;
        const float top = y + 46, room = h - top - 26, th = std::min(72.0f, (room + gap) / 4 - gap);
        const auto at = [&](int i) { return Rectangle{x0 + 8 + static_cast<float>(i % across) * (tw + gap), top + static_cast<float>(i / across) * (th + gap), tw, th}; };
        const auto rests = [&](const std::string& name, Rectangle r) { if (in_.held && !field_ && ui_.over(r)) card_ = name; };
        int i = 0;
        if (tab_ == 0) {
            for (int t = 1; t < kBuildingTypes; ++t) {
                const BuildingType type = static_cast<BuildingType>(t);
                if (!world_->allowed(type)) continue;
                const Rectangle r = at(i++);
                if (buildTile(type, r) == 1) build(type);
                rests("build:" + data_[type].id, r);
                if (card_ == "build:" + data_[type].id) about(type);
            }
            if (world_->mayResearch()) {
                const Rectangle r = at(i);
                techTile(r);
                rests("research", r);
                if (card_ == "research") aboutTech();
            }
        } else
            for (int t = 0; t < kUnitTypes; ++t) {
                const UnitType type = static_cast<UnitType>(t);
                if (!world_->allowed(type) || tabOf(data_[type]) != tab_) continue;
                const Rectangle r = at(i++);
                const int hit = trainTile(type, r);
                if (hit == 1) train(type);
                if (hit == 2) untrain(type);
                rests("train:" + data_[type].id, r);
                if (card_ == "train:" + data_[type].id) about(type);
            }
        if (tab_ && world_->player(me_).tech > 1) modelButton({x0 + 8, h - 26, side() - 16, 26});
        else ui_.label(pick("ضغطة: طلب  ·  ضغطة مطولة: التفاصيل", "Tap: order  ·  Hold: details"), x0 + side() / 2, h - 23, 13, theme::dim, Ui::Centre);
    }
    if (!card_.empty() && !infoTitle_.empty()) drawCard({x0 - 356, y, 350, 0});
}

// What a tile stands for, beside the panel. It stays until the next touch.
void Game::drawCard(Rectangle r) {
    std::vector<std::pair<std::string, Color>> rows;
    const auto add = [&](const std::string& s, Color c) { if (!s.empty()) for (const std::string& l : ui_.lines(s, 16, r.width - 24)) rows.push_back({l, c}); };
    add(infoLine_, theme::text);
    add(infoText_, theme::dim);
    add(infoMore_, theme::text);
    add(infoFlight_, theme::text);
    add(infoNeed_, theme::red);
    r.height = 48 + 24 * static_cast<float>(rows.size()) + 8;
    ui_.panel(r);
    touchBoxes_.push_back(r);
    ui_.label(infoTitle_, r.x + 12, r.y + 8, 21, theme::gold, Ui::Start, true);
    for (size_t i = 0; i < rows.size(); ++i) ui_.label(rows[i].first, r.x + 12, r.y + 44 + 24 * static_cast<float>(i), 16, rows[i].second);
}

// A button of the column at the edge, across from the panel. Each has its place, whether the others are there or not.
bool Game::chip(const std::string& name, const std::string& caption, int slot, const Texture2D* icon, int count, bool on) {
    const Rectangle r{4, kTop + 8 + kChip * static_cast<float>(slot), kColumn - 8, kChip - 6};
    touchBoxes_.push_back({0, r.y - 3, kColumn, kChip});
    const bool hit = ui_.button(name, icon ? "" : caption, r, 16, on) && !paused_ && !world_->over();
    if (icon) {
        ui_.image(*icon, {r.x + r.width / 2 - 24, r.y, 48, 36});
        ui_.label(caption, r.x + r.width / 2, r.y + 31, 14, on ? WHITE : theme::text, Ui::Centre, true);
        if (count) ui_.label(std::to_string(count), r.x + r.width - 5, r.y + 1, 13, theme::blue, Ui::End, true);
    }
    if (hit) audio_.play(synth::Cue::Click);
    return hit;
}

std::string Game::touchHint() const {
    const std::vector<EntityId> army = selectedUnits();
    if (army.empty()) return "";
    if (machines().size() == army.size()) return !mission() || mission()->sides[0].base() ? pick("المس بئرًا لتسحب الآلة منها", "Touch a well: the machine draws oil there") : "";
    if (tankers().size() == army.size()) return !mission() || mission()->sides[0].base() ? pick("المس مضخة ليعمل الصهريج عندها", "Touch a pump: the tanker works there") : pick("المس مكانًا للتحرك إليه", "Touch a place to drive there");
    if (aircraft().size() == army.size()) return pick("المس هدفًا للهجوم، أو القاعدة الجوية للهبوط", "Touch a target to attack, or the air base to land");
    if (ships(true).size() == army.size()) return pick("المس اليابسة لإنزال القوات", "Touch land to put the troops ashore");
    if (army.size() == 1 && data_[world_->unit(army[0])->type].hold) return pick("حدد قوات ثم المس السفينة ليصعدوا", "Select troops, then touch the ship: they board");
    return pick("المس مكانًا للتحرك، أو عدوًا للهجوم", "Touch a place to move, or an enemy to attack");
}

void Game::drawTouch() {
    if (world_->over()) return;
    // The column: whom to command, where to look, what to call off.
    int troops[3] = {};
    for (const Unit& u : world_->units())
        if (u.alive && u.owner == me_ && (data_[u.type].weapon.armed() || data_[u.type].hold)) ++troops[data_[u.type].flies() ? 1 : data_[u.type].floats() ? 2 : 0];
    if (chip("cancel", draft_ || placing_ || attackMove_ || landing_ || rallying_ || !selected_.empty() ? pick("إلغاء", "Cancel") : pick("تحديد", "Select"), 0, nullptr, 0, boxing_)) {
        if (draft_) draft_.reset();
        else if (placing_ || attackMove_ || landing_ || rallying_ || boxing_) { placing_.reset(); attackMove_ = landing_ = rallying_ = boxing_ = false; }
        else if (!selected_.empty()) selected_.clear();
        else boxing_ = true;
    }
    if (troops[0] && chip("army", pick("الجيش", "Army"), 1, &render_.icon(UnitType::Ifv), troops[0])) if (!draft_) gather(0);
    if (troops[1] && chip("wing", pick("الطيران", "Air"), 2, &render_.icon(UnitType::Fighter), troops[1])) if (!draft_) gather(1);
    if (troops[2] && chip("fleet", pick("الأسطول", "Fleet"), 3, &render_.icon(UnitType::Frigate), troops[2])) if (!draft_) gather(2);
    if (hq(me_) ? chip("home", pick("المقر", "Base"), 4, &render_.icon(BuildingType::Hq)) : chip("home", pick("قواتي", "Troops"), 4)) goTo(home());
    if (std::any_of(world_->buildings().begin(), world_->buildings().end(), [&](const Building& b) { return b.alive && b.owner == me_ && b.done() && World::gathers(data_[b.type], b.type); }) && chip("producers", pick("المصانع", "Makers"), 6) && !draft_) pickProducers();
    if (lastAlarm_ > 0 && chip("event", pick("آخر حدث", "Last event"), 5)) goTo(alarm_);

    const Rectangle box = draft_ ? planBox() : panelBox();
    const std::string mode = draft_ ? "" : attackMove_ ? pick("هجوم متقدم: المس الوجهة", "Attack-move: touch the destination") : landing_ ? pick("إنزال: المس المكان على الساحل", "Landing: touch a place on the shore")
        : rallying_ ? pick("المس المكان الذي تتجمع فيه الوحدات الجديدة", "Touch the place where new units gather") : boxing_ ? pick("ارسم مربعًا حول القوات، أو المسها واحدة واحدة", "Draw a box around the troops, or touch them one by one") : "";
    const auto note = [&](const std::string& words, float size, Color c) {
        const float wide = ui_.width(words, size, true) + 24;
        DrawRectangleRec(ui_.px({box.x + (box.width - wide) / 2, box.y - 34, wide, 29}), {8, 11, 15, 190});
        ui_.label(words, box.x + box.width / 2, box.y - 34 + (27 - size) / 2 - 2, size, c, Ui::Centre, true);
    };
    if (!mode.empty()) note(mode, 18, attackMove_ ? theme::red : theme::blue);
    else if (!placing_ && !draft_ && !selected_.empty()) {
        const size_t now = selected_.size() * 65536 + *selected_.begin();
        if (now != hinted_) { hinted_ = now; hintSince_ = time_; }
        if (const std::string hint = touchHint(); !hint.empty() && time_ - hintSince_ < 5) note(hint, 17, theme::text);
    } else hinted_ = 0;

    if (!placing_) return;
    const BuildingDef& d = data_[*placing_];
    const bool ok = placeResult_ == Result::Ok;
    ui_.panel(box);
    touchBoxes_.push_back(box);
    ui_.image(render_.icon(*placing_), {box.x + 10, box.y + 14, 124, 93});
    ui_.label(nameOf(d), box.x + 142, box.y + 8, 21, theme::gold, Ui::Start, true);
    const auto words = placeWords();
    std::string price = words.empty() ? text::money(d.cost) + " MC  ·  " + text::seconds(d.buildTime) : words[0].first;
    ui_.label(price, box.x + 142, box.y + 40, 15, words.empty() ? theme::text : words[0].second);
    float y = box.y + 64;
    for (const std::string& l : ui_.lines(ok ? (words.size() > 1 ? words[1].first + (words.size() > 2 ? "  ·  " + words[2].first : "") : pick("اسحب المبنى أو المس مكانًا آخر", "Drag the building, or touch another place")) : text::result(placeResult_), 15, box.width - 356)) { ui_.label(l, box.x + 142, y, 15, ok ? theme::dim : theme::red, Ui::Start, !ok); y += 22; }
    const float x = box.x + box.width - 198;
    if (ok && ui_.button("confirm", pick("ابنِ هنا", "Build here"), {x, box.y + 10, 186, 48}, 19, true) && place()) placing_.reset();
    if (ui_.button("giveup", pick("إلغاء", "Cancel"), {x, box.y + 62, 186, 48}, 17)) placing_.reset();
}
