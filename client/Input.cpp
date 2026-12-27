#include "Input.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "gc/Data.h"

namespace {
int keyCode(const std::string& n) {
    static const std::map<std::string, int> named = {
        {"esc", KEY_ESCAPE}, {"enter", KEY_ENTER}, {"space", KEY_SPACE}, {"tab", KEY_TAB}, {"home", KEY_HOME}, {"shift", KEY_LEFT_SHIFT}, {"ctrl", KEY_LEFT_CONTROL},
        {"left", KEY_LEFT}, {"right", KEY_RIGHT}, {"up", KEY_UP}, {"down", KEY_DOWN}, {"pageup", KEY_PAGE_UP}, {"pagedown", KEY_PAGE_DOWN}, {"plus", KEY_EQUAL}, {"minus", KEY_MINUS}, {"backspace", KEY_BACKSPACE}};
    if (const auto it = named.find(n); it != named.end()) return it->second;
    if (n.size() == 1 && n[0] >= 'a' && n[0] <= 'z') return KEY_A + (n[0] - 'a');
    if (n.size() == 1 && n[0] >= '0' && n[0] <= '9') return KEY_ZERO + (n[0] - '0');
    if (n.size() > 1 && n[0] == 'f') return KEY_F1 + std::atoi(n.c_str() + 1) - 1;
    return 0;
}
float num(const std::vector<std::string>& a, size_t i, float fallback = 0) { return i < a.size() ? static_cast<float>(std::atof(a[i].c_str())) : fallback; }
bool has(const std::vector<std::string>& a, const char* w) { for (const auto& s : a) if (s == w) return true; return false; }
}  // namespace

std::string Input::loadScript(const std::string& path) {
    bool ok = false;
    const std::string text = gc::readFile(path, ok);
    if (!ok) return "cannot read script " + path;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = line.substr(0, line.find('#'));
        std::istringstream words(line);
        Step s;
        words >> s.verb;
        for (std::string w; words >> w;) s.args.push_back(w);
        if (!s.verb.empty()) steps_.push_back(s);
    }
    scripted_ = true;
    return "";
}

void Input::poll() {
    for (int b = 0; b < 3; ++b) before_[b] = down_[b];
    const Vector2 old = mouse;
    wheel = 0;
    typed.clear();
    erase = false;
    if (!scripted_) {
        for (int c = GetCharPressed(); c > 0; c = GetCharPressed()) { int n = 0; const char* s = CodepointToUTF8(c, &n); typed.append(s, static_cast<size_t>(n)); }
        if (ctrl() && IsKeyPressed(KEY_V)) if (const char* s = GetClipboardText()) typed += s;
        erase = IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE);
        mouse = GetMousePosition();
        wheel = GetMouseWheelMove();
        for (int b = 0; b < 3; ++b) down_[b] = IsMouseButtonDown(b);
    } else {
        keysBefore_ = keys_;
        if (wait_ > 0) --wait_;
        else if (steps_.empty()) quit = true;
        else {
            const Step s = steps_.front();
            steps_.pop_front();
            run(s);
        }
        erase = keyPressed(KEY_BACKSPACE);
    }
    delta = {mouse.x - old.x, mouse.y - old.y};
}

// A script line becomes one step per frame: move the mouse, press, release.
void Input::run(const Step& s) {
    const auto then = [&](std::initializer_list<Step> more) { steps_.insert(steps_.begin(), more); };
    const auto& a = s.args;
    if (s.verb == "wait") wait_ = static_cast<int>(num(a, 0, 1));
    else if (s.verb == "move") mouse = {num(a, 0), num(a, 1)};
    else if (s.verb == "~down") down_[static_cast<int>(num(a, 0))] = true;
    else if (s.verb == "~up") down_[static_cast<int>(num(a, 0))] = false;
    else if (s.verb == "~keyup") keys_.clear();
    else if (s.verb == "press" || s.verb == "point" || s.verb == "at") {
        // press <widget> [right] | at <place...> [right] [double] | point <widget or place>: move only
        std::string where;
        for (const auto& w : a) if (w != "right" && w != "double") where += (where.empty() ? "" : " ") + w;
        const auto it = widgets.find(where);
        Vector2 p{};
        if (s.verb != "at" && it != widgets.end()) p = {it->second.x + it->second.width / 2, it->second.y + it->second.height / 2};
        else if (!locate || !locate(where, p)) { std::printf("SCRIPT: nothing called '%s' on screen\n", where.c_str()); ++failures; return; }
        mouse = p;
        const std::string b = has(a, "right") ? "1" : "0";
        if (s.verb == "point") return;
        if (has(a, "double")) then({{"~down", {b}}, {"~up", {b}}, {"~down", {b}}, {"~up", {b}}});
        else then({{"~down", {b}}, {"~up", {b}}});
    } else if (s.verb == "drag") {
        mouse = {num(a, 0), num(a, 1)};
        const std::string b = has(a, "middle") ? "2" : has(a, "right") ? "1" : "0";
        const float mx = (num(a, 0) + num(a, 2)) / 2, my = (num(a, 1) + num(a, 3)) / 2;
        then({{"~down", {b}}, {"move", {std::to_string(mx), std::to_string(my)}}, {"move", {a[2], a[3]}}, {"~up", {b}}});
    } else if (s.verb == "wheel") wheel = num(a, 0);
    else if (s.verb == "key") {
        for (size_t i = 0; i < a.size(); ++i) {
            if (keyCode(a[i])) keys_.insert(keyCode(a[i]));
            else { std::printf("SCRIPT: unknown key '%s'\n", a[i].c_str()); ++failures; }
        }
        then({{"~keyup", {}}});
    } else if (s.verb == "hold") {
        keys_.insert(keyCode(a[0]));
        wait_ = static_cast<int>(num(a, 1, 10));
        then({{"~keyup", {}}});
    } else if (s.verb == "keydown") keys_.insert(keyCode(a[0]));
    else if (s.verb == "keyup") keys_.clear();
    else if (s.verb == "type") for (const auto& w : a) typed += (typed.empty() ? "" : " ") + w;
    else if (s.verb == "until") {  // in real time: what is waited for happens on a server
        if (since_ < 0) since_ = GetTime();
        const bool done = ready && a.size() >= 3 && ready(a);
        const double most = static_cast<double>(num(a, 3, 20));
        if (!done && GetTime() - since_ < most) { steps_.push_front(s); WaitTime(0.003); return; }
        std::printf("%s until %s %s %s (%.1f s)\n", done ? "ok  " : "FAIL", a.empty() ? "?" : a[0].c_str(), a.size() > 1 ? a[1].c_str() : "?", a.size() > 2 ? a[2].c_str() : "?", GetTime() - since_);
        failures += !done;
        since_ = -1;
    }
    else if (s.verb == "shot") screenshot = a.empty() ? "shot.png" : a[0];
    else if (s.verb == "quit") quit = true;
    else if (command) command(s.verb, a);
}
