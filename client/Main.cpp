// H-HOUR: the client for Windows and Android. Opens the window, shows the main menu and runs battles.
//   H-Hour.exe [--script file] [--size 1600x900] [--lang en] [--graphics light] [--touch 420]   (the interface of a phone with so many dots per inch)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <memory>
#include "Campaign.h"
#include "Device.h"
#include "Game.h"
#include "Lobby.h"
#include "Pace.h"
#include "Synth.h"
#include "raymath.h"
#include "rlgl.h"

using text::pick;

namespace {

constexpr const char* kTitle = "H-Hour | ساعة الصفر";

struct Menu {
    gc::Difficulty difficulty = gc::Difficulty::Normal;
    float turn = 0;
    enum class Choice { None, Campaign, Online, Start, Continue, Quit };
    std::string trouble;  // why the last attempt to continue failed

    Choice draw(Ui& ui, Input& in, const std::string& saved, int stars, int most) {
        if (ui.touch()) return drawLow(ui, in, saved, stars, most);
        const float cx = ui.w() / 2;
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight() / 2, {4, 7, 11, 215}, {4, 7, 11, 70});
        DrawRectangleGradientV(0, GetScreenHeight() / 2, GetScreenWidth(), GetScreenHeight() - GetScreenHeight() / 2, {4, 7, 11, 70}, {4, 7, 11, 215});
        ui.label(pick("ساعة الصفر", "H-HOUR"), cx, 70, 74, theme::gold, Ui::Centre, true);
        ui.label(pick("استراتيجية الحرب العالمية", "World War Strategy"), cx, 156, 26, theme::text, Ui::Centre);

        Choice c = Choice::None;
        bool turned = false;  // the language changes after everything is drawn: halfway, "quit" would move under the mouse
        const float gone = saved.empty() ? 60.0f : 0;  // no row for a battle that is not there
        ui.panel({cx - 300, 206, 600, 596 - gone});
        if (ui.button("campaign", pick("الحملة: ثماني مهام", "Eight missions"), {cx - 258, 226, 252, 56}, 22, true) || in.keyPressed(KEY_ENTER)) c = Choice::Campaign;
        if (ui.button("online", pick("لعب جماعي", "Play together"), {cx + 6, 226, 252, 56}, 22, true)) c = Choice::Online;
        ui.star(cx - 132 - 24 - ui.width(std::to_string(most), 16, true), 303, 9, stars > 0);
        ui.label(std::to_string(stars) + " / " + std::to_string(most), cx - 132, 290, 16, theme::dim, Ui::Centre, true);
        ui.label(pick("مع أصدقائك عبر الشبكة", "With friends, over the network"), cx + 132, 290, 15, theme::dim, Ui::Centre);

        ui.label(pick("معركة حرة: المملكة العربية السعودية", "Skirmish: Saudi Arabia"), cx, 326, 22, theme::gold, Ui::Centre, true);
        const std::string lines[] = {pick("قاعدتك قرب الرياض، والخصم قوة خيالية قرب تبوك", "Your base is near Riyadh. A fictional force holds Tabuk"),
                                     pick("استخرج النفط من حقوله الحقيقية، سيطر على المدن، ودمّر مقر العدو", "Pump oil from the real fields, take cities, destroy the enemy headquarters"),
                                     pick("مكة المكرمة والمدينة المنورة منطقتان محميتان", "Makkah and Madinah are protected zones")};
        float y = 362;
        for (const std::string& l : lines) { ui.label(l, cx, y, 17, theme::text, Ui::Centre); y += 27; }

        ui.label(pick("مستوى الخصم", "Opponent"), cx, 450, 18, theme::dim, Ui::Centre, true);
        levels(ui, cx - 258, 480, 516, 44);

        if (ui.button("start", pick("ابدأ المعركة", "Start battle"), {cx - 258, 562, 516, 50}, 23)) c = Choice::Start;
        if (!saved.empty() && ui.button("continue", pick("متابعة آخر معركة محفوظة  ·  ", "Continue the saved battle  ·  ") + saved, {cx - 258, 636, 516, 42}, 18)) c = Choice::Continue;
        if (!trouble.empty()) ui.label(trouble, cx, 814, 18, theme::red, Ui::Centre, true);
        if (ui.button("language", pick("English", "العربية"), {cx - 258, 696 - gone, 252, 40}, 18)) turned = true;
        if (ui.button("quit", pick("خروج", "Quit"), {cx + 6, 696 - gone, 252, 40}, 18)) c = Choice::Quit;
        ui.label(pick("نموذج تقني، المرحلة الثالثة: ضد الحاسوب أو مع الأصدقاء", "Technical prototype, phase 3: against the computer or with friends"), cx, 758 - gone, 15, theme::dim, Ui::Centre);
        ui.label("Natural Earth · SRTM / GMTED2010 (USGS) · ETOPO1 (NOAA)", cx, 866, 14, theme::dim, Ui::Centre);
        if (turned) turnLanguage(ui);
        return c;
    }

private:
    static void turnLanguage(Ui& ui) { text::lang = text::lang == text::Lang::Ar ? text::Lang::En : text::Lang::Ar; ui.rtl = text::lang == text::Lang::Ar; }

    void levels(Ui& ui, float x, float y, float wide, float high) {
        const std::string names[] = {pick("سهل", "Easy"), pick("متوسط", "Normal"), pick("صعب", "Hard"), pick("خبير", "Expert")};
        const char* ids[] = {"easy", "normal", "hard", "expert"};
        const float each = (wide - 36) / 4;
        for (int i = 0; i < 4; ++i)
            if (ui.button(ids[i], names[i], {x + (each + 12) * static_cast<float>(i), y, each, high}, 19, static_cast<int>(difficulty) == i)) difficulty = static_cast<gc::Difficulty>(i);
        const std::string about[] = {pick("يفكر ببطء ويهاجم بقوات صغيرة", "Thinks slowly, attacks with small forces"),
                                     pick("خصم متوازن يحمي وحداته المتضررة", "Balanced, protects damaged units"),
                                     pick("سريع القرار ويتوسع بقوة، دون موارد إضافية", "Decides fast, expands hard, gets no extra resources"),
                                     pick("يستطلع بمجموعتين ويختار مضادات لقواتك", "Two scouts, adaptive counters and a wider perimeter")};
        ui.label(about[static_cast<int>(difficulty)], x + wide / 2, y + high + 8, 16, theme::dim, Ui::Centre);
    }

    // The same on a phone: little height, so what there is to choose stands side by side.
    Choice drawLow(Ui& ui, Input& in, const std::string& saved, int stars, int most) {
        const float cx = ui.w() / 2, h = ui.h(), high = 404, top = std::max(100.0f, (h - high) / 2 + 28), wide = 484, in0 = 22, row = wide - 2 * in0;
        DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight() / 2, {4, 7, 11, 215}, {4, 7, 11, 90});
        DrawRectangleGradientV(0, GetScreenHeight() / 2, GetScreenWidth(), GetScreenHeight() - GetScreenHeight() / 2, {4, 7, 11, 90}, {4, 7, 11, 215});
        ui.label(pick("ساعة الصفر", "H-HOUR"), cx, top - 98, 50, theme::gold, Ui::Centre, true);
        ui.label(pick("استراتيجية الحرب العالمية", "World War Strategy"), cx, top - 36, 19, theme::text, Ui::Centre);
        Choice c = Choice::None;

        float x = cx - wide - 6, y = top + 20;
        ui.panel({x, top, wide, high});
        if (ui.button("campaign", pick("الحملة: ثماني مهام", "Campaign: eight missions"), {x + in0, y, row, 74}, 25, true) || in.keyPressed(KEY_ENTER)) c = Choice::Campaign;
        ui.star(x + wide / 2 - 24 - ui.width(std::to_string(most), 17, true), y + 95, 10, stars > 0);
        ui.label(std::to_string(stars) + " / " + std::to_string(most), x + wide / 2 + 4, y + 81, 17, theme::dim, Ui::Centre, true);
        if (ui.button("online", pick("لعب جماعي", "Play together"), {x + in0, y + 122, row, 74}, 25, true)) c = Choice::Online;
        ui.label(pick("مع أصدقائك عبر الشبكة، من أي جهاز", "With friends over the network, on any device"), x + wide / 2, y + 203, 17, theme::dim, Ui::Centre);
        const bool turned = ui.button("language", pick("English", "العربية"), {x + in0, top + high - 72, row / 2 - 6, 52}, 19);
        if (ui.button("quit", pick("خروج", "Quit"), {x + wide / 2 + 6, top + high - 72, row / 2 - 6, 52}, 19)) c = Choice::Quit;

        x = cx + 6;
        ui.panel({x, top, wide, high});
        ui.label(pick("معركة حرة: المملكة العربية السعودية", "Skirmish: Saudi Arabia"), x + wide / 2, y - 6, 22, theme::gold, Ui::Centre, true);
        y += 32;
        for (const std::string& l : ui.lines(pick("قاعدتك قرب الرياض والخصم قرب تبوك. استخرج النفط، سيطر على المدن، ودمّر مقر العدو", "Your base is near Riyadh, the enemy near Tabuk. Pump oil, take cities, destroy their headquarters"), 16, row)) { ui.label(l, x + wide / 2, y, 16, theme::text, Ui::Centre); y += 24; }
        ui.label(pick("مستوى الخصم", "Opponent"), x + wide / 2, top + 114, 17, theme::dim, Ui::Centre, true);
        levels(ui, x + in0, top + 142, row, 50);
        if (ui.button("start", pick("ابدأ المعركة", "Start battle"), {x + in0, top + 240, row, 62}, 25)) c = Choice::Start;
        if (!saved.empty() && ui.button("continue", pick("متابعة المحفوظة  ·  ", "Continue  ·  ") + saved, {x + in0, top + high - 72, row, 52}, 18)) c = Choice::Continue;

        if (!trouble.empty()) ui.label(trouble, cx, top + high + 6, 18, theme::red, Ui::Centre, true);
        else ui.label("Natural Earth · SRTM / GMTED2010 (USGS) · ETOPO1 (NOAA)", cx, h - 26, 13, theme::dim, Ui::Centre);
        if (turned) turnLanguage(ui);
        return c;
    }
};

int fatal(const std::string& why) {
    std::fprintf(stderr, "%s\n", why.c_str());
    if (!IsWindowReady()) InitWindow(900, 200, kTitle);
    while (!WindowShouldClose()) {
        BeginDrawing();
        ClearBackground({20, 24, 30, 255});
        DrawText("H-HOUR could not start:", 30, 50, 24, GOLD);
        DrawText(why.c_str(), 30, 95, 18, RAYWHITE);
        EndDrawing();
    }
    return 1;
}

}  // namespace

// Writes every synthesised sound as a WAV file, for listening and for checking levels.
int exportSounds(const std::string& dir) {
    SetTraceLogLevel(LOG_WARNING);
    MakeDirectory(dir.c_str());
    const auto write = [&](const std::string& name, synth::Wave w, unsigned channels) {
        const ::Wave out{static_cast<unsigned>(w.size()) / channels, synth::kRate, 32, channels, w.data()};
        ExportWave(out, (dir + "/" + name + ".wav").c_str());
    };
    for (int i = 0; i < static_cast<int>(synth::Cue::Count); ++i)
        for (int take = 0; take < synth::takes(static_cast<synth::Cue>(i)); ++take) write(synth::kCueNames[i] + (take ? "_" + std::to_string(take + 1) : ""), synth::cue(static_cast<synth::Cue>(i), take), 1);
    for (int i = 0; i < static_cast<int>(synth::Loop::Count); ++i) write(std::string("loop_") + synth::kLoopNames[i], synth::loop(static_cast<synth::Loop>(i)), 1);
    write("music_calm", synth::music(false), 2);
    write("music_battle", synth::music(true), 2);
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 3 && !std::strcmp(argv[1], "--sounds")) return exportSounds(argv[2]);
    // A phone app has no command line: tests leave one in the app's own folder, which nobody else can write to.
    std::vector<std::string> words;
    std::vector<char*> given;
    if (device::kPhone) {
        if (!device::enterOwnFolder()) return fatal("The files of the game could not be unpacked. Is the storage full?");
        words.push_back(argv[0]);
        std::ifstream file("arguments.txt");
        for (std::string w; file >> w;) words.push_back(w);
        for (std::string& w : words) given.push_back(w.data());
        argc = static_cast<int>(given.size());
        argv = given.data();
    }
    std::string script, saves, tape, graphics;
    int width = 0, height = 0;
    float serverSpeed = 1, dots = 0, cut[2] = {};
    for (int i = 1; i + 1 < argc; ++i) {
        if (!std::strcmp(argv[i], "--script")) script = argv[i + 1];
        if (!std::strcmp(argv[i], "--saves")) saves = argv[i + 1];
        if (!std::strcmp(argv[i], "--tape")) tape = argv[i + 1];
        if (!std::strcmp(argv[i], "--graphics")) graphics = argv[i + 1];  // light or enhanced, whatever the settings say
        if (!std::strcmp(argv[i], "--touch")) dots = std::max(60.0f, static_cast<float>(std::atof(argv[i + 1])));
        if (!std::strcmp(argv[i], "--cut")) std::sscanf(argv[i + 1], "%f,%f", &cut[0], &cut[1]);  // as if a camera took these pixels of the left and right end
        if (!std::strcmp(argv[i], "--server-speed")) serverSpeed = std::clamp(static_cast<float>(std::atof(argv[i + 1])), 1.0f, 60.0f);  // scripts only
        if (!std::strcmp(argv[i], "--size")) std::sscanf(argv[i + 1], "%dx%d", &width, &height);
        if (!std::strcmp(argv[i], "--lang") && !std::strcmp(argv[i + 1], "en")) text::lang = text::Lang::En;
    }

    for (std::string* path : {&script, &saves, &tape}) {
        std::error_code e;
        if (!path->empty() && std::filesystem::path(*path).is_relative()) *path = std::filesystem::absolute(*path, e).string();
    }
    if (!device::kPhone) device::enterOwnFolder();
    // The program stands next to data/ in a download, and in bin/ beside it in the source tree. Saved battles sit beside data/.
    const std::string home = DirectoryExists("data") ? "" : "../";
    // Test scripts never touch the saved battles: they get a folder of their own.
    Storage files;
    const bool automatic = !script.empty();
    files.use(!saves.empty() ? saves : automatic ? script + ".saves" : home + "saves");
    Settings settings;
    if (!automatic || !saves.empty()) settings = files.settings();
    if (!settings.arabic) text::lang = text::Lang::En;
    if (!graphics.empty()) settings.rich = graphics != "light";

    Input in;
    if (!script.empty())
        if (const std::string err = in.loadScript(script); !err.empty()) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }

    if (device::kPhone && dots == 0) dots = device::dotsPerInch();
    in.touch = dots > 0;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE | (in.scripted() ? FLAG_WINDOW_HIDDEN : FLAG_VSYNC_HINT));
    float shrink = 1;  // pixels of the picture for each of the screen
    if (device::kPhone) {  // the whole screen, but no more rows than a small graphics chip can fill
        const device::Screen s = device::screen();
        const int rows = std::min(s.height, height ? height : 1080);
        if (s.height > 0) shrink = static_cast<float>(rows) / static_cast<float>(s.height);
        InitWindow(static_cast<int>(std::lround(static_cast<float>(s.width) * shrink)), rows, kTitle);
    }
    else InitWindow(width ? width : 1280, height ? height : 720, kTitle);
    if (!IsWindowReady()) return 1;
    SetExitKey(KEY_NULL);
    if (!device::kPhone) {
        if (!in.touch) SetWindowMinSize(1024, 600);
        if (!in.scripted() && !width) MaximizeWindow();
    }

    const std::string dir = home + "data";
    const auto load = [&](const char* name, std::string& out) { bool ok = false; out = gc::readFile(dir + "/" + name, ok); return ok; };
    std::string units, buildings, damage, levels, cells, sites, oil, missions;
    if (!load("rules/units.csv", units) || !load("rules/buildings.csv", buildings) || !load("rules/damage.csv", damage) || !load("rules/levels.csv", levels) || !load("map/saudi.gcmap", cells) || !load("map/sites.csv", sites) || !load("map/oil.csv", oil) || !load("missions/campaign.txt", missions))
        return fatal("The data folder is missing or incomplete: " + dir);
    auto data = std::make_unique<gc::GameData>();
    if (const std::string err = data->load(units, buildings, damage, levels); !err.empty()) return fatal(err);
    auto map = std::make_unique<gc::Map>();
    if (const std::string err = map->load(cells, sites, oil); !err.empty()) return fatal(err);
    gc::Campaign campaign;
    if (const std::string err = campaign.load(missions, *data, *map); !err.empty()) return fatal(err);

    Ui ui;
    ui.rtl = text::lang == text::Lang::Ar;
    if (in.touch) ui.dotsPerInch = dots * shrink;
    ui.cutLeft = cut[0];
    ui.cutRight = cut[1];
    Renderer renderer;
    // Drawing again and again also answers the system, which would otherwise take the game for hung.
    double last = -1;
    const auto waiting = [&](float part) {
        if (GetTime() - last < 0.04) return;
        last = GetTime();
        BeginDrawing();
        ClearBackground({10, 13, 18, 255});
        ui.begin(in);
        const float middle = ui.h() / 2, wide = 420, left = (ui.w() - wide) / 2;
        ui.label(pick("ساعة الصفر", "H-HOUR"), ui.w() / 2, middle - 74, 40, theme::gold, Ui::Centre, true);
        ui.label(pick("جارٍ تجهيز ساحة المعركة…", "Preparing the battlefield…"), ui.w() / 2, middle, 19, theme::text, Ui::Centre);
        DrawRectangleRec(ui.px({left, middle + 42, wide, 6}), {32, 40, 50, 255});
        DrawRectangleRec(ui.px({ui.rtl ? left + wide * (1 - part) : left, middle + 42, wide * part, 6}), theme::gold);
        EndDrawing();
    };
    {
        waiting(0);
        gc::Setup setup;
        setup.startSites = {"riyadh", "tabuk"};
        const gc::World first(*data, *map, setup);
        if (const std::string err = renderer.load(first, dir, settings.rich, waiting); !err.empty()) return fatal(err);
    }
    device::takeFingers();  // whoever touched the screen meanwhile did not mean a button
    Audio audio;
    audio.effects = settings.effects;
    audio.music = settings.music;
    audio.alerts = settings.alerts;
    Game::alertInterval = settings.interval;
    Game::reportsMode = settings.reports;
    Game::cinema = in.scripted() ? 0 : settings.camera;  // scripts that want the event camera ask for it
    if (!tape.empty()) audio.record(tape);
    if (!automatic || !tape.empty()) audio.open();
    renderer.shadows = settings.shadows;
    Game game(*data, *map, renderer, ui, in, audio, files, campaign);
    Menu menu;
    CampaignScreen screen(campaign, *map);
    Lobby lobby(*data, *map, files, net::dataHash({units, buildings, damage, cells, sites, oil}), in.scripted(), serverSpeed);
    bool playing = false, choosing = false, online = false;  // a battle, the campaign screen, or the rooms online; otherwise the main menu
    int stars = files.progress().total();
    uint64_t seed = in.scripted() ? 7 : static_cast<uint64_t>(std::time(nullptr));
    in.locate = [&](const std::string& where, Vector2& out) { return playing && game.locate(where, out); };
    in.command = [&](const std::string& verb, const std::vector<std::string>& args) {
        if (verb == "guest" && args.size() == 3) return lobby.guest(args[0], args[1], static_cast<uint8_t>(std::atoi(args[2].c_str())));  // guest <name> <city> <team number from 0>
        if (verb == "cut") return lobby.line.reconnect();  // the connection breaks
        if (verb == "expect" && args.size() == 3 && args[0].rfind("net:", 0) == 0) {
            const double have = lobby.metric(args[0]);
            const bool ok = Game::compare(have, args[1], std::atof(args[2].c_str()));
            std::printf("%s expect %s %s %s (is %.2f)\n", ok ? "ok  " : "FAIL", args[0].c_str(), args[1].c_str(), args[2].c_str(), have);
            in.failures += !ok;
            return;
        }
        if (verb != "mission") return game.command(verb, args);  // mission <id> [level]: straight into it, for scripts that test something else than the campaign screen
        const gc::MissionDef* m = args.empty() ? nullptr : campaign.find(args[0]);
        if (!m) { std::printf("SCRIPT: no such mission\n"); ++in.failures; return; }
        game.begin(*m, args.size() > 1 ? static_cast<gc::Difficulty>(std::clamp(std::atoi(args[1].c_str()), 0, 2)) : gc::Difficulty::Normal, 7);
        playing = true;
        choosing = false;
    };

    in.ready = [&](const std::vector<std::string>& a) { return Game::compare(a[0].rfind("net:", 0) == 0 ? lobby.metric(a[0]) : game.metric(a[0]), a[1], std::atof(a[2].c_str())); };

    gc::Setup idle;
    idle.startSites = {"riyadh", "tabuk"};
    const gc::World backdrop(*data, *map, idle);
    CameraRig orbit;

    long frames = 0;
    Pace pace;
    while (!WindowShouldClose() && !in.quit) {
        if (device::kPhone && !IsWindowFocused()) {  // the player left the app, and Android may end it at any time
            if (playing) game.leave();
            files.keep({text::lang == text::Lang::Ar, renderer.shadows, audio.effects, audio.music, renderer.wanted, audio.alerts, Game::cinema, Game::reportsMode, Game::alertInterval});
            device::sound(false);
            PollInputEvents();  // stops here until the app is back
            if (IsWindowFocused()) device::sound(true);
            continue;
        }
        if (device::kPhone && frames++ % 60 == 0) {  // the phone may have been turned round
            const device::Screen s = device::screen();
            ui.cutLeft = s.cutLeft * shrink;
            ui.cutRight = s.cutRight * shrink;
        }
        if (renderer.wanted != renderer.rich()) {  // the player chose the other graphics level
            if (const std::string err = renderer.change(waiting); !err.empty()) return fatal(err);
            pace = {};
            if (!in.scripted()) renderer.share = 1;
        }
        if (!in.scripted() && pace.step(GetFrameTime())) renderer.share = pace.share();
        const float dt = in.scripted() ? 1.0f / 60 : std::min(GetFrameTime(), 0.1f);
        in.poll();
        if (in.keyPressed(KEY_F11)) ToggleBorderlessWindowed();
        BeginDrawing();
        ClearBackground({9, 13, 19, 255});
        if (online) {
            lobby.update();
            if (lobby.line.opening) { game.join(lobby.line); playing = true; }
            const net::Client::Phase now = lobby.line.phase();
            if (playing && (now == net::Client::Phase::Room || now == net::Client::Phase::Idle)) {  // the room is open again, or the match is gone
                playing = false;
                Renderer::tones = {0, 1, 2, 3, 4, 5, 6, 7};
                renderer.reset(backdrop);
            }
        }
        if (IsWindowMinimized()) { if (online && playing) game.idle(); EndDrawing(); continue; }
        if (playing) {
            ui.begin(in);
            const Game::Exit e = game.frame(dt, GetFrameTime());
            const gc::MissionDef* m = game.mission();
            if (e == Game::Exit::Again) m ? game.begin(*m, game.difficulty(), ++seed) : game.start(game.difficulty(), ++seed);
            if (e == Game::Exit::Menu && online) { lobby.leave(); online = false; }
            if (e == Game::Exit::Menu || e == Game::Exit::Next) {
                const Progress now = files.progress();
                playing = false;
                choosing = e == Game::Exit::Next && m;
                stars = now.total();
                if (choosing) { screen.level = game.difficulty(); screen.open(now, m->id, game.won()); }
                renderer.reset(backdrop);
            }
        } else {
            menu.turn += dt;
            orbit.target = {static_cast<float>(map->w) * 0.46f, 0, static_cast<float>(map->h) * 0.52f};
            orbit.distance = 330;
            orbit.tilt = -0.45f;
            orbit.yaw = 0.25f * std::sin(menu.turn * 0.07f);
            renderer.begin(backdrop, orbit, 0, dt, 0, true);
            renderer.end(backdrop, 0, dt);
            ui.begin(in);
            const int pressed = ui.presses;
            const text::Lang spoken = text::lang;
            const CampaignScreen::Choice m = choosing ? screen.draw(ui, in, renderer.mapTexture(), menu.turn) : CampaignScreen::Choice::None;
            const Lobby::Choice l = online ? lobby.draw(ui, in, renderer.mapTexture(), menu.turn) : Lobby::Choice::None;
            const Menu::Choice c = choosing || online ? Menu::Choice::None : menu.draw(ui, in, files.when(), stars, screen.most());
            if (ui.presses != pressed) audio.play(synth::Cue::Click);
            audio.update({}, dt);
            if (text::lang != spoken) files.keep({text::lang == text::Lang::Ar, renderer.shadows, audio.effects, audio.music, renderer.wanted, audio.alerts, Game::cinema, Game::reportsMode, Game::alertInterval});
            if (c == Menu::Choice::Continue) {
                playing = game.resume(files.load());
                menu.trouble = playing ? "" : pick("الملف المحفوظ تالف ولا يمكن فتحه", "The saved file is damaged and cannot be opened");
            }
            if (c == Menu::Choice::Start) { game.start(menu.difficulty, ++seed); playing = true; }
            if (c == Menu::Choice::Quit) break;
            if (c == Menu::Choice::Online) { lobby.open(); online = true; }
            if (l == Lobby::Choice::Back) { lobby.leave(); online = false; }
            if (c == Menu::Choice::Campaign) { screen.level = std::min(menu.difficulty, gc::Difficulty::Hard); screen.open(files.progress()); choosing = true; }
            if (m == CampaignScreen::Choice::Start) { game.begin(screen.chosen(), screen.level, ++seed); playing = true; }
            if (m == CampaignScreen::Choice::Back) choosing = false;
        }
        if (!in.screenshot.empty()) {
            rlDrawRenderBatchActive();
            const Image shot{rlReadScreenPixels(GetScreenWidth(), GetScreenHeight()), GetScreenWidth(), GetScreenHeight(), 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            if (!ExportImage(shot, in.screenshot.c_str())) { std::printf("cannot write %s\n", in.screenshot.c_str()); ++in.failures; }
            UnloadImage(shot);
            in.screenshot.clear();
        }
        EndDrawing();
    }
    if (in.scripted() && in.left()) { std::printf("SCRIPT: the game closed with %d steps still to do\n", static_cast<int>(in.left())); ++in.failures; }
    lobby.leave();
    const int failures = in.failures + game.failures;
    if (in.scripted()) std::printf("SCRIPT finished, %d failures\n", failures);
    std::fflush(stdout);
    audio.close();
    CloseWindow();
    return failures ? 3 : 0;
}
