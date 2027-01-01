// The seven levels: research of the next one, upgrades of single buildings, and the window that shows what each level brings.
#include <algorithm>
#include <cmath>
#include "Game.h"

using namespace gc;
using text::pick;

namespace {
constexpr float kTop = 44;
template <class T> std::string nameOf(const T& t) { return pick(t.nameAr, t.nameEn); }
std::string more(float now, float then) { return pick("", "+") + text::fixed((then / now - 1) * 100, 0) + "%"; }
}  // namespace

// ---------------------------------------------------------------- orders

int Game::mostLevel(BuildingType t) const {
    int n = 0;
    for (const Building& b : world_->buildings()) if (b.alive && b.owner == me_ && b.type == t && b.done()) n = std::max<int>(n, b.level);
    return n;
}

// The selected building if it can, otherwise the one with the least to do; of those, the best. Without one that can, the
// best of all and the reason why not.
const Building* Game::producer(UnitType t, Result* why) const {
    if (const Building* s = selectedBuilding(); s && s->type == data_[t].producer && world_->canProduce(me_, *s, t, modelFor(t)) == Result::Ok) { if (why) *why = Result::Ok; return s; }
    const Building* best = nullptr;
    Result state = Result::NeedsBuilding;
    const auto load = [&](const Building& b) { return static_cast<float>(b.queue.size()) / static_cast<float>(world_->def(b).lines); };
    for (const Building& b : world_->buildings()) {
        if (!b.alive || b.owner != me_ || b.type != data_[t].producer || !b.done()) continue;
        const Result r = world_->canProduce(me_, b, t, modelFor(t));
        const bool can = r == Result::Ok, could = state == Result::Ok;
        if (best && (can != could ? could : can ? load(b) > load(*best) || (load(b) == load(*best) && b.level <= best->level) : b.level <= best->level)) continue;
        best = &b;
        state = r;
    }
    if (why) *why = state;
    return best;
}

int Game::modelFor(UnitType type) const {
    // A type introduced later has no older variant.
    return model_ ? std::max(model_, data_[type].tech) : 0;
}

void Game::modelButton(Rectangle r) {
    const int maxLevel = world_->player(me_).tech;
    if (maxLevel <= 1) return;
    const std::string label = model_ ? pick("طراز ", "Model ") + text::level(model_) : pick("أحدث طراز", "Latest model");
    if (ui_.button("production-model", label, r, 14) && !paused_)
        model_ = (model_ + 1) % (maxLevel + 1);
}

void Game::research() {
    const Result r = world_->canResearch(me_);
    if (r == Result::NeedsBuilding) { say(pick("يتطلب أولًا: ", "First you need: ") + nameOf(data_[BuildingType::Research]), theme::red); return; }
    if (r != Result::Ok) { fail(r); return; }
    for (const Building& b : world_->buildings())
        if (b.alive && b.owner == me_ && b.type == BuildingType::Research && b.done()) {
            Command c;
            c.type = CommandType::Research;
            c.target = b.id;
            const Result done = world_->execute(me_, c);
            if (done == Result::Ok) say(pick("بدأ العمل على المستوى ", "Work on level ") + std::to_string(world_->player(me_).tech + 1) + pick("", " has begun"), theme::blue);
            fail(done);
            return;
        }
}

void Game::upgrade(const Building& b, bool off) {
    Command c;
    c.type = CommandType::Upgrade;
    c.target = b.id;
    c.what = off;
    if (!off)
        if (const Result r = world_->canUpgrade(me_, b); r == Result::NeedsTech || r == Result::Busy) {
            say(r == Result::Busy ? pick("مبنيان قيد التطوير الآن، انتظر أحدهما", "Two buildings are being upgraded already") : pick("يتطلب أن تصل أنت إلى المستوى ", "You have to reach level ") + std::to_string(b.level + 1) + pick(" في مركز الأبحاث", " at the research centre first"), theme::red);
            return;
        }
    send(c);
}

// ---------------------------------------------------------------- what it brings

std::vector<std::string> Game::gains(const Building& b) const {
    const BuildingDef &a = world_->def(b), &n = data_.at(b.type, b.level + 1);
    std::vector<std::string> out;
    std::string opens;
    for (int i = 0; i < kUnitTypes; ++i) {
        const UnitDef& u = data_.units[static_cast<size_t>(i)];
        if (u.producer == b.type && u.tech == b.level + 1 && world_->allowed(static_cast<UnitType>(i))) opens += (opens.empty() ? "" : pick("، ", ", ")) + nameOf(u);
    }
    if (!opens.empty()) out.push_back(pick("يفتح: ", "Opens: ") + opens);
    const auto change = [&](const std::string& what, Money x, Money y) { if (y > x) out.push_back(what + text::fixed(static_cast<float>(x) / kCredit, 0) + pick(" ← ", " → ") + text::fixed(static_cast<float>(y) / kCredit, 0)); };
    if (n.power > a.power) out.push_back(pick("الكهرباء ", "Power ") + std::to_string(a.power) + pick(" ← ", " → ") + std::to_string(n.power));
    change(pick("الدخل في الثانية ", "Income a second "), a.income, n.income);
    change(pick("الضخ في الثانية ", "Pumped a second "), a.pump, n.pump);
    change(pick("سعة الخزان ", "Tank "), a.store, n.store);
    if (n.weapon.armed()) out.push_back(pick("قوة النيران أعلى ", "Firepower ") + more(a.weapon.damage, n.weapon.damage) + pick("  ·  المدى ", "  ·  Range ") + text::fixed(a.weapon.range) + pick(" ← ", " → ") + text::fixed(n.weapon.range));
    if (b.type == BuildingType::Refinery) out.push_back(pick("سعر بيع النفط أعلى ", "Price of the oil ") + more(a.work, n.work));
    if (b.type == BuildingType::Radar) out.push_back(pick("مدى الكشف ", "Reach ") + text::fixed(a.sight, 0) + pick(" ← ", " → ") + text::fixed(n.sight, 0));
    if (b.type == BuildingType::Research) out.push_back(pick("سرعة الأبحاث أعلى ", "Research speed ") + more(a.work, n.work));
    if (b.type == BuildingType::Repair) out.push_back(pick("سرعة الإصلاح أعلى ", "Repair speed ") + more(a.work, n.work));
    if (b.type == BuildingType::AirBase) out.push_back(pick("سرعة التزويد بالوقود والذخيرة أعلى ", "Refuelling and rearming ") + more(a.work, n.work));
    if (b.type == BuildingType::Shipyard) out.push_back(pick("إصلاح السفن والسونار أعلى ", "Ship repairs and sonar ") + more(a.work, n.work));
    if (World::gathers(a, b.type) || b.type == BuildingType::Refinery) {
        out.push_back(pick("سرعة الإنتاج أعلى ", "Production speed ") + more(a.speed, n.speed) + (n.lines > a.lines ? pick("  ·  خطوط الإنتاج ", "  ·  Lines ") + std::to_string(n.lines) : ""));
        const LevelDef &x = data_.levels[b.level], &y = data_.levels[static_cast<size_t>(b.level + 1)];
        out.push_back(pick("وحداته: القوة أعلى ", "Its units: strength ") + more(x.unitHp * x.unitDamage, y.unitHp * y.unitDamage) + pick("  ·  التكلفة أعلى ", "  ·  Cost ") + more(x.unitCost, y.unitCost));
        if (const int l = b.level + 1; l == kMendLevel || l == kGuardLevel || l == kOpticsLevel) out.push_back(text::perk(l));
    }
    if (b.type == BuildingType::Hq) {
        if (b.level + 1 < kLevels) out.push_back(pick("يسمح لك بالبحث حتى المستوى ", "Lets you research up to level ") + std::to_string(b.level + 2));
        else out.push_back(pick("استطلاع فضائي: يرى كل المدن", "Satellites: every city is in sight"));
    }
    out.push_back(pick("صلابة المبنى أعلى ", "Strength of the building ") + more(a.hp, n.hp) + (n.power < a.power ? pick("  ·  استهلاك الكهرباء ", "  ·  Uses power ") + std::to_string(-n.power) : ""));
    return out;
}

void Game::drawUpgrade(const Building& b, Rectangle above) {
    const float size = in_.touch ? 16 : 15, step = size + 8, wide = 460;
    std::vector<std::string> rows;
    for (const std::string& g : gains(b)) for (const std::string& l : ui_.lines(g, size, wide - 28)) rows.push_back(l);
    const Result r = world_->canUpgrade(me_, b);
    const std::string need = r == Result::NeedsTech ? pick("يتطلب أن تصل إلى المستوى ", "You have to reach level ") + std::to_string(b.level + 1) + pick(" في مركز الأبحاث", " at the research centre")
                           : r == Result::Busy ? pick("مبنيان قيد التطوير الآن", "Two buildings are being upgraded already") : text::result(r);
    const float high = 52 + step * static_cast<float>(rows.size() + 1);
    const Rectangle box{above.x + above.width - wide, above.y - high - 6, wide, high};
    ui_.panel(box);
    if (in_.touch) touchBoxes_.push_back(box);
    const float x = box.x + 14;
    float y = box.y + 8;
    ui_.label(nameOf(data_[b.type]) + ": " + text::level(b.level + 1), x, y, 20, theme::gold, Ui::Start, true);
    ui_.label(text::money(data_.upgradeCost(b.type, b.level + 1)) + " MC  ·  " + text::seconds(data_.upgradeTime(b.type, b.level + 1)), box.x + box.width - 14, y + 4, 16, theme::text, Ui::End);
    y += 36;
    for (const std::string& l : rows) { ui_.label(l, x, y, size, theme::text); y += step; }
    if (!need.empty()) ui_.label(need, x, y, size, theme::red, Ui::Start, true);
    else ui_.label(in_.touch ? pick("المس الزر مرة أخرى للبدء", "Touch the button again to begin") : pick("اضغط للبدء. يمكن الإلغاء واسترداد المبلغ كاملًا", "Click to begin. Cancelled, all the money comes back"), x, y, size - 1, theme::dim);
}

// ---------------------------------------------------------------- the player's own level

// The next level, among the buildings: a click begins its research.
void Game::techTile(Rectangle r) {
    const Player& me = world_->player(me_);
    const bool top = me.tech >= kLevels, hover = ui_.hot("research", r);
    const Result state = world_->canResearch(me_);
    const bool open = state == Result::Ok || state == Result::NoFunds;
    const float tw = r.width, th = r.height;
    const Rectangle p = ui_.px(r);
    DrawRectangleGradientV(static_cast<int>(p.x), static_cast<int>(p.y), static_cast<int>(p.width), static_cast<int>(p.height), hover ? Color{48, 82, 112, 255} : Color{30, 54, 78, 255}, {14, 24, 36, 255});
    ui_.label(pick("المستوى", "Level"), r.x + tw / 2, r.y + 2, 13, top || open || me.research >= 0 ? theme::blue : theme::dim, Ui::Centre, true);
    ui_.label(std::to_string(top ? me.tech : me.tech + 1), r.x + tw / 2, r.y + 15, 18, top ? theme::green : theme::text, Ui::Centre, true);
    if (me.research >= 0) ui_.bar({r.x + 5, r.y + th - 22, tw - 10, 4}, me.research, theme::blue);
    DrawRectangleRec(ui_.px({r.x, r.y + th - 17, tw, 17}), {6, 8, 11, 215});
    ui_.label(top ? pick("الأعلى", "Highest") : text::money(data_.levels[static_cast<size_t>(me.tech + 1)].research), r.x + tw / 2, r.y + th - 18, 13, state == Result::Ok ? theme::gold : theme::dim, Ui::Centre, true);
    DrawRectangleLinesEx(p, std::max(1.0f, std::round(ui_.scale())), hover && open ? theme::gold : Color{70, 96, 120, 255});
    if (hover && in_.pressed(Input::Left) && !paused_ && !world_->over() && !top) research();
    if (hover) aboutTech();
}

void Game::aboutTech() {
    const Player& me = world_->player(me_);
    const int n = std::min(me.tech + 1, kLevels);
    const LevelDef& l = data_.levels[static_cast<size_t>(n)];
    int opens = 0;
    for (const BuildingDef& b : data_.buildings) opens += b.level == n && b.buildable;
    for (const UnitDef& u : data_.units) opens += u.tech == n;
    infoTitle_ = pick("الارتقاء إلى المستوى ", "On to level ") + std::to_string(n);
    infoLine_ = text::money(l.research) + " MC  ·  " + text::seconds(l.researchTime);
    infoText_ = opens ? pick("أنواع جديدة تُفتح: ", "New types it opens: ") + std::to_string(opens) : pick("قدرات أعلى لمبانيك وقواتك", "Better buildings and better forces");
    infoMore_ = pick("اضغط على المستوى في الشريط العلوي للتفاصيل", "Click the level in the bar at the top for all of it");
    const Result r = world_->canResearch(me_);
    infoNeed_ = r == Result::NeedsBuilding ? pick("يتطلب: ", "Requires: ") + nameOf(data_[BuildingType::Research])
              : r == Result::NeedsHq ? pick("يتطلب: ", "Requires: ") + nameOf(data_[BuildingType::Hq]) + pick(" في المستوى ", " at level ") + std::to_string(me.tech) : "";
}

Rectangle Game::levelsBox() const {
    const float room = in_.touch ? ui_.w() : ui_.w() - side(), w = std::min(room - 16, 1240.0f), h = std::min(ui_.h() - kTop - 16, 540.0f);
    return {(room - w) / 2, kTop + (ui_.h() - kTop - h) / 2 - (in_.touch ? 0.0f : 60.0f), w, h};
}

void Game::drawLevels() {
    const Rectangle box = levelsBox();
    const Player& me = world_->player(me_);
    ui_.panel(box);
    ui_.capture(box);
    if (in_.touch) touchBoxes_.push_back(box);
    if (ui_.button("arsenal", arsenal_ ? pick("التقنية", "Technology") : pick("الإنتاج", "Production"), {box.x+box.width-268,box.y+8,152,in_.touch?40.f:32.f},16,arsenal_)) {
        facilities_ = false;
        arsenal_ = !arsenal_;
        inspecting_ = false;
    }
    if (!arsenal_ && ui_.button("facilities",facilities_ ? pick("التقنية","Technology") : pick("المباني","Buildings"),
                                 {box.x+box.width-404,box.y+8,126,in_.touch?40.f:32.f},16,facilities_)) {
        facilities_ = !facilities_;
        if (facilities_) {
            facility_ = selectedBuilding() ? selectedBuilding()->type : BuildingType::Hq;
            facilityLevel_ = std::max(me.tech,data_[facility_].level);
            previewYaw_ = 0;
            spin_ = false;
        }
    }
    if (arsenal_ && ui_.button("inspect", inspecting_ ? pick("عودة للإنتاج","Back to list") : pick("معاينة مكبّرة","Inspect"),
                              {box.x+box.width-404,box.y+8,126,in_.touch?40.f:32.f},16,inspecting_)) {
        inspecting_ = !inspecting_;
        previewYaw_ = 1.32f;
        spin_ = false;
    }
    ui_.label(facilities_ ? pick("تطور المباني","Building evolution") : arsenal_ ? pick("إنتاج القوات", "Production") : pick("المستويات السبعة", "The seven levels"),box.x+16,box.y+8,23,theme::gold,Ui::Start,true);
    if (ui_.button("closelevels", pick("إغلاق", "Close"), {box.x + box.width - 106, box.y + 8, 92, in_.touch ? 40.0f : 32.0f}, 16)) { levels_ = false; return; }
    if (facilities_) { drawFacilities(box); return; }
    if (arsenal_ && inspecting_) { drawInspection(box); return; }
    if (arsenal_) { drawArsenal(box); return; }
    const float gap = 6, wide = (box.width - 20 - gap * 6) / 7, top = box.y + 54, high = box.height - 54 - 58, small = in_.touch ? 14 : 13;
    std::string named;
    for (int n = 1; n <= kLevels; ++n) {
        const LevelDef& l = data_.levels[static_cast<size_t>(n)];
        const Rectangle c{box.x + 10 + static_cast<float>(n - 1) * (wide + gap), top, wide, high};
        const bool have = me.tech >= n, next = me.tech + 1 == n;
        ui_.box(c, have ? Color{26, 44, 40, 235} : next ? Color{24, 42, 62, 240} : Color{16, 20, 26, 235}, me.tech == n ? theme::green : next ? theme::blue : Color{62, 70, 80, 255});
        ui_.label(std::to_string(n), c.x + 10, c.y + 2, 32, have ? theme::green : next ? theme::blue : theme::dim, Ui::Start, true);
        ui_.label(me.tech == n ? pick("أنت هنا", "You are here") : have ? pick("مفتوح", "Open") : next ? pick("التالي", "Next") : pick("مغلق", "Closed"), c.x + wide - 8, c.y + 13, 14, have ? theme::green : next ? theme::blue : theme::dim, Ui::End);
        float y = c.y + 44;
        // New types, as pictures; the one under the mouse or finger is named below.
        constexpr int kAcross = 4;
        const float cell = (wide - 12) / kAcross;
        int i = 0;
        const auto show = [&](const Texture2D& icon, const std::string& name) {
            const Rectangle r{c.x + 6 + static_cast<float>(i % kAcross) * cell, y + static_cast<float>(i / kAcross) * (cell * 0.75f + 5), cell - 3, cell * 0.75f};
            const bool on = ui_.over(r);
            ui_.box(r, {34, 42, 51, 255}, on ? theme::gold : Color{72, 82, 94, 255});
            ui_.image(icon, r, have || next ? WHITE : Color{150, 158, 168, 190});
            if (on) named = name;
            ++i;
        };
        for (int t = 0; t < kBuildingTypes; ++t) if (const BuildingType type = static_cast<BuildingType>(t); data_[type].level == n && world_->allowed(type)) show(render_.icon(type), nameOf(data_[type]) + "  ·  " + text::about(type));
        for (int t = 0; t < kUnitTypes; ++t) if (const UnitType type = static_cast<UnitType>(t); data_[type].tech == n && world_->allowed(type)) show(render_.icon(type), nameOf(data_[type]) + "  ·  " + text::about(type));
        if (i) y += static_cast<float>((i + kAcross - 1) / kAcross) * (cell * 0.75f + 5) + 6;
        for (const std::string& s : ui_.lines(text::perk(n), small, wide - 14)) { ui_.label(s, c.x + 7, y, small, theme::text); y += small + 6; }
        y += 6;
        if (n > 1) {
            const auto row = [&](const std::string& what, float v) { ui_.label(what, c.x + 7, y, small, theme::dim); ui_.label("+" + text::fixed((v - 1) * 100, 0) + "%", c.x + wide - 7, y, small, theme::blue, Ui::End, true); y += small + 6; };
            row(pick("صلابة القوات", "Unit health"), l.unitHp);
            row(pick("نيرانها", "Firepower"), l.unitDamage);
            row(pick("تكلفتها", "Unit cost"), l.unitCost);
            row(pick("سرعة الإنتاج", "Production"), l.speed);
            row(pick("صلابة المباني", "Buildings"), l.buildingHp);
        }
        const float foot = c.y + high - (in_.touch ? 46.0f : 38.0f);
        if (!have) ui_.label(text::money(l.research) + "  ·  " + text::seconds(l.researchTime), c.x + wide / 2, foot - 22, 15, next ? theme::gold : theme::dim, Ui::Centre, true);
        if (next && me.research >= 0) {
            ui_.bar({c.x + 8, foot + 14, wide - 16, 8}, me.research, theme::blue);
            ui_.label(text::fixed(me.research * 100, 0) + "%", c.x + wide / 2, foot - 6, 14, theme::blue, Ui::Centre, true);
        } else if (next && world_->mayResearch() && ui_.button("learn", pick("ابدأ", "Begin"), {c.x + 6, foot, wide - 12, in_.touch ? 40.0f : 32.0f}, 17, world_->canResearch(me_) == Result::Ok)) research();
    }
    const Result r = world_->canResearch(me_);
    const std::string hint = !named.empty() ? named : !world_->mayResearch() ? pick("المستوى ثابت في هذه المهمة", "The level is fixed in this mission")
                           : r == Result::NeedsBuilding ? pick("للارتقاء ابنِ مركز الأبحاث أولًا", "Build a research centre first to go on")
                           : r == Result::NeedsHq ? pick("للارتقاء طوّر مقر القيادة أولًا إلى المستوى ", "Upgrade headquarters first, to level ") + std::to_string(me.tech) : "";
    ui_.label(hint, box.x + 16, box.y + box.height - 52, 16, named.empty() ? theme::amber : theme::gold, Ui::Start, true);
    ui_.label(pick("تترقى المباني تلقائيًا. لتصنيع معدات سابقة اختر الطراز من قائمة الوحدات.", "Buildings upgrade automatically. Choose a model in Units to produce earlier equipment."), box.x + 16, box.y + box.height - 28, in_.touch ? 14.0f : 15.0f, theme::dim);
}

// Rows use the same model keys as saved units and paid queue items. The matrix
// keeps all seven generations in view, including on narrow touch screens.
void Game::drawArsenal(Rectangle box) {
    using T = UnitType;
    constexpr T order[] = {T::Rifle,T::AntiTank,T::Scout,T::Sentinel,T::LightTank,T::Mbt,T::HeavyTank,T::Recon,T::Ifv,T::Artillery,T::AntiAir,
        T::Rockets,T::Walker,T::Lance,T::ScoutDrone,T::Drone,T::Ucav,T::Watch,T::Lift,T::Helicopter,T::Fighter,T::Bomber,T::SeaDrone,T::PatrolBoat,T::LandingShip,
        T::Frigate,T::Submarine,T::Destroyer,T::Tanker,T::Extractor};
    static_assert(std::size(order)==kUnitTypes);
    std::vector<T> rows;
    for (T t:order) if(world_->allowed(t)) rows.push_back(t);
    if(rows.empty()) {
        ui_.label(pick("الإنتاج غير متاح لهذه المهمة","No production in this mission"),box.x+16,box.y+70,17,theme::dim);
        return;
    }
    if(std::find(rows.begin(),rows.end(),choice_)==rows.end()) {
        choice_=rows.front(); choiceLevel_=data_[choice_].tech;
    }
    const Player& p=world_->player(me_);
    const float x=box.x+12, top=box.y+55, width=box.width-24, bottom=box.y+box.height-103;
    const float title=std::min(214.f,width*.245f), col=(width-title)/kLevels;
    const int visible=std::max(1,int((bottom-top-30)/55));
    const int last=std::max(0,int(rows.size())-visible);
    if(ui_.over(box) && in_.wheel) firstRow_+=in_.wheel>0?-1:1;
    if(ui_.button("earlier-types",pick("السابق","Prev"),{x+164,box.y+8,72,36},14)) firstRow_-=visible;
    if(ui_.button("later-types",pick("التالي","Next"),{x+242,box.y+8,72,36},14)) firstRow_+=visible;
    firstRow_=std::clamp(firstRow_,0,last);
    ui_.label(pick("في الخدمة / الطلبات","Owned / queued"),x,top,14,theme::dim);
    for(int l=1;l<=kLevels;++l)
        ui_.label(text::level(l),x+title+(l-.5f)*col,top,14,l<=p.tech?theme::gold:theme::dim,Ui::Centre,true);
    struct Cell {int owned=0,queued=0; float progress=0; EntityId factory=0; float remaining=-1;};
    Cell grid[kUnitTypes][kLevels+1]{};
    for(const Unit& u:world_->units()) if(u.alive && u.owner==me_) ++grid[int(u.type)][u.level].owned;
    for(const Building& b:world_->buildings()) if(b.alive && b.owner==me_) {
        int line=0;
        for(const QueueItem& q:b.queue){
            Cell& c=grid[int(q.type)][q.level];
            ++c.queued;
            if(!c.factory || b.id==inspected_) c.factory=b.id;
            if(line++ < world_->def(b).lines && q.progress>=c.progress) {
                c.progress=q.progress;
                const float speed=world_->def(b).speed*p.powerFactor()*world_->support(me_,b.pos);
                c.remaining=(1-q.progress)*data_.at(q.type,q.level).buildTime/std::max(.01f,speed);
            }
        }
    }
    for(int row=0;row<visible && row+firstRow_<int(rows.size());++row){
        T t=rows[row+firstRow_];
        const float y=top+26+55*row;
        ui_.image(render_.icon(t),{x,y+4,47,40});
        const auto name=nameOf(data_[t]);
        const float size=std::min(16.f,14.f*(title-55)/std::max(1.f,ui_.width(name,14,true)));
        ui_.label(name,x+50,y+15,size,choice_==t?theme::gold:theme::text,Ui::Start,true);
        for(int l=1;l<=kLevels;++l) {
            const auto& d=data_.at(t,l);
            const Rectangle r{x+title+(l-1)*col,y,col-4,51};
            if(l<d.tech) { ui_.label("-",r.x+r.width/2,y+14,14,theme::dim,Ui::Centre);continue; }
            const Cell& c=grid[int(t)][l];
            const bool locked=l>p.tech, chosen=t==choice_ && l==choiceLevel_;
            const std::string id="model:"+d.id+":"+std::to_string(l);
            const bool hover=ui_.hot(id,r);
            ui_.box(r,locked?Color{18,24,31,255}:chosen?Color{24,66,83,255}:Color{32,43,53,255},
                    chosen?theme::gold:hover?theme::blue:Color{59,75,87,255});
            const float mid=r.x+r.width*.5f;
            ui_.label(text::money(d.cost),mid,y+4,15,locked?theme::dim:theme::gold,Ui::Centre,true);
            if(locked) {
                DrawRectangleRec(ui_.px({mid-6,y+33,12,9}),theme::dim);
                DrawRectangleLinesEx(ui_.px({mid-4,y+27,8,9}),2,theme::dim);
            }else{
                ui_.label(std::to_string(c.owned)+" / "+std::to_string(c.queued),mid,y+25,14,c.queued?theme::green:theme::text,Ui::Centre);
                if(c.progress>0)ui_.bar({r.x+2,y+47,r.width-4,3},c.progress,theme::green);
            }
            if(hover && in_.pressed(Input::Left)){ choice_=t; choiceLevel_=l; }
        }
    }
    const auto& d=data_.at(choice_,choiceLevel_);
    const Cell& cell=grid[int(choice_)][choiceLevel_];
    const Building* factory=nullptr;
    Result why=choiceLevel_>p.tech?Result::NeedsTech:Result::NeedsBuilding;
    const auto* selected=selectedBuilding();
    if(choiceLevel_<=p.tech) for(const Building& b:world_->buildings()) {
        if(!b.alive || b.owner!=me_ || b.type!=d.producer || !b.done()) continue;
        const Result r=world_->canProduce(me_,b,choice_,choiceLevel_,batch_);
        if(r!=Result::Ok){if(!factory) why=r;continue;}
        if(!factory || selected==&b || b.queue.size()*world_->def(*factory).lines<factory->queue.size()*world_->def(b).lines)factory=&b;
        if(selected==&b)break;
    }
    ui_.label(nameOf(d)+"  ·  "+text::level(choiceLevel_)+"  ·  "+nameOf(data_[d.producer]),x,bottom,16,theme::gold,Ui::Start,true);
    const std::string stats="HP "+text::fixed(d.hp,0)+pick("   قوة ","   ATK ")+text::fixed(d.weapon.damage,0)+pick("   سرعة ","   SPD ")+text::fixed(d.speed,1)+"   ·   "+text::seconds(d.buildTime);
    ui_.label(stats,x,bottom+24,14,theme::text);
    const std::string note=choiceLevel_>p.tech?pick("يتطلب ","Requires ")+text::level(choiceLevel_):!factory?text::result(why):
        cell.remaining>=0?pick("المتبقي لأول وحدة ","First ready in ")+text::seconds(cell.remaining):pick("متاح للإنتاج","Ready to produce");
    ui_.label(note,x,bottom+53,15,factory?theme::green:theme::amber);
    const float end=x+width;
    const float available = width - 314 - 360;
    if (render_.preview().id && available > 60) {
        const float w = std::min(150.f, available);
        ui_.image(render_.preview(), {end-320-w,bottom,w,w*.625f});
    }
    if(ui_.button("batch-minus","-",{end-314,bottom+2,46,40},20)) batch_=std::max(1,batch_-1);
    ui_.label(std::to_string(batch_),end-239,bottom+8,20,theme::gold,Ui::Centre);
    if(ui_.button("batch-plus","+",{end-211,bottom+2,46,40},20)) batch_=std::min(World::kQueueMax,batch_+1);
    ui_.label(text::money(d.cost*batch_)+" MC",end-76,bottom+11,17,theme::gold,Ui::Centre);
    if(ui_.button("batch-order",pick("إنتاج","Produce"),{end-154,bottom+48,154,42},16,factory!=nullptr)){
        if(!factory)fail(why);
        else {
            Command c; c.type=CommandType::Produce;c.target=factory->id;c.what=static_cast<uint8_t>(choice_);
            c.cx=choiceLevel_;c.cy=batch_;send(c);
        }
    }
    if(cell.factory && ui_.button("batch-cancel",pick("إلغاء وحدة","Cancel one"),{end-314,bottom+48,154,42},15)){
        Command c;c.type=CommandType::CancelProduction;c.target=cell.factory;c.what=static_cast<uint8_t>(choice_);c.cx=choiceLevel_;send(c);
    }
}

// Compare the same unit across generations. This view never issues orders.
void Game::drawInspection(Rectangle box) {
    const float x = box.x + 12, y = box.y + 56, width = box.width - 24;
    const float h = box.height - 126, stats = std::min(328.f, width * .33f);
    const Rectangle stage{x + stats + 12, y, width - stats - 12, h};
    ui_.box(stage, {16,27,37,255}, {61,82,98,255});
    const float cx = stage.x + stage.width / 2, cy = stage.y + h / 2;
    const Color line{33,51,65,255};
    for (float i = 0; i < stage.width / 2 - 2; i += 36) {
        for (float sign : {-1.f,1.f})
            DrawRectangleRec(ui_.px({cx + i * sign,y+1,1,h-2}), line);
    }
    for (float i = 0; i < h / 2 - 2; i += 36) {
        for (float sign : {-1.f,1.f})
            DrawRectangleRec(ui_.px({stage.x+1,cy + i * sign,stage.width-2,1}), line);
    }
    const float w = std::min(h * 1.6f, stage.width);
    const Rectangle base = ui_.px({cx, cy + w * .112f, 0, 0});
    for (int i = 0; i < 8; ++i) {
        const float r = w * ui_.scale() * (.31f - .017f * i);
        DrawEllipse(int(base.x), int(base.y), r, r * .26f, {0,4,8,28});
    }
    if (render_.preview().id) ui_.image(render_.preview(), {cx - w/2,cy - w*.3125f,w,w*.625f});
    const float controls = stage.x + stage.width - 12, bottom = y + h - 52;
    if (ui_.button("rotate-left",pick("يسار","Left"),{controls-260,bottom,72,40},15)) {
        previewYaw_ = wrapAngle(previewYaw_ + kPi / 6);
        spin_ = false;
    }
    if (ui_.button("spin",spin_ ? pick("تثبيت","Hold") : pick("تدوير","Spin"),{controls-182,bottom,104,40},15,spin_))
        spin_ = !spin_;
    if (ui_.button("rotate-right",pick("يمين","Right"),{controls-72,bottom,72,40},15)) {
        previewYaw_ = wrapAngle(previewYaw_ - kPi / 6);
        spin_ = false;
    }

    const auto& d = data_.at(choice_,choiceLevel_);
    const auto& best = data_.at(choice_,kLevels);
    const bool locked = choiceLevel_ > world_->player(me_).tech;
    ui_.box({x,y,stats,h}, {19,29,39,255}, {61,82,98,255});
    const float left = x+18, right = x+stats-18;
    const auto name = nameOf(d);
    const float font = std::min(24.f, 20.f * (right-left) / std::max(1.f,ui_.width(name,20,true)));
    ui_.label(name,left,y+14,font,theme::gold,Ui::Start,true);
    ui_.label(nameOf(data_[d.producer]),left,y+50,16,theme::dim);
    ui_.label(text::level(choiceLevel_),stage.x+16,y+13,20,theme::gold,Ui::Start,true);
    ui_.label(locked ? pick("معاينة فقط","Preview only") : pick("مستوى مفتوح","Level unlocked"),
              stage.x+stage.width-16,y+15,16,locked ? theme::amber : theme::green,Ui::End,true);
    float row = y+84;
    const auto stat = [&](const std::string& label, float value, float cap, int digits) {
        ui_.label(label,left,row,16,theme::text);
        ui_.label(text::fixed(value,digits),right,row,17,theme::blue,Ui::End,true);
        ui_.bar({left,row+26,right-left,5},cap>0 ? std::min(1.f,value/cap) : 0.f,theme::blue);
        row += (h-174)/3;
    };
    stat(pick("التحمل","Health"),d.hp,best.hp,0);
    stat(pick("قوة الضربة","Damage"),d.weapon.damage,best.weapon.damage,0);
    stat(pick("السرعة","Speed"),d.speed,best.speed,1);
    ui_.label(pick("وقت الإنتاج الأساسي","Base build time"),left,y+h-76,15,theme::dim);
    ui_.label(text::seconds(d.buildTime),right,y+h-76,16,theme::text,Ui::End,true);
    ui_.label(pick("تكلفة الوحدة","Unit cost"),left,y+h-43,16,theme::text);
    ui_.label(text::money(d.cost)+" MC",right,y+h-45,19,theme::gold,Ui::End,true);

    const int first = data_[choice_].tech;
    const float cell = std::min(180.f,(width+6)/(kLevels-first+1));
    for (int l = first; l <= kLevels; ++l) {
        if (ui_.button("inspect-level:"+std::to_string(l),text::level(l),
                       {x+(l-first)*cell,y+h+12,cell-6,44},16,l==choiceLevel_))
            choiceLevel_ = l;
    }
}

// The catalogue is read-only, including when the player is browsing a locked level.
void Game::drawFacilities(Rectangle box) {
    using T = BuildingType;
    constexpr T order[] = {T::Hq,T::Research,T::Barracks,T::Factory,T::AirBase,T::Shipyard,T::Power,T::Radar,
                           T::Repair,T::Logistics,T::OilPump,T::Refinery,T::Turret,T::Sam};
    static_assert(std::size(order)==kBuildingTypes);
    const int tech=world_->player(me_).tech;
    const float x=box.x+12, y=box.y+56, width=box.width-24, h=box.height-126;
    const float list=std::min(390.f,width*.36f), col=(list+6)/2, row=(h+6)/7;
    for(int i=0;i<kBuildingTypes;i++) {
        const auto t=order[i];
        const auto& rule=data_[t];
        const Rectangle r{x+col*(i%2),y+row*(i/2),col-6,row-6};
        const bool hover=ui_.hot("facility:"+rule.id,r), chosen=facility_==t;
        ui_.box(r,chosen ? Color{29,56,76,255} : Color{23,33,44,255},
                chosen ? theme::gold : hover ? theme::blue : Color{57,73,88,255});
        if(chosen) DrawRectangleRec(ui_.px({r.x,r.y,3,r.height}),theme::gold);
        const float icon=std::min(r.height*1.22f,r.width*.34f);
        ui_.image(render_.icon(t),{r.x+4,r.y+(r.height-icon*.75f)/2,icon,icon*.75f});
        const auto name=nameOf(rule);
        const float font=std::min(16.f,16.f*(r.width-icon-16)/std::max(1.f,ui_.width(name,16,true)));
        ui_.label(name,r.x+icon+8,r.y+(r.height-font)/2-2,font,chosen?theme::gold:theme::text,Ui::Start,true);
        if (hover && in_.pressed(Input::Left)) {
            facility_=t;
            facilityLevel_=std::max(facilityLevel_,rule.level);
            ++ui_.presses;
        }
    }
    const Rectangle stage{x+list+12,y,width-list-12,h};
    ui_.box(stage,{14,25,36,255},{65,85,99,255});
    const float cx=stage.x+stage.width/2, cy=y+h/2, end=x+width;
    const float w=std::min(h*1.6f,stage.width);
    const Color grid{30,48,63,255};
    for(float i=stage.x+24;i<end-2;i+=32) DrawRectangleRec(ui_.px({i,y+1,1,h-2}),grid);
    for(float i=y+20;i<y+h-2;i+=32) DrawRectangleRec(ui_.px({stage.x+1,i,stage.width-2,1}),grid);
    const auto base=ui_.px({cx,cy+w*.111f,0,0});
    for(int i=0;i<7;++i) {
        const float r=w*ui_.scale()*(.35f-.021f*i);
        DrawEllipse(int(base.x),int(base.y),r,r*.36f,{0,4,8,26});
    }
    if(render_.preview().id) ui_.image(render_.preview(),{cx-w*.5f,cy-w*.3125f,w,w*.625f});
    const auto& d=data_.at(facility_,facilityLevel_);
    const bool locked=facilityLevel_>tech;
    const float start=stage.x+15;
    ui_.label(nameOf(d),start,y+9,21,theme::gold,Ui::Start,true);
    ui_.label(text::level(facilityLevel_),end-14,y+10,18,theme::text,Ui::End,true);
    ui_.label(locked ? pick("معاينة فقط","Preview only") : facilityLevel_==tech ?
              pick("المستوى الحالي","Current level") : pick("مستوى سابق","Earlier level"),
              end-14,y+37,14,locked?theme::amber:theme::green,Ui::End);
    ui_.label(pick("التحمل  ","Health  ")+text::fixed(d.hp,0),start,y+41,15,theme::text);
    ui_.label(pick("الطاقة  ","Power  ")+(d.power>0?std::string("+"):std::string())+std::to_string(d.power),
              start,y+64,15,d.power>0?theme::green:theme::dim);
    const float bottom=y+h-51;
    if (ui_.button("building-left",pick("يسار","Left"),{end-256,bottom,70,40},15)) {
        previewYaw_=wrapAngle(previewYaw_+kPi/6); spin_=false;
    }
    if (ui_.button("building-spin",spin_?pick("تثبيت","Hold"):pick("تدوير","Spin"),
                   {end-180,bottom,92,40},15,spin_)) spin_=!spin_;
    if (ui_.button("building-right",pick("يمين","Right"),{end-82,bottom,70,40},15)) {
        previewYaw_=wrapAngle(previewYaw_-kPi/6); spin_=false;
    }
    const float cell=(width+6)/kLevels;
    for(int l=1;l<=kLevels;l++) {
        Rectangle r{x+cell*(l-1),y+h+12,cell-6,44};
        if(l<data_[facility_].level) {
            ui_.box(r,theme::ink,{55,64,76,255});
            ui_.label(pick("غير متاح","Unavailable"),r.x+r.width/2,r.y+10,15,theme::dim,Ui::Centre);
        } else if(ui_.button("building-level:"+std::to_string(l),text::level(l),r,16,l==facilityLevel_))
            facilityLevel_=l;
    }
}
