// Cities and the land around them: the window that tells the state of a city, the news about it, the coloured cells and
// districts while a building is being placed, and the last picture of a war: the fall of a headquarters.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "Game.h"
#include "raymath.h"

using namespace gc;
using text::pick;

namespace {
template <class T> std::string nameOf(const T& t) { return pick(t.nameAr, t.nameEn); }
Color fade(Color c, float a) { c.a = static_cast<unsigned char>(static_cast<float>(c.a) * std::clamp(a, 0.0f, 1.0f)); return c; }
constexpr Color kDistricts[] = {{255, 176, 64, 255}, {255, 104, 92, 255}, {96, 176, 255, 255}};
constexpr uint8_t kNotMine = 9, kTaken = 8;  // instead of a state that was told: another player's; taken, and not yet in order
std::string percent(float v) { return text::fixed(v * 100, 0) + "%"; }
}  // namespace

std::string Game::districtName(District d) {
    switch (d) {
    case District::Industrial: return pick("المنطقة الصناعية", "Industrial area");
    case District::Military: return pick("المنطقة العسكرية", "Military area");
    case District::Logistics: return pick("المنطقة اللوجستية", "Logistics area");
    case District::None: break;
    }
    return "";
}

Color Game::readyColor(float ready) { return ready < World::kServices ? theme::red : ready < 0.8f ? theme::amber : theme::green; }

// ---------------------------------------------------------------- the state of a city

// The city under the cursor: its name or its middle.
int Game::cityAt(Vector2 m) const {
    Vec2 on;
    const bool onMap = groundAt(m, on);
    for (size_t i = 0; i < map_.sites.size(); ++i) {
        const Site& s = map_.sites[i];
        if (s.isProtected || !world_->open(s.pos)) continue;
        const Vector2 p = screen(s.pos), dot{p.x - m.x, p.y - m.y};
        const float near = (in_.touch ? 26.0f : 14.0f) * ui_.scale();
        if ((onMap && rig_.distance < kTactical && distance(on, s.pos) < s.radius() * 0.8f) || dot.x * dot.x + dot.y * dot.y < near * near) return static_cast<int>(i);
        if (i < plates_.size() && plates_[i].width > 0 && CheckCollisionPointRec(m, plates_[i])) return static_cast<int>(i);
    }
    return -1;
}

void Game::drawCity() {
    const size_t i = static_cast<size_t>(city_);
    const Site& site = map_.sites[i];
    const SiteState& st = world_->siteStates()[i];
    const Rectangle r = panelBox();
    ui_.panel(r);
    const float x = r.x + 16, y = r.y + 8, end = r.x + r.width - 14, gap = in_.touch ? 21 : 24, half = r.x + r.width / 2 + 8;
    ui_.label(nameOf(site), x, y, 22, theme::gold, Ui::Start, true);
    const std::string owner = st.owner == kNeutral ? pick("لا أحد يسيطر عليها", "Held by nobody") : st.owner == me_ ? pick("تحت سيطرتك", "Under your control") : pick("تحت سيطرة ", "Held by ") + who(st.owner);
    ui_.label(owner, end, y + 3, 15, st.owner == kNeutral ? theme::dim : st.owner == me_ ? theme::green : world_->allied(st.owner, me_) ? theme::blue : theme::red, Ui::End);
    const bool harmed = world_->harmed(i);
    const Color tone = readyColor(st.ready);
    ui_.label(pick("جاهزية المدينة ", "City readiness ") + percent(st.ready), x, y + 31, 16, tone, Ui::Start, true);
    ui_.bar({x + 196, y + 38, r.width - 420, 9}, st.ready, tone);
    ui_.label(harmed ? pick("تحت النار", "Under fire") : st.ready < 1 ? pick("تتعافى", "Recovering") : pick("تعمل كاملة", "In full order"), end, y + 31, 15, harmed ? theme::red : st.ready < 1 ? theme::amber : theme::green, Ui::End, true);
    float line = y + 34 + gap + 2;
    const Money now = world_->siteIncome(i), full = world_->siteWorth(i);
    ui_.label(pick("الدخل ", "Income ") + text::fixed(static_cast<float>(now) / kCredit) + pick(" من ", " of ") + text::fixed(static_cast<float>(full) / kCredit, 0) + pick(" في الثانية", " per second"), x, line, 15, now < full ? theme::amber : theme::text);
    const std::string works = site.port && site.airport ? pick("الميناء والمطار: ", "Port and airport: ") : site.port ? pick("الميناء: ", "Port: ") : site.airport ? pick("المطار: ", "Airport: ") : "";
    const bool services = world_->services(i);
    if (!works.empty()) ui_.label(works + (services ? pick("تعمل", "working") : pick("متوقفة", "stopped")), half, line, 15, services ? theme::text : theme::red);
    line += gap;
    const bool ours = st.owner != kNeutral && world_->allied(st.owner, me_);
    const float help = 0.6f + 0.4f * st.ready;
    ui_.label(ours ? pick("إنتاج المصانع حولها والإصلاح ", "Factories and repairs around it ") + percent(help) : st.owner == kNeutral ? pick("سيطر عليها بقوات برية", "Take it with ground forces")
                   : pick("مبانيك حولها تعمل بنسبة ", "Your buildings around it work at ") + percent(0.6f), x, line, 15, ours && help < 0.99f ? theme::amber : theme::text);
    ui_.label(st.owner != me_ ? pick("أراضي البناء لمن يسيطر عليها", "Land for building goes to its holder") : services ? pick("أراضي البناء حولها: مفتوحة", "Land around it: open for building") : pick("أراضي البناء حولها: متوقفة", "Land around it: closed"),
              half, line, 15, st.owner != me_ ? theme::dim : services ? theme::text : theme::red);
    if (!in_.touch) ui_.label(pick("المدينة لا تُدمّر أبدًا. تتعافى حين يتوقف القتال فيها", "A city is never destroyed. It recovers when the fighting there has stopped"), x, line + gap - 1, 13, theme::dim);
}

// Once a second: what the player has to know about the cities on his side.
void Game::watchCities() {
    cityNews_.resize(map_.sites.size(), 0);
    for (size_t i = 0; i < map_.sites.size(); ++i) {
        const SiteState& s = world_->siteStates()[i];
        const uint8_t state = s.ready < World::kServices ? 2 : s.ready < 0.8f ? 1 : 0;
        const uint8_t before = cityNews_[i];
        if (s.owner != me_) { cityNews_[i] = kNotMine; continue; }
        if (before >= kTaken) { cityNews_[i] = s.ready < 1 ? kTaken : 0; continue; }  // the news of its capture says enough
        const std::string city = nameOf(map_.sites[i]);
        if (state > before) {
            say(state == 2 ? city + pick(": الخدمات متوقفة والدخل منخفض", ": services have stopped, little income") : city + pick(" تحت الضغط: الجاهزية ", " under pressure: readiness ") + percent(s.ready), state == 2 ? theme::red : theme::amber);
            cityNews_[i] = state;
        } else if (before && s.ready >= 1) {
            say(city + pick(" تعافت وتعمل كاملة", " has recovered and is in full order"), theme::green);
            cityNews_[i] = 0;
        } else if (before == 2 && s.ready > World::kServices + 0.1f) {
            say(city + pick(": عادت الخدمات", ": services are back"), theme::green);
            cityNews_[i] = 1;
        }
    }
}

// ---------------------------------------------------------------- land for building

// On the ground: how far one may build, the districts of one's cities, and the cells around the new building.
void Game::drawLand() {
    const BuildingType t = *placing_;
    const BuildingDef& d = data_[t];
    const Vec2 middle{static_cast<float>(placeX_) + static_cast<float>(d.w) / 2, static_cast<float>(placeY_) + static_cast<float>(d.h) / 2};
    for (const Building& b : world_->buildings())
        if (b.alive && b.owner == me_ && b.done() && distance(b.pos, middle) < 34) render_.ring(b.pos, world_->buildRange(me_, b.type), {90, 160, 230, 70}, 0.06f);
    const District own = World::districtFor(t);
    for (size_t i = 0; i < map_.sites.size(); ++i) {
        const Site& s = map_.sites[i];
        if (s.isProtected || world_->siteStates()[i].owner != me_ || !world_->open(s.pos)) continue;
        const bool open = world_->services(i);
        for (size_t k = 0; k < 3; ++k) {
            const bool fits = static_cast<District>(k) == own;
            render_.arc(s.pos, s.zone(), s.cuts[k], s.cuts[(k + 1) % 3], open ? fade(kDistricts[k], fits ? 0.9f : 0.4f) : Color{190, 60, 50, 120}, fits ? 0.22f : 0.1f);
        }
    }
    if (rig_.distance > 90) return;
    // The cells are looked up again when the building moves and twice a second.
    constexpr int kAround = 7;
    if (landX_ != placeX_ || landY_ != placeY_ || landType_ != t || time_ - landTime_ > 0.5) {
        landX_ = placeX_; landY_ = placeY_; landType_ = t; landTime_ = time_;
        land_.clear();
        for (int y = placeY_ - kAround; y < placeY_ + d.h + kAround; ++y)
            for (int x = placeX_ - kAround; x < placeX_ + d.w + kAround; ++x) {
                const Vec2 c{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f};
                const float far = distance(c, middle) / (static_cast<float>(kAround) + static_cast<float>(d.w) / 2);
                if (far > 1 || !map_.inside(x, y)) continue;
                const bool here = x >= placeX_ && y >= placeY_ && x < placeX_ + d.w && y < placeY_ + d.h, lane = !here && x >= placeX_ - 1 && y >= placeY_ - 1 && x <= placeX_ + d.w && y <= placeY_ + d.h;
                const World::Land land = world_->land(x, y);
                Color tone = land == World::Land::Free ? Color{84, 214, 120, 255} : land == World::Land::Slope ? Color{255, 190, 60, 255} : land == World::Land::Taken ? Color{255, 120, 60, 255} : Color{214, 50, 46, 255};
                if (d.coast && land != World::Land::Taken && map_.terrain(map_.index(x, y)) == Terrain::Sea) tone = {70, 160, 235, 255};
                if (!lane && !here && !world_->inReach(me_, c)) tone = {150, 156, 164, 255};
                land_.push_back({x, y, fade(tone, here ? 0.62f : lane ? 0.40f : 0.24f * (1 - far * far) + 0.05f), here});
            }
    }
    render_.cells(land_);
}

// What the spot costs, and what it is good for: under the cursor, or in the box of a phone.
std::vector<std::pair<std::string, Color>> Game::placeWords() const {
    const BuildingType t = *placing_;
    std::vector<std::pair<std::string, Color>> out;
    const float work = world_->earthworks(t, placeX_, placeY_);
    const Money price = world_->cost(t, placeX_, placeY_, world_->player(me_).tech);
    const bool land = placeResult_ == Result::Ok || placeResult_ == Result::NoFunds || placeResult_ == Result::Busy || placeResult_ == Result::TooFar || placeResult_ == Result::CityDown;
    if (!land) return out;
    out.push_back({text::money(price) + " MC  ·  " + text::seconds(world_->buildTime(t, placeX_, placeY_)), price > world_->player(me_).ledger.balance() ? theme::red : theme::text});
    if (work > 0) out.push_back({pick("تسوية الأرض +", "Levelling the ground +") + text::money(price - data_.at(t, world_->player(me_).tech).cost) + " MC", theme::amber});
    const District here = map_.district({static_cast<float>(placeX_) + static_cast<float>(data_[t].w) / 2, static_cast<float>(placeY_) + static_cast<float>(data_[t].h) / 2});
    if (here != District::None) {
        const bool fits = here == World::districtFor(t);
        out.push_back({districtName(here) + (fits ? pick(": بناء أسرع 30%", ": built 30% faster") : ""), fits ? theme::green : theme::dim});
    }
    return out;
}

// ---------------------------------------------------------------- the end

// The camera goes to the headquarters whose fall decided the war, before the result is shown.
void Game::finale(Vec2 at, PlayerId whose) {
    if (cinema == 0) return;
    const bool won = world_->won(me_);
    Shot s{News::Finale, at, won ? pick("سقط مقر قيادة العدو", "The enemy headquarters has fallen") : whose == me_ ? pick("سقط مقر قيادتك", "Your headquarters has fallen") : pick("سقط مقر القيادة", "A headquarters has fallen"),
           won ? pick("انتهت الحرب بالنصر", "The war is won") : pick("انتهت الحرب بالهزيمة", "The war is lost"), 0.6f};
    s.life = 7;
    s.good = won;
    if (in_.scripted()) std::printf("  FINALE %s\n", s.title.c_str());
    shot_ = s;
    shotEye_ = shotRig();
}
