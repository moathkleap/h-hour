// A match on a server: the ticks it tells are shown one after the other, and orders go to it instead of the battle here.
#include <algorithm>
#include <cmath>
#include "Game.h"

using namespace gc;
using text::pick;

namespace {
constexpr float kTop = 44;
Color bright(Color c) { return ColorBrightness(c, 0.35f); }
}  // namespace

void Game::offline() {
    line_ = nullptr;
    me_ = 0;
    for (size_t i = 0; i < Renderer::tones.size(); ++i) Renderer::tones[i] = static_cast<uint8_t>(i);
    render_.iconsFor(me_);
}

void Game::join(net::Client& line) {
    const bool again = line_ == &line && !world_->over();  // the connection was gone for a while
    const CameraRig rig = rig_;
    const float want = want_;
    opening_ = *line.opening;
    line.opening.reset();
    line_ = &line;
    me_ = opening_.me;
    for (size_t p = 0; p < opening_.seats.size(); ++p) Renderer::tones[p] = opening_.seats[p].slot;
    render_.iconsFor(me_);
    ai_.reset();
    world_ = std::make_unique<World>(data_, map_, net::setupOf(map_, opening_.seats));
    world_->mirror(me_, [&line](const Command& c) { line.command(c); });
    reader_ = std::make_unique<ViewReader>();
    if (!again) seats_.fill(Seat::Here);
    enter(false);
    starved_ = true;
    seen_ = again;
    if (again) { rig_ = rig; want_ = want; say(pick("عاد الاتصال بالخادم", "The connection is back"), theme::green); return; }
    lookAt(map_.sites[opening_.seats[me_].city].pos + Vec2{0, 2});
    say(pick("بدأت المباراة. لونك ", "The match has begun. Your colour is ") + Renderer::toneName(me_) + pick("، فكل ما بهذا اللون لك", ": everything in it is yours"), bright(Renderer::teamColor(me_)));
    say(pick("ابنِ محطة طاقة ثم ثكنة، وسيطر على المدن لزيادة الدخل", "Build a power station, then barracks, and take cities for income"), theme::gold);
    std::string friends;
    for (PlayerId p = 0; p < opening_.seats.size(); ++p) if (p != me_ && world_->allied(p, me_)) friends += (friends.empty() ? "" : pick("، ", ", ")) + who(p);
    if (!friends.empty()) say(pick("معك في الفريق: ", "On your team: ") + friends, theme::blue);
}

std::string Game::who(PlayerId p) const {
    if (!line_ || p >= opening_.seats.size()) return text::force(line_ && p != kNeutral ? static_cast<PlayerId>(1) : p);
    const net::Seat& s = opening_.seats[p];
    return s.name.empty() ? pick("قائد آلي ", "Computer ") + std::to_string(s.slot + 1) : s.name;
}

bool Game::advance() {
    if (!line_) {
        ai_->tick(*world_);
        if (pilot_) pilot_->tick(*world_);
        world_->tick();
        return true;
    }
    if (line_->views.empty()) return false;
    const std::string view = std::move(line_->views.front());
    line_->views.pop_front();
    if (!reader_->apply(view, *world_)) {  // cannot be repaired from here: ask for everything again
        std::printf("a view of the match makes no sense\n");
        retry_ = GetTime();
        line_->reconnect();
        return false;
    }
    if (!seen_) { seen_ = true; lookAt(home() + Vec2{0, 2}); }
    if (pilot_) pilot_->tick(*world_);
    return true;
}

void Game::hearLine() {
    for (const Result r : line_->refusals) fail(r);
    line_->refusals.clear();
    for (const net::Client::Report& r : line_->news) {
        if (r.player >= opening_.seats.size()) continue;
        const std::string name = who(r.player);
        Seat& s = seats_[r.player];
        switch (r.what) {
        case net::News::Lost: s = Seat::Away; if (r.player != me_) say(pick("انقطع اتصال ", "Connection lost: ") + name, theme::amber); break;
        case net::News::Back: s = Seat::Here; if (r.player != me_) say(pick("عاد إلى المباراة: ", "Back in the match: ") + name, theme::green); break;
        case net::News::Stand: s = Seat::Computer; if (r.player != me_) say(pick("قائد آلي يقود الآن قوات ", "A computer now commands the forces of ") + name, theme::amber); break;
        case net::News::Left: s = Seat::Left; if (r.player != me_) say(pick("غادر المباراة: ", "Left the match: ") + name, theme::amber); break;
        }
    }
    line_->news.clear();
}

// By the clock on the wall: the game's own stands still while the window is minimised.
void Game::tryAgain() {
    if (line_->phase() != net::Client::Phase::Lost || GetTime() - retry_ < 3) return;
    retry_ = GetTime();
    line_->reconnect();
}

// Twenty ticks a second, whatever the network does. A few are kept in hand, so that an uneven connection does not show;
// when more pile up, they are shown a little faster until the picture is up to date.
void Game::follow(float dt) {
    hearLine();
    tryAgain();
    auto& ready = line_->views;
    while (ready.size() > 40 && !world_->over()) { render_.settle(); tick(); }
    if (starved_ && ready.size() < 3) { alpha_ = 1; return; }
    starved_ = false;
    clock_ += std::min(dt, 0.25f) * (ready.size() > 8 ? 1.3f : ready.size() > 4 ? 1.06f : ready.size() < 2 ? 0.93f : 1.0f);
    while (clock_ >= kDt && !ready.empty() && !world_->over()) { clock_ -= kDt; tick(); }
    if (clock_ >= kDt) { clock_ = kDt; starved_ = true; }
    alpha_ = clock_ / kDt;
}

void Game::idle() {
    hearLine();
    tryAgain();
    while (line_ && !line_->views.empty() && !world_->over()) { render_.settle(); tick(); }
}

// Who plays, how many cities each holds, and what became of them.
void Game::drawPlayers() {
    const float row = 25, wide = 268, x = ui_.w() - side() - wide - 10, y = kTop + 10;
    std::vector<PlayerId> order;
    for (PlayerId p = 0; p < world_->playerCount(); ++p) order.push_back(p);
    const auto team = [&](PlayerId p) { return world_->player(p).team; };
    std::stable_sort(order.begin(), order.end(), [&](PlayerId a, PlayerId b) { return std::pair(!world_->allied(a, me_), team(a)) < std::pair(!world_->allied(b, me_), team(b)); });
    float high = 8;
    for (size_t i = 0; i < order.size(); ++i) high += row + (i && team(order[i]) != team(order[i - 1]) ? 7.0f : 0.0f);
    if (in_.touch && !goalsOpen_) {  // folded: a phone has little room
        playersBox_ = {x + wide - 150, y, 150, 40};
        ui_.capture(playersBox_);
        if (ui_.button("players", pick("اللاعبون ", "Players ") + std::to_string(order.size()), playersBox_, 16)) goalsOpen_ = true;
        drawLine();
        return;
    }
    playersBox_ = {x, y, wide, high};
    if (in_.touch && ui_.hot("players", playersBox_) && in_.pressed(Input::Left) && !paused_) { goalsOpen_ = false; audio_.play(synth::Cue::Click); }
    const Rectangle all = ui_.px(playersBox_);
    DrawRectangleRec(all, {8, 11, 15, 205});
    DrawRectangleRec({all.x, all.y, all.width, 2 * ui_.scale()}, theme::blue);
    ui_.capture(playersBox_);
    float at = y + 5;
    for (size_t i = 0; i < order.size(); ++i) {
        const PlayerId p = order[i];
        if (i && team(p) != team(order[i - 1])) {
            DrawRectangleRec(ui_.px({x + 10, at + 2, wide - 20, 1}), {90, 100, 112, 255});
            at += 7;
        }
        const bool out = world_->player(p).defeated;
        const Rectangle line{x, at, wide, row};
        if (ui_.hot("player:" + std::to_string(p), line) && !paused_) {
            DrawRectangleRec(ui_.px(line), {60, 72, 86, 140});
            if (in_.pressed(Input::Left) && !in_.touch) lookAt(map_.sites[opening_.seats[p].city].pos);  // where they started
        }
        DrawRectangleRec(ui_.px({x + 8, at + 6, 13, 13}), out ? Color{70, 76, 84, 255} : Renderer::teamColor(p));
        const std::string state = out ? pick("سقط", "fallen") : seats_[p] == Seat::Away ? pick("انقطع", "away") : seats_[p] == Seat::Computer || seats_[p] == Seat::Left ? pick("آلي", "computer") : "";
        std::string name = who(p);
        while (name.size() > 4 && ui_.width(name, 16, true) > 158) { while (name.size() > 1 && (name.back() & 0xC0) == 0x80) name.pop_back(); name.pop_back(); }
        ui_.label(name, x + 29, at, 16, out ? theme::dim : p == me_ ? theme::gold : world_->allied(p, me_) ? theme::blue : theme::text, Ui::Start, true);
        if (!state.empty()) ui_.label(state, x + wide - 36, at + 1, 14, out ? theme::red : theme::amber, Ui::End);
        ui_.label(std::to_string(siteCount(p)), x + wide - 10, at, 16, out ? theme::dim : bright(Renderer::teamColor(p)), Ui::End, true);
        at += row;
    }
    drawLine();
}

// What is wrong with the connection, or with the player.
void Game::drawLine() {
    const float middle = ui_.px({(ui_.w() - side()) / 2, 0, 0, 0}).x, s = ui_.scale();
    const net::Client::Phase now = line_->phase();
    if (now != net::Client::Phase::Battle) ui_.labelPx(pick("انقطع الاتصال بالخادم. جارٍ إعادة الاتصال…", "The connection is lost. Reconnecting…"), middle, 120 * s, 24, theme::red, true);
    else if (starved_ && seen_) ui_.labelPx(pick("بانتظار الخادم…", "Waiting for the server…"), middle, 120 * s, 20, theme::amber, true);
    else if (world_->player(me_).defeated) ui_.labelPx(pick("سقط مقر قيادتك. يمكنك متابعة المشاهدة، أو المغادرة من القائمة", "Your headquarters has fallen. Watch on, or leave from the menu"), middle, 120 * s, 20, theme::amber, true);
    if (in_.keyDown(KEY_F3)) ui_.label(text::fixed(line_->ping(), 0) + " ms", 16, ui_.h() - 52, 15, theme::dim);
}

Game::Exit Game::drawOnlineMenu() {
    const float cx = ui_.w() / 2;
    const float top = in_.touch ? (ui_.h() - 530) / 2 : 166;
    ui_.panel({cx - 190, top, 380, 530});
    ui_.label(pick("القائمة", "Menu"), cx, top + 10, 32, theme::gold, Ui::Centre, true);
    ui_.label(pick("المباراة مستمرة ولا تتوقف", "The match goes on"), cx, top + 54, 16, theme::amber, Ui::Centre);
    float y = top + 88;
    const auto place = [&] { const Rectangle r{cx - 160, y, 320, 46}; y += 52; return r; };
    if (ui_.button("resume", pick("متابعة المعركة", "Resume"), place(), 19)) paused_ = false;
    const bool a = ui_.slider("effects", pick("المؤثرات", "Effects"), place(), audio_.effects), b = ui_.slider("alerts", pick("التنبيهات", "Alerts"), place(), audio_.alerts), c = ui_.slider("music", pick("الموسيقى", "Music"), place(), audio_.music);
    bool changed = (a || b || c) && in_.pressed(Input::Left);
    const Rectangle two = place();
    if (cameraButton({two.x, two.y, two.width / 2 - 4, two.height})) changed = true;
    if (ui_.button("language", pick("English", "العربية"), {two.x + two.width / 2 + 4, two.y, two.width / 2 - 4, two.height}, 18)) { text::lang = text::lang == text::Lang::Ar ? text::Lang::En : text::Lang::Ar; ui_.rtl = text::lang == text::Lang::Ar; changed = true; }
    if (pictureRow(place())) changed = true;
    if (!world_->player(me_).defeated) {
        if (ui_.button("concede", giveUp_ ? pick("تأكيد الاستسلام", "Confirm: give up") : pick("استسلام", "Give up"), place(), 19, giveUp_)) {
            if (giveUp_) { line_->concede(); paused_ = false; }
            giveUp_ = !giveUp_;
        }
    }
    if (ui_.button("tomenu", goingUp_ ? pick("تأكيد: مغادرة المباراة نهائيًا", "Confirm: leave the match for good") : pick("مغادرة المباراة", "Leave the match"), place(), goingUp_ ? 17.0f : 19.0f, goingUp_)) {
        if (goingUp_) return Exit::Menu;
        goingUp_ = true;
    }
    if (changed || in_.released(Input::Left)) keepSettings();
    return Exit::None;
}

Game::Exit Game::drawOnlineEnd() {
    const float cx = ui_.w() / 2;
    const bool won = world_->won(me_);
    const size_t n = world_->playerCount();
    const bool low = in_.touch;
    const float row = low ? 29 : 34, head = low ? 118 : 156, high = head + 140 + row * static_cast<float>(n), top = low ? (ui_.h() - high) / 2 : std::max(60.0f, (ui_.h() - high) / 2 - 20);
    ui_.panel({cx - 470, top, 940, high});
    ui_.label(won ? pick("انتصار", "VICTORY") : pick("هزيمة", "DEFEAT"), cx, top + (low ? 4 : 14), low ? 44.0f : 54.0f, won ? theme::gold : theme::red, Ui::Centre, true);
    std::string winners;
    for (PlayerId p = 0; p < n; ++p) if (world_->won(p)) winners += (winners.empty() ? "" : pick("، ", ", ")) + who(p);
    ui_.label(pick("كسب المباراة: ", "Won by ") + winners, cx, top + (low ? 62 : 88), 19, theme::text, Ui::Centre);
    const std::string heads[] = {pick("أنتج", "Built"), pick("خسر", "Lost"), pick("مبانٍ", "Buildings"), pick("مبانٍ خُسرت", "Razed"), pick("مدن أُخذت", "Cities"), pick("نفط بيع", "Oil sold")};
    const auto column = [&](int i) { return cx - 80 + 98 * static_cast<float>(i); };
    for (int i = 0; i < 6; ++i) ui_.label(heads[i], column(i), top + head - 28, 15, theme::dim, Ui::Centre, true);
    float y = top + head;
    std::vector<PlayerId> order;
    for (PlayerId p = 0; p < n; ++p) order.push_back(p);
    std::stable_sort(order.begin(), order.end(), [&](PlayerId a, PlayerId b) { return std::pair(!world_->won(a), world_->player(a).team) < std::pair(!world_->won(b), world_->player(b).team); });
    for (const PlayerId p : order) {
        const PlayerStats& s = world_->player(p).stats;
        if (p == me_) ui_.box({cx - 456, y - 3, 912, row - 3}, {36, 56, 76, 160}, {60, 92, 124, 255});
        DrawRectangleRec(ui_.px({cx - 446, y + 5, 14, 14}), Renderer::teamColor(p));
        ui_.label(who(p), cx - 424, y - 1, 18, p == me_ ? theme::gold : theme::text, Ui::Start, true);
        ui_.label(pick("فريق ", "Team ") + std::to_string(world_->player(p).team + 1), cx - 172, y + 1, 15, theme::dim, Ui::Centre);
        const int v[] = {s.unitsBuilt, s.unitsLost, s.buildingsBuilt, s.buildingsLost, s.sitesTaken, static_cast<int>(s.oilSold / kCredit)};
        for (int i = 0; i < 6; ++i) ui_.label(text::number(v[i]), column(i), y - 1, 17, theme::text, Ui::Centre, true);
        y += row;
    }
    ui_.label(pick("مدة المعركة ", "Battle time ") + text::clock(world_->seconds()), cx, y + 6, 17, theme::dim, Ui::Centre);
    const net::Room& room = line_->room();
    const bool here = line_->phase() == net::Client::Phase::Battle;
    if (here && room.host == room.me) {
        if (ui_.button("again", pick("العودة إلى الغرفة", "Back to the room"), {cx - 280, y + 46, 270, 48}, 20)) line_->start();
    } else ui_.label(here ? pick("بانتظار أن يعيد المضيف فتح الغرفة", "Waiting for the host to open the room again") : pick("انتهى الاتصال بالخادم", "The connection has ended"), cx - 145, y + 58, 16, theme::dim, Ui::Centre);
    if (ui_.button("tomenu", pick("القائمة الرئيسية", "Main menu"), {cx + 10, y + 46, 270, 48}, 20)) return Exit::Menu;
    return Exit::None;
}
