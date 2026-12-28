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

namespace {
void padlock(const Ui& ui, float x, float y) {
    const Rectangle p = ui.px({x, y, 18, 14});
    DrawRing({p.x + p.width / 2, p.y}, p.width * 0.26f, p.width * 0.4f, 180, 360, 16, {104, 112, 122, 255});
    DrawRectangleRec(p, {104, 112, 122, 255});
}
std::string about(Difficulty level) {
    const std::string words[] = {pick("قوات العدو أقل بالثلث، ورصيدك عند البداية أكبر بالنصف", "A third fewer enemy troops, and half as much money again to start with"),
                                 pick("كما صُممت المهمة", "The mission as it was designed"), pick("قوات العدو أكثر بالربع وقائدها أمهر، دون موارد إضافية", "A quarter more enemy troops under a better commander, without extra resources")};
    return words[static_cast<int>(level)];
}
}  // namespace

// Where the missions take place, and the area of the chosen one.
void CampaignScreen::drawMap(Ui& ui, const Texture2D& country, Rectangle r, float time) const {
    const auto& all = campaign_.missions;
    const Rectangle view = ui.px(r);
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
}

// A phone has the height for the list, and beside it the story and the objectives next to each other. The map takes what is left.
CampaignScreen::Choice CampaignScreen::drawLow(Ui& ui, Input& in, const Texture2D& country, float time) {
    const auto& all = campaign_.missions;
    Choice choice = Choice::None;
    const float w = ui.w(), top = 60, bottom = ui.h() - 8, list = 296, row = (bottom - top - 14) / static_cast<float>(all.size());
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {4, 7, 11, 175});
    ui.label(pick("الحملة", "Campaign"), 26, 4, 34, theme::gold, Ui::Start, true);
    if (ui.button("back", pick("القائمة الرئيسية", "Main menu"), {w - 24 - 190, 7, 190, 46}, 17) || in.keyPressed(KEY_ESCAPE)) choice = Choice::Back;
    ui.star(w - 240, 30, 13, true);
    ui.label(std::to_string(progress_.total()) + " / " + std::to_string(most()), w - 262, 14, 23, theme::gold, Ui::End, true);

    ui.panel({24, top, list, bottom - top});
    for (size_t i = 0; i < all.size(); ++i) {
        const Rectangle r{31, top + 7 + row * static_cast<float>(i), list - 14, row - 5};
        const bool open = unlocked(i), now = i == chosen_, hover = open && ui.hot("mission:" + all[i].id, r);
        ui.box(r, now ? Color{24, 56, 86, 245} : hover ? Color{46, 56, 67, 245} : Color{17, 21, 27, 235}, now ? theme::blue : hover ? theme::gold : Color{60, 68, 78, 255});
        ui.label(std::to_string(i + 1), r.x + 22, r.y + r.height / 2 - 18, 25, now ? theme::gold : open ? theme::goldDim : Color{74, 80, 88, 255}, Ui::Centre, true);
        ui.label(pick(all[i].nameAr, all[i].nameEn), r.x + 42, r.y + r.height / 2 - 14, 18, now ? WHITE : open ? theme::text : Color{104, 112, 122, 255}, Ui::Start, true);
        if (open) for (int k = 0; k < 3; ++k) ui.star(r.x + r.width - 48 + 17 * static_cast<float>(k), r.y + r.height / 2, 7.5f, progress_.of(all[i].id) > k);
        else padlock(ui, r.x + r.width - 34, r.y + r.height / 2 - 5);
        if (open && ui.clicked(r)) { chosen_ = i; ++ui.presses; }
    }

    const MissionDef& m = chosen();
    const float x = 24 + list + 10, wide = w - 24 - x;
    ui.panel({x, top, wide, bottom - top});
    ui.label(pick(m.nameAr, m.nameEn), x + 20, top + 6, 27, theme::gold, Ui::Start, true);
    ui.label(pick(m.placeAr, m.placeEn), x + 20, top + 43, 16, theme::blue, Ui::Start, true);
    const std::string rules[] = {pick("كسب المهمة", "Win it"), pick("كل الإضافية", "All bonuses"), pick("خلال ", "Within ") + text::clock(m.par)};
    for (int i = 0; i < 3; ++i) {
        const float sx = x + wide - 66 - 112 * static_cast<float>(2 - i);
        ui.star(sx, top + 24, 11, progress_.of(m.id) > i);
        ui.label(rules[i], sx, top + 41, 14, theme::dim, Ui::Centre);
    }

    // The largest letters that leave everything on the screen.
    const float body = top + 78, room = bottom - 108 - body, half = (wide - 60) / 2, s = ui.scale();
    const auto& story = text::lang == text::Lang::Ar ? m.briefAr : m.briefEn;
    const auto paid = [](const Goal& g) { return g.reward ? "+" + text::money(g.reward) : std::string(); };
    const auto width = [&](const Goal& g, float size) { return half - 28 - (g.reward ? ui.width(paid(g), size, true) + 10 : 0); };
    float size = 17;
    for (; size > 13; size -= 0.5f) {
        float a = 0, b = 2 * (size + 16);
        for (const std::string& p : story) a += static_cast<float>(ui.lines(p, size, half).size()) * size * 1.42f + 7;
        for (const Goal& g : m.goals) b += static_cast<float>(ui.lines(pick(g.ar, g.en), size, width(g, size)).size()) * size * 1.42f + 5;
        if (std::max(a, b) <= room) break;
    }
    float y = body;
    for (const std::string& p : story) y += ui.paragraph(p, x + 20, y, size, theme::text, half) + 7;
    if (const float high = std::min(body + room - y - 4, half * static_cast<float>(map_.h) / static_cast<float>(map_.w)); high > 110) {
        const float across = high * static_cast<float>(map_.w) / static_cast<float>(map_.h);
        drawMap(ui, country, {x + 20 + (half - across) / 2, y + 4, across, high}, time);
    }
    const float gx = x + 40 + half;
    y = body - 2;
    for (const bool bonus : {false, true}) {
        if (bonus) y += 6;
        ui.label(bonus ? pick("أهداف إضافية", "Bonus objectives") : pick("الأهداف", "Objectives"), gx, y, size + 1, theme::gold, Ui::Start, true);
        y += size + 10;
        for (const Goal& g : m.goals) {
            if (g.bonus != bonus) continue;
            if (bonus) ui.star(gx + 9, y + size * 0.7f, 6.5f, true);
            else DrawPoly(Vector2{ui.px({gx + 9, 0, 0, 0}).x, (y + size * 0.66f) * s}, 4, 5.5f * s, 0, theme::gold);
            if (g.reward) ui.label(paid(g), gx + half, y, size, theme::green, Ui::End, true);
            y += ui.paragraph(pick(g.ar, g.en), gx + 24, y, size, theme::text, width(g, size)) + 5;
        }
    }

    ui.label(about(level), x + 20, bottom - 96, 15, theme::dim);
    const std::string names[] = {pick("سهل", "Easy"), pick("متوسط", "Normal"), pick("صعب", "Hard")};
    const char* ids[] = {"level:easy", "level:normal", "level:hard"};
    const float each = (half - 16) / 3;
    for (int i = 0; i < 3; ++i)
        if (ui.button(ids[i], names[i], {x + 20 + (each + 8) * static_cast<float>(i), bottom - 66, each, 52}, 18, static_cast<int>(level) == i)) level = static_cast<Difficulty>(i);
    if (ui.button("begin", pick("ابدأ المهمة", "Start mission"), {gx, bottom - 66, half, 52}, 24, true) || in.keyPressed(KEY_ENTER)) choice = Choice::Start;
    return choice;
}

CampaignScreen::Choice CampaignScreen::draw(Ui& ui, Input& in, const Texture2D& country, float time) {
    if (ui.touch()) return drawLow(ui, in, country, time);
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
        else padlock(ui, r.x + r.width - 38, r.y + row / 2 - 10);
        if (open && ui.clicked(r)) { chosen_ = i; ++ui.presses; }
    }

    // Where they take place.
    const float mx = 24 + list + 16, mw = ui.w() - side - 24 - 16 - mx, mh = std::min(mw * static_cast<float>(map_.h) / static_cast<float>(map_.w), 590.0f), mapw = mh * static_cast<float>(map_.w) / static_cast<float>(map_.h);
    ui.panel({mx, top, mw, mh + 16});
    drawMap(ui, country, {mx + (mw - mapw) / 2 + 8, top + 8, mapw - 16, mh}, time);
    const float s = ui.scale();
    const MissionDef& m = chosen();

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
    if (bottom - ly > 110) ui.label(about(level), mx + mw / 2, ly + (bottom - ly > 150 ? 124.0f : 88.0f), 15, theme::dim, Ui::Centre);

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
