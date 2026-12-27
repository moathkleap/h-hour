#include "Campaign.h"
#include <algorithm>
#include <cmath>
#include "Text.h"

using namespace gc;
using text::pick;

void CampaignScreen::open(const Progress& p, const std::string& id, bool after) {
    progress_ = p;
    const auto& all = campaign_.missions;
    chosen_ = 0;
    while (chosen_ + 1 < all.size() && progress_.won(all[chosen_].id)) ++chosen_;
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].id == id) chosen_ = after && i + 1 < all.size() && unlocked(i + 1) ? i + 1 : i;
}

CampaignScreen::Choice CampaignScreen::draw(Ui& ui, Input& in, const Texture2D& country, float time) {
    const auto& all = campaign_.missions;
    Choice choice = Choice::None;
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {4, 7, 11, 165});
    ui.label(pick("الحملة", "Campaign"), 26, 18, 40, theme::gold, Ui::Start, true);
    ui.label(pick("تحرير المملكة من القوة القرمزية، في ثماني مهام", "Eight missions to free the kingdom from the Crimson Force"), 28, 66, 17, theme::text);
    ui.star(ui.w() - 40, 46, 15, true);
    ui.label(std::to_string(progress_.total()) + " / " + std::to_string(most()), ui.w() - 64, 27, 27, theme::gold, Ui::End, true);

    // The missions, one below the other.
    const float list = 372, side = 486, top = 100, bottom = 876;
    ui.panel({24, top, list, bottom - top});
    const float row = (bottom - top - 20) / static_cast<float>(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        const MissionDef& m = all[i];
        const Rectangle r{34, top + 10 + row * static_cast<float>(i), list - 20, row - 6};
        const bool open = unlocked(i), now = i == chosen_, hover = open && ui.hot("mission:" + m.id, r);
        ui.box(r, now ? Color{24, 56, 86, 245} : hover ? Color{46, 56, 67, 245} : Color{17, 21, 27, 235}, now ? theme::blue : hover ? theme::gold : Color{60, 68, 78, 255});
        const Color tone = open ? theme::text : Color{104, 112, 122, 255};
        ui.label(std::to_string(i + 1), r.x + 28, r.y + row / 2 - 26, 32, now ? theme::gold : open ? theme::goldDim : Color{74, 80, 88, 255}, Ui::Centre, true);
        ui.label(pick(m.nameAr, m.nameEn), r.x + 56, r.y + row / 2 - 31, 20, now ? WHITE : tone, Ui::Start, true);
        ui.label(open ? pick(m.placeAr, m.placeEn) : pick("تُفتح بعد كسب المهمة السابقة", "Opens when the mission before it is won"), r.x + 56, r.y + row / 2, 14, open ? theme::dim : Color{96, 104, 114, 255});
        if (open) for (int k = 0; k < 3; ++k) ui.star(r.x + r.width - 62 + 21 * static_cast<float>(k), r.y + row / 2 - 3, 9, progress_.of(m.id) > k);
        else {  // a padlock
            const Rectangle p = ui.px({r.x + r.width - 38, r.y + row / 2 - 10, 18, 14});
            DrawRing({p.x + p.width / 2, p.y}, p.width * 0.26f, p.width * 0.4f, 180, 360, 16, {104, 112, 122, 255});
            DrawRectangleRec(p, {104, 112, 122, 255});
        }
        if (open && ui.clicked(r)) { chosen_ = i; ++ui.presses; }
    }

    // Where they take place.
    const float mx = 24 + list + 16, mw = ui.w() - side - 24 - 16 - mx, mh = std::min(mw * static_cast<float>(map_.h) / static_cast<float>(map_.w), 590.0f), mapw = mh * static_cast<float>(map_.w) / static_cast<float>(map_.h);
    ui.panel({mx, top, mw, mh + 16});
    const Rectangle view = ui.px({mx + (mw - mapw) / 2 + 8, top + 8, mapw - 16, mh});
    DrawTexturePro(country, {0, 0, static_cast<float>(country.width), static_cast<float>(country.height)}, view, {0, 0}, 0, {205, 212, 220, 255});
    const auto at = [&](Vec2 p) { return Vector2{view.x + p.x / static_cast<float>(map_.w) * view.width, view.y + p.y / static_cast<float>(map_.h) * view.height}; };
    const float s = ui.scale();
    const MissionDef& m = chosen();
    const Vector2 a = at(m.from), b = at(m.to);
    DrawRectangleRec({a.x, a.y, b.x - a.x, b.y - a.y}, {84, 164, 236, 34});
    DrawRectangleLinesEx({a.x, a.y, b.x - a.x, b.y - a.y}, std::max(1.0f, 1.6f * s), {120, 186, 240, 210});
    for (size_t i = 0; i + 1 < all.size(); ++i) {  // the way of the campaign
        const Vector2 p = at(all[i].pin), q = at(all[i + 1].pin);
        const float n = std::hypot(q.x - p.x, q.y - p.y);
        for (float d = 0; d < n; d += 9 * s) DrawCircleV({p.x + (q.x - p.x) * d / n, p.y + (q.y - p.y) * d / n}, 1.5f * s, unlocked(i + 1) ? Color{226, 186, 104, 220} : Color{190, 196, 204, 90});
    }
    for (size_t k = 0; k <= all.size(); ++k) {  // the chosen one last, on top of its neighbours
        const size_t i = k == all.size() ? chosen_ : k;
        if (k < all.size() && i == chosen_) continue;
        const Vector2 p = at(all[i].pin);
        const bool now = i == chosen_, done = progress_.won(all[i].id);
        const float r = (now ? 15.0f : 11.0f) * s;
        if (now) DrawCircleLinesV(p, r + (4 + 3 * std::sin(time * 4)) * s, theme::gold);
        DrawCircleV(p, r + 2 * s, {0, 0, 0, 210});
        DrawCircleV(p, r, !unlocked(i) ? Color{70, 76, 84, 255} : now ? theme::gold : done ? Color{52, 132, 78, 255} : Color{40, 92, 140, 255});
        ui.labelPx(std::to_string(i + 1), p.x, p.y, now ? 19.0f : 15.0f, now ? theme::ink : WHITE, true, {0, 0, 0, 0});
    }

    // How strong the enemy is, below the map.
    const float ly = top + mh + 34;
    ui.panel({mx, ly, mw, bottom - ly});
    ui.label(pick("مستوى الصعوبة", "Difficulty"), mx + mw / 2, ly + 10, 17, theme::dim, Ui::Centre, true);
    const std::string names[] = {pick("سهل", "Easy"), pick("متوسط", "Normal"), pick("صعب", "Hard")};
    const char* ids[] = {"level:easy", "level:normal", "level:hard"};
    const float bw = (mw - 48) / 3;
    for (int i = 0; i < 3; ++i)
        if (ui.button(ids[i], names[i], {mx + 16 + (bw + 8) * static_cast<float>(i), ly + 38, bw, 42}, 18, static_cast<int>(level) == i)) level = static_cast<Difficulty>(i);
    if (bottom - ly > 150) {  // and the stars won at each
        const auto it = progress_.stars.find(m.id);
        for (int i = 0; i < 3; ++i)
            for (int k = 0; k < 3; ++k) ui.star(mx + 16 + (bw + 8) * static_cast<float>(i) + bw / 2 + 26 * static_cast<float>(k - 1), ly + 100, 10, it != progress_.stars.end() && it->second[static_cast<size_t>(i)] > k);
    }
    const std::string about[] = {pick("قوات العدو أقل بالثلث، ورصيدك عند البداية أكبر بالنصف", "A third fewer enemy troops, and half as much money again to start with"),
                                 pick("كما صُممت المهمة", "The mission as it was designed"), pick("قوات العدو أكثر بالربع وقائدها أمهر، دون موارد إضافية", "A quarter more enemy troops under a better commander, without extra resources")};
    if (bottom - ly > 110) ui.label(about[static_cast<int>(level)], mx + mw / 2, ly + (bottom - ly > 150 ? 124.0f : 88.0f), 15, theme::dim, Ui::Centre);

    // The briefing.
    const float x = ui.w() - side - 24, wide = side - 44;
    ui.panel({x, top, side, bottom - top});
    float y = top + 14;
    ui.label(pick(m.nameAr, m.nameEn), x + 22, y, 29, theme::gold, Ui::Start, true);
    ui.label(pick(m.placeAr, m.placeEn), x + 22, y + 40, 16, theme::blue, Ui::Start, true);
    y += 72;
    for (const std::string& p : text::lang == text::Lang::Ar ? m.briefAr : m.briefEn) y += ui.paragraph(p, x + 22, y, 16, theme::text, wide) + 7;
    for (const bool bonus : {false, true}) {
        y += 9;
        ui.label(bonus ? pick("أهداف إضافية", "Bonus objectives") : pick("الأهداف", "Objectives"), x + 22, y, 17, theme::gold, Ui::Start, true);
        y += 27;
        for (const Goal& g : m.goals) {
            if (g.bonus != bonus) continue;
            if (bonus) ui.star(x + 32, y + 11, 6.5f, true);
            else DrawPoly(Vector2{ui.px({x + 32, 0, 0, 0}).x, (y + 10) * s}, 4, 5.5f * s, 0, theme::gold);
            const std::string paid = g.reward ? "+" + text::money(g.reward) : "";
            if (!paid.empty()) ui.label(paid, x + side - 20, y, 15, theme::green, Ui::End, true);
            y += ui.paragraph(pick(g.ar, g.en), x + 48, y, 15, theme::text, wide - 28 - (paid.empty() ? 0 : ui.width(paid, 15, true) + 10)) + 5;
        }
    }
    y = std::max(y + 10, bottom - 168);
    const std::string rules[] = {pick("كسب المهمة", "Win it"), pick("كل الإضافية", "All bonuses"), pick("خلال ", "Within ") + text::clock(m.par)};
    for (int i = 0; i < 3; ++i) {
        const float cx = x + side / 2 + (static_cast<float>(i) - 1) * 150;
        ui.star(cx, y + 12, 11, progress_.of(m.id) > i);
        ui.label(rules[i], cx, y + 28, 14, theme::dim, Ui::Centre);
    }
    if (ui.button("begin", pick("ابدأ المهمة", "Start mission"), {x + 22, bottom - 106, wide, 52}, 25, true) || in.keyPressed(KEY_ENTER)) choice = Choice::Start;
    if (ui.button("back", pick("القائمة الرئيسية", "Main menu"), {x + 22, bottom - 46, wide, 36}, 17) || in.keyPressed(KEY_ESCAPE)) choice = Choice::Back;
    return choice;
}
