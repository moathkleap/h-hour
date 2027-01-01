#include "Lobby.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "Render.h"
#include "Text.h"

using namespace gc;
using net::Client;
using net::Who;
using text::pick;

namespace {
const std::string& nameOf(const Site& s) { return pick(s.nameAr, s.nameEn); }
std::string levelName(Who w) { return w == Who::Expert ? pick("حاسوب خبير", "Expert AI") : w == Who::Easy ? pick("حاسوب: سهل", "Computer: easy") : w == Who::Normal ? pick("حاسوب: متوسط", "Computer: normal") : pick("حاسوب: صعب", "Computer: hard"); }
std::string words(net::Error e) {
    using net::Error;
    switch (e) {
    case Error::OldVersion: return pick("نسخة اللعبة تختلف عن نسخة الخادم. حمّلا الإصدار نفسه", "The server runs another version of the game. Use the same one");
    case Error::OtherData: return pick("ملفات اللعبة تختلف عن ملفات الخادم. حمّلا الإصدار نفسه", "The game's files differ from the server's. Use the same version");
    case Error::Full: return pick("الخادم ممتلئ الآن", "The server is full");
    case Error::NoRoom: return pick("لا توجد غرفة بهذا الرمز", "There is no room with this code");
    case Error::RoomFull: return pick("الغرفة ممتلئة", "The room is full");
    case Error::Started: return pick("بدأت المباراة في هذه الغرفة", "The match in this room has begun");
    case Error::NotAllowed: return pick("هذا للمضيف وحده", "Only the host can do that");
    case Error::BadCity: return pick("المدينة محجوزة أو غير متاحة", "That city is taken or not available");
    case Error::OneTeam: return pick("تحتاج المباراة إلى فريقين على الأقل", "A match needs at least two teams");
    case Error::NotReady: return pick("لم يضغط الجميع «جاهز» بعد", "Not everyone is ready yet");
    case Error::Kicked: return pick("أخرجك المضيف من الغرفة", "The host removed you from the room");
    case Error::TooFast: return pick("أوامر كثيرة في وقت قصير", "Too many orders at once");
    default: return pick("أُغلقت الغرفة", "The room was closed");
    }
}
std::string trimmed(const std::string& s) { const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' '); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
}  // namespace

Lobby::Lobby(const GameData& data, const Map& map, const Storage& files, uint64_t rules, bool scripted, float serverSpeed)
    : line(rules), data_(data), map_(map), files_(files), rules_(rules), scripted_(scripted), serverSpeed_(serverSpeed), cities_(net::startCities(data, map)) {}

void Lobby::open() {
    kept_ = files_.online();
    trouble_.clear();
    code_.clear();
}

void Lobby::remember() { kept_.name = net::tidyName(kept_.name); files_.keep(kept_); }

bool Lobby::host() {
    net::Server::Options o;
    o.rooms = 1;
    o.guests = 24;
    if (scripted_) { o.port = 0; o.local = true; o.speed = serverSpeed_; o.standIn = 5; }
    std::string error;
    host_ = net::Host::open(data_, map_, rules_, o, error);
    if (!host_) { trouble_ = pick("تعذر فتح الخادم: المنفذ ", "The server cannot open: port ") + std::to_string(o.port) + pick(" مستخدم أو ممنوع", " is taken or blocked"); return false; }
    addresses_ = net::ownAddresses();
    return true;
}

void Lobby::leave() {
    line.leave();
    guests_.clear();
    host_.reset();
    if (!kept_.token.empty()) { kept_.code.clear(); kept_.token.clear(); files_.keep(kept_); }
    told_ = false;
    wish_ = -1;
    Renderer::tones = {0, 1, 2, 3, 4, 5, 6, 7};
}

void Lobby::update() {
    line.update();
    if (line.opening && !net::sound(*line.opening, cities_)) { line.leave(); line.trouble = net::Error::OtherData; }  // no honest server begins a match like that
    for (auto& g : guests_) g->update();
    if (line.phase() == Client::Phase::Battle && !told_ && line.room().token && !host_) {  // if the game breaks down, the seat can be found again
        told_ = true;
        kept_.address = line.address();
        kept_.code = line.room().code;
        kept_.token = std::to_string(line.room().token);
        files_.keep(kept_);
    }
    if (line.phase() == Client::Phase::Room) told_ = false;
    if (line.trouble && *line.trouble != net::Error::TooFast) {
        trouble_ = words(*line.trouble);
        if (*line.trouble == net::Error::NoRoom && !kept_.token.empty()) { kept_.code.clear(); kept_.token.clear(); files_.keep(kept_); }
    }
    line.trouble.reset();
    if (line.unreachable) { trouble_ = pick("لا أحد يجيب على هذا العنوان. تحقق من العنوان ومن جدار الحماية", "Nobody answers at this address. Check the address and the firewall"); line.unreachable = false; }
    // Nothing to go back to: a room without a battle is gone with the connection.
    if (line.phase() == Client::Phase::Lost && !line.room().started) { trouble_ = pick("انقطع الاتصال بالغرفة", "The connection to the room is lost"); line.leave(); }
    if (line.phase() == Client::Phase::Idle && host_ && guests_.empty()) host_.reset();
}

Lobby::Choice Lobby::draw(Ui& ui, Input& in, const Texture2D& country, float time) {
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), {4, 7, 11, 175});
    return line.phase() == Client::Phase::Room ? drawRoom(ui, in, country, time) : drawDoor(ui, in);
}

// ---------------------------------------------------------------- the door

Lobby::Choice Lobby::drawDoor(Ui& ui, Input& in) {
    const bool low = ui.touch(), busy = line.phase() != Client::Phase::Idle;  // low: a phone, with little height
    const float cx = ui.w() / 2, half = low ? cx - 24 : 500, bottom = low ? ui.h() - 44 : 658;
    Choice choice = Choice::None;
    const std::string how = pick("كل لاعب يختار مدينته وفريقه. الخادم وحده يدير المعركة، ولا يرسل لكل لاعب إلا ما تراه قواته", "Everyone picks a city and a team. The server alone runs the battle, and tells each player only what their forces see");
    if (low) ui.label(pick("لعب جماعي", "Play together"), 26, 4, 34, theme::gold, Ui::Start, true);
    else {
        ui.label(pick("لعب جماعي", "Play together"), cx, 34, 46, theme::gold, Ui::Centre, true);
        ui.label(how, cx, 96, 17, theme::text, Ui::Centre);
    }

    const float names = low ? 60 : 140, tall = low ? 48 : 44;
    ui.panel({cx - half, names, 2 * half, low ? 66.0f : 80.0f});
    ui.label(pick("اسمك كما يراه الآخرون", "Your name, as others see it"), cx - half + 26, names + (low ? 20 : 26), 19, theme::text, Ui::Start, true);
    ui.field("name", {cx - 60, names + (low ? 9 : 18), half + 34, tall}, kept_.name, 16, pick("اكتب اسمك هنا", "Type your name here"), pick("اسمك", "Your name"));

    const auto go = [&](Client::Aim aim, const std::string& address, const std::string& code) {
        remember();
        trouble_.clear();
        std::string upper;
        for (const char c : trimmed(code)) upper += static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
        line.connect(address, kept_.name.empty() ? pick("لاعب", "Player") : kept_.name, aim, upper);
    };

    // A server on this device.
    const float y = low ? 134 : 238, high = bottom - y, wide = half - 60;
    ui.panel({cx - half, y, half - 8, high});
    ui.label(pick("استضف من جهازك", "Host on this device"), cx - half + 26, y + (low ? 8 : 18), 25, theme::gold, Ui::Start, true);
    float t = y + (low ? 48 : 64);
    std::vector<std::string> notes{pick("جهازك يدير المباراة، وأصدقاؤك يدخلون بعنوانه الذي سيظهر في الغرفة.", "This device runs the match. Friends join with its address, which the room will show.")};
    if (device::kPhone) notes.push_back(pick("يجب أن تكونوا على شبكة الواي فاي نفسها، وأن يبقى التطبيق مفتوحًا عندك حتى تنتهي المباراة.", "All of you must be on the same Wi-Fi, and the app has to stay open here until the match is over."));
    else notes.push_back(pick("على شبكة الواي فاي نفسها يعمل هذا مباشرة. قد يسألك ويندوز عن السماح للعبة بالشبكة: وافق.", "On the same Wi-Fi this works at once. Windows may ask whether the game may use the network: allow it."));
    notes.push_back(pick("من خارج البيت: افتح المنفذ 7420 في الراوتر، أو العبوا على خادم في الإنترنت.", "From outside your home: open port 7420 on the router, or play on a server on the internet."));
    for (const std::string& s : notes) t += ui.paragraph(s, cx - half + 26, t, low ? 16.0f : 17.0f, theme::text, wide) + (low ? 7 : 12);
    if (ui.button("host", pick("افتح غرفة", "Open a room"), {cx - half + 26, y + high - 72, wide, low ? 56.0f : 50.0f}, 23, true) && !busy) {
        if (host()) go(Client::Aim::Create, "127.0.0.1:" + std::to_string(host_->port()), "");
    }

    // Someone else's.
    ui.panel({cx + 8, y, half - 8, high});
    ui.label(pick("ادخل عند صديق أو خادم", "Join a friend or a server"), cx + 34, y + (low ? 8 : 18), 25, theme::gold, Ui::Start, true);
    // On a phone the two fields stand side by side.
    const float first = low ? wide * 0.58f : wide, second = low ? wide - first - 12 : wide;
    const Rectangle address{cx + 34, y + (low ? 72 : 88), first, tall}, room{cx + 34 + (low ? first + 12 : 0), y + (low ? 72 : 170), second, tall};
    ui.label(low ? pick("عنوان الصديق أو الخادم", "Address") : pick("عنوان جهاز صديقك أو الخادم", "Address of your friend's computer or the server"), address.x, address.y - 26, 16, theme::dim);
    bool enter = ui.field("address", address, kept_.address, 80, "192.168.1.20", pick("عنوان جهاز صديقك أو الخادم", "Address of your friend's device or the server"), true);
    ui.label(pick("رمز الغرفة", "Room code"), room.x, room.y - 26, 16, theme::dim);
    enter = ui.field("code", room, code_, 8, low ? pick("إن وُجد", "If any") : pick("يكفي العنوان وحده عند صديق", "Not needed at a friend's"), pick("رمز الغرفة", "Room code"), true) || enter;
    const bool there = !trimmed(kept_.address).empty();
    if ((ui.button("join", pick("ادخل الغرفة", "Enter the room"), {cx + 34, y + (low ? 136 : 232), wide, low ? 56.0f : 50.0f}, 23, there) || enter) && !busy) {
        if (there) go(Client::Aim::Join, trimmed(kept_.address), code_);
        else trouble_ = pick("اكتب العنوان أولًا", "Type the address first");
    }
    if (ui.button("create", pick("افتح غرفة جديدة على هذا الخادم", "Open a new room on this server"), {cx + 34, y + (low ? 204 : 290), wide, low ? 50.0f : 42.0f}, 18) && !busy) {
        if (there) go(Client::Aim::Create, trimmed(kept_.address), "");
        else trouble_ = pick("اكتب العنوان أولًا", "Type the address first");
    }
    if (!kept_.token.empty() && ui.button("return", pick("عد إلى مباراتك في الغرفة ", "Return to your match in room ") + kept_.code, {cx + 34, y + (low ? 266 : 354), wide, low ? 50.0f : 42.0f}, 18, true) && !busy) {
        trouble_.clear();
        line.comeBack(kept_.address, kept_.name, kept_.code, std::strtoull(kept_.token.c_str(), nullptr, 10));
    }

    const float foot = low ? ui.h() - 38 : 676;
    if (busy) ui.label(pick("جارٍ الاتصال…", "Connecting…"), cx, foot, 20, theme::blue, Ui::Centre, true);
    else if (!trouble_.empty()) ui.label(trouble_, cx, foot, 20, theme::red, Ui::Centre, true);
    else if (low) ui.label(how, cx, foot + 2, 15, theme::dim, Ui::Centre);
    if (ui.button("back", busy ? pick("إلغاء", "Cancel") : pick("القائمة الرئيسية", "Main menu"), low ? Rectangle{ui.w() - 214, 7, 190, 46} : Rectangle{cx - 150, 722, 300, 46}, low ? 17.0f : 19.0f) || in.keyPressed(KEY_ESCAPE)) {
        if (busy) leave();
        else { remember(); choice = Choice::Back; }
    }
    return choice;
}

// ---------------------------------------------------------------- the room

Lobby::Choice Lobby::drawRoom(Ui& ui, Input& in, const Texture2D& country, float time) {
    const net::Room& room = line.room();
    const bool host = room.host == room.me;
    const net::Slot& me = room.slots[room.me];
    if (wish_ >= 0 && room.slots[static_cast<size_t>(wish_)].computer()) { selected_ = static_cast<uint8_t>(wish_); wish_ = -1; }
    if (selected_ >= room.slots.size() || !host || !room.slots[selected_].computer()) selected_ = room.me;

    const bool low = ui.touch();  // a phone, with little height
    ui.label(pick("غرفة الانتظار", "Waiting room"), 28, low ? 6 : 18, low ? 30.0f : 38.0f, theme::gold, Ui::Start, true);
    ui.label(pick("رمز الغرفة", "Room code"), ui.w() - 28, low ? 2 : 14, 15, theme::dim, Ui::End);
    ui.label(room.code, ui.w() - 28, low ? 17 : 32, low ? 29.0f : 34.0f, theme::gold, Ui::End, true);
    if (host_ && !addresses_.empty()) {
        const std::string all = addresses_[0] + (host_->port() == net::kPort ? "" : ":" + std::to_string(host_->port()));  // the others belong to virtual networks
        ui.label(pick("عنوان جهازك لأصدقائك على الشبكة نفسها", "Your address, for friends on the same network"), ui.w() - 210, low ? 2 : 14, 15, theme::dim, Ui::End);
        ui.label(all, ui.w() - 210, low ? 19 : 34, 25, theme::text, Ui::End, true);
    } else if (!host_) ui.label(pick("الخادم ", "Server ") + line.address(), ui.w() - 210, low ? 20 : 36, 18, theme::dim, Ui::End);

    // The seats. The colour of a seat is the colour of its player.
    const float bar = low ? 16 : 22, left = 24, wide = low ? 524 : 590, top = low ? 58 : 88, bottom = low ? ui.h() - 6 : 876, row = low ? (bottom - 66 - top - 16) / net::kSeats : 104, seats = row * net::kSeats + 16;
    ui.panel({left, top, wide, seats});
    for (uint8_t i = 0; i < room.slots.size(); ++i) {
        const net::Slot& s = room.slots[i];
        const std::string n = std::to_string(i);
        const Rectangle r{left + 10, top + 10 + row * static_cast<float>(i), wide - 20, row - 6};
        const bool mine = i == room.me, now = i == selected_;
        const float mid = r.y + r.height / 2;
        ui.box(r, now ? Color{24, 48, 72, 245} : Color{17, 21, 27, 235}, now ? theme::blue : Color{60, 68, 78, 255});
        DrawRectangleRec(ui.px({r.x + 1, r.y + 1, bar, r.height - 2}), s.taken() ? Renderer::teamColor(i) : Fade(Renderer::teamColor(i), 0.28f));
        const std::string name = s.who == Who::Person ? s.name : s.who == Who::Open ? pick("مقعد مفتوح", "Open seat") : s.who == Who::Closed ? pick("مغلق", "Closed") : levelName(s.who);
        ui.label(name, r.x + bar + 14, mid - (low ? 25 : 33), low ? 18.0f : 22.0f, mine ? theme::gold : s.taken() ? theme::text : theme::dim, Ui::Start, true);
        const std::string city = s.city < map_.sites.size() ? cityName(s.city) : "";
        ui.label((!s.taken() ? "" : city.empty() ? pick("اختر مدينة من الخريطة · ", "Pick a city on the map · ") : city + " · ") + pick("اللون: ", "") + Renderer::toneName(i), r.x + bar + 14, mid + (low ? 1 : 5), low ? 15.0f : 18.0f, !s.taken() ? theme::dim : city.empty() ? theme::amber : theme::text, Ui::Start, true);
        if (s.taken() && ui.clicked({r.x, r.y, 270, r.height}) && host && s.computer()) { selected_ = i; wish_ = -1; }
        if (mine && ui.clicked({r.x, r.y, 270, r.height})) { selected_ = i; wish_ = -1; }

        const float bx = r.x + r.width - 8;
        if (s.who == Who::Person) {
            const std::string state = i == room.host ? pick("المضيف", "Host") : s.ready ? pick("جاهز", "Ready") : pick("لم يجهز بعد", "Not ready");
            ui.label(state, bx - (low && host && !mine ? 200 : low ? 102 : 116), low ? mid - 12 : r.y + 16, low ? 15.0f : 16.0f, i == room.host ? theme::gold : s.ready ? theme::green : theme::amber, Ui::End, true);
            if (host && !mine && ui.button("kick:" + n, pick("إخراج", "Remove"), low ? Rectangle{bx - 190, r.y + 3, 92, r.height - 6} : Rectangle{bx - 206, mid + 4, 90, 32}, 15)) line.slot(i, Who::Closed, 0xFF, s.team);
        } else if (host) {
            const std::string say = s.who == Who::Open ? pick("ضع حاسوبًا", "Add computer") : s.who == Who::Closed ? pick("افتح", "Open") : pick("المستوى", "Level");
            if (ui.button("who:" + n, say, low ? Rectangle{bx - 216, r.y + 3, 118, r.height - 6} : Rectangle{bx - 246, mid - 19, 126, 38}, low ? 15.0f : 16.0f)) {
                const Who next = s.who == Who::Open ? Who::Normal : s.who == Who::Normal ? Who::Hard : s.who == Who::Hard ? Who::Expert : s.who == Who::Expert ? Who::Easy : s.who == Who::Easy ? Who::Closed : Who::Open;
                line.slot(i, next, 0xFF, s.team);
                if (next == Who::Normal) wish_ = i;
            }
        }
        if (s.taken()) {
            const Rectangle b = low ? Rectangle{bx - 92, r.y + 3, 92, r.height - 6} : Rectangle{bx - 104, mid - 19, 104, 38};
            const std::string team = pick("فريق ", "Team ") + std::to_string(s.team + 1);
            if (mine || host) {
                const int step = ui.button("team:" + n, team, b, 17) ? 1 : ui.rightClicked(b) ? static_cast<int>(net::kSeats) - 1 : 0;
                if (step) {
                    const uint8_t t = static_cast<uint8_t>((s.team + step) % static_cast<int>(net::kSeats));
                    if (mine) line.place(s.city, t);
                    else line.slot(i, s.who, s.city, t);
                }
            } else ui.label(team, b.x + b.width / 2, b.y + b.height / 2 - 11, 17, theme::text, Ui::Centre, true);
        }
    }

    // The country.
    const float high = low ? seats : 688;
    if (!low) {  // under the seats: what the colours are for
        const Rectangle r{left, top + seats + 12, wide, high - seats - 12};
        ui.panel(r);
        DrawRectangleRec(ui.px({r.x + 18, r.y + 20, 44, 44}), Renderer::teamColor(room.me));
        ui.label(pick("لونك في المعركة: ", "Your colour in the battle: ") + Renderer::toneName(room.me), r.x + 76, r.y + 14, 20, theme::gold, Ui::Start, true);
        ui.paragraph(pick("كل مبانيك ومعداتك بهذا اللون. لكل لاعب لونه، ومدينته من بين خمس مدن.", "All your buildings and vehicles wear it. Each player has a colour, and one of five cities."), r.x + 76, r.y + 44, 17, theme::text, wide - 100);
    }
    const float x = left + wide + 16, w = ui.w() - 24 - x;
    drawCountry(ui, in, country, {x, top, w, high}, time);

    // What is left to do.
    int teams = 0, waiting = 0, players = 0;
    for (uint8_t t = 0; t < net::kSeats; ++t) teams += std::any_of(room.slots.begin(), room.slots.end(), [&](const net::Slot& s) { return s.taken() && s.team == t; });
    for (uint8_t i = 0; i < room.slots.size(); ++i) { players += room.slots[i].taken(); waiting += room.slots[i].who == Who::Person && !room.slots[i].ready && i != room.host; }
    const float y = top + high + (low ? 8 : 14), main = low ? 300 : 380;
    const std::string hint = !trouble_.empty() ? trouble_ : players < 2 ? pick("أضف خصمًا: صديقًا يدخل بالعنوان، أو حاسوبًا في مقعد", "Add an opponent: a friend who joins with the address, or a computer")
        : teams < 2 ? pick("الجميع في فريق واحد: غيّر فريق أحدهم", "Everyone is on one team: change someone's team")
        : waiting ? pick("بانتظار أن يجهز اللاعبون", "Waiting for the players to be ready") : host ? pick("كل شيء جاهز", "All is ready") : me.ready ? pick("بانتظار أن يبدأ المضيف", "Waiting for the host to start") : pick("اختر مدينتك وفريقك ثم اضغط «جاهز»", "Pick your city and team, then press Ready");
    float hy = y + (low ? 6 : 14);
    for (const std::string& l : ui.lines(hint, low ? 17.0f : 18.0f, w - 6, true)) { ui.label(l, x + 6, hy, low ? 17.0f : 18.0f, trouble_.empty() ? theme::text : theme::red, Ui::Start, true); hy += 24; }
    if (host) {
        if (ui.button("start", pick("ابدأ المعركة", "Start battle"), {left, y, main, bottom - y - (low ? 2 : 8)}, 24, teams >= 2 && !waiting)) { trouble_.clear(); line.start(); }
    } else if (ui.button("ready", me.ready ? pick("لست جاهزًا", "Not ready") : pick("جاهز", "Ready"), {left, y, main, bottom - y - (low ? 2 : 8)}, 24, !me.ready)) { trouble_.clear(); line.ready(!me.ready); }
    if (ui.button("leave", pick("مغادرة الغرفة", "Leave the room"), {left + main + 12, y, wide - main - 12, bottom - y - (low ? 2 : 8)}, 18)) { leave(); trouble_.clear(); }
    return Choice::None;
}

// Dammam is known as the Eastern Province as well.
std::string Lobby::cityName(uint8_t c) const { return nameOf(map_.sites[c]) + (map_.sites[c].id == "dammam" ? pick(" (الشرقية)", " (Eastern Province)") : ""); }

void Lobby::drawCountry(Ui& ui, Input& in, const Texture2D& country, Rectangle r, float time) {
    const net::Room& room = line.room();
    ui.panel(r);
    const float mapw = std::min(r.width - 20, (r.height - 20) * static_cast<float>(map_.w) / static_cast<float>(map_.h)), maph = mapw * static_cast<float>(map_.h) / static_cast<float>(map_.w), s = ui.scale();
    const Rectangle view = ui.px({r.x + (r.width - mapw) / 2, r.y + (r.height - maph) / 2, mapw, maph});
    DrawTexturePro(country, {0, 0, static_cast<float>(country.width), static_cast<float>(country.height)}, view, {0, 0}, 0, {190, 198, 208, 255});
    const auto at = [&](Vec2 p) { return Vector2{view.x + p.x / static_cast<float>(map_.w) * view.width, view.y + p.y / static_cast<float>(map_.h) * view.height}; };
    const auto holder = [&](uint8_t c) { for (size_t i = 0; i < room.slots.size(); ++i) if (room.slots[i].taken() && room.slots[i].city == c) return static_cast<int>(i); return -1; };
    uint8_t over = 0xFF;
    float best = (ui.touch() ? 44 : 34) * s;
    for (const uint8_t c : cities_) {
        const Vector2 p = at(map_.sites[c].pos);
        in.widgets["city:" + map_.sites[c].id] = {p.x - 6, p.y - 6, 12, 12};
        if (const float d = std::hypot(in.mouse.x - p.x, in.mouse.y - p.y); d < best) { best = d; over = c; }
    }
    std::vector<Rectangle> taken;
    for (const bool held : {true, false})  // the names of taken cities are written first
        for (const uint8_t c : cities_) {
            const int who = holder(c);
            if ((who >= 0) != held) continue;
            const Vector2 p = at(map_.sites[c].pos);
            const float size = held ? 21.0f : 19.0f, radius = (held ? 16.0f : c == over ? 14.0f : 11.0f) * s;
            if (held && who == selected_) DrawCircleLinesV(p, radius + (5 + 3 * std::sin(time * 4)) * s, theme::gold);
            DrawCircleV(p, radius + 2 * s, {0, 0, 0, 215});
            DrawCircleV(p, radius, held ? Renderer::teamColor(static_cast<PlayerId>(who)) : c == over ? theme::gold : Color{216, 220, 222, 255});
            const std::string text = cityName(c);
            const float w = ui.width(text, size, true) * s, h = size * s;
            for (const Vector2 o : {Vector2{0, radius + h * 0.8f}, Vector2{0, -radius - h * 0.8f}, Vector2{w / 2 + radius + 5 * s, 0}, Vector2{-w / 2 - radius - 5 * s, 0}}) {
                const Rectangle box{p.x + o.x - w / 2, p.y + o.y - h / 2, w, h};
                if (box.y + h > view.y + view.height) continue;  // Jizan lies at the lower edge
                if (std::any_of(taken.begin(), taken.end(), [&](const Rectangle& t) { return CheckCollisionRecs(t, box); })) continue;
                taken.push_back(box);
                ui.labelPx(text, p.x + o.x, p.y + o.y, size, held ? WHITE : c == over ? theme::gold : theme::text, true);
                break;
            }
        }
    for (const Site& c : map_.sites) if (c.isProtected) { const Vector2 p = at(c.pos); DrawCircleV(p, 5 * s, {0, 0, 0, 200}); DrawCircleV(p, 3.5f * s, theme::gold); }
    if (over == 0xFF || !in.pressed(Input::Left) || !CheckCollisionPointRec(in.mouse, view)) return;
    ++ui.presses;
    trouble_.clear();
    const net::Slot& chosen = room.slots[selected_];
    if (selected_ == room.me) line.place(over, chosen.team);
    else line.slot(selected_, chosen.who, over, chosen.team);
}

// ---------------------------------------------------------------- scripts

double Lobby::metric(const std::string& n) const {
    if (n == "net:phase") return static_cast<double>(line.phase());  // 0 at the door, 5 in the room, 6 in a battle, 7 lost
    const net::Room& room = line.room();
    if (n == "net:players") return static_cast<double>(std::count_if(room.slots.begin(), room.slots.end(), [](const net::Slot& s) { return s.taken(); }));
    if (n == "net:ready") return static_cast<double>(std::count_if(room.slots.begin(), room.slots.end(), [](const net::Slot& s) { return s.who == Who::Person && s.ready; }));
    if (n == "net:trouble") return !trouble_.empty();
    if (n.rfind("net:team:", 0) == 0) return room.slots[static_cast<size_t>(std::atoi(n.c_str() + 9)) % room.slots.size()].team;
    if (n == "net:hosting") return hosting();
    if (n.rfind("net:city:", 0) == 0) {  // the seat that holds this city
        for (size_t i = 0; i < room.slots.size(); ++i) if (room.slots[i].city < map_.sites.size() && map_.sites[room.slots[i].city].id == n.substr(9)) return static_cast<double>(i);
        return -1;
    }
    return -999;
}

void Lobby::guest(const std::string& name, const std::string& city, uint8_t team) {
    const Site* s = map_.site(city);
    if (!host_ || !s) return;
    guests_.push_back(std::make_unique<net::Robot>(data_, map_, rules_, "127.0.0.1:" + std::to_string(host_->port()), name, line.room().code, static_cast<uint8_t>(s - map_.sites.data()), team));
}
