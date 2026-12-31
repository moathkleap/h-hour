#include "Storage.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <sstream>
#include "gc/Data.h"
#include "raylib.h"

bool Storage::write(const std::string& name, const std::string& bytes) const {
    std::error_code e;
    std::filesystem::create_directories(dir_, e);
    const std::string path = dir_ + "/" + name, fresh = path + ".new";
    FILE* f = std::fopen(fresh.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = std::fclose(f) == 0 && ok;
    if (ok) std::filesystem::rename(fresh, path, e);
    if (!ok || e) std::filesystem::remove(fresh, e);
    return ok && !e;
}

bool Storage::save(const std::string& bytes, bool automatic) const { return write(automatic ? "auto.gcsave" : "battle.gcsave", bytes); }

std::string Storage::newest() const {
    std::string best;
    for (const char* name : {"/battle.gcsave", "/auto.gcsave"}) {
        const std::string path = dir_ + name;
        if (FileExists(path.c_str()) && (best.empty() || GetFileModTime(path.c_str()) > GetFileModTime(best.c_str()))) best = path;
    }
    return best;
}

std::string Storage::when() const {
    const std::string path = newest();
    if (path.empty()) return "";
    const std::time_t t = static_cast<std::time_t>(GetFileModTime(path.c_str()));
    char s[32] = {};
    if (const std::tm* local = std::localtime(&t)) std::strftime(s, sizeof s, "%Y-%m-%d  %H:%M", local);
    return s;
}

std::string Storage::load() const {
    bool ok = false;
    const std::string path = newest();
    return path.empty() ? "" : gc::readFile(path, ok);
}

Settings Storage::settings() const {
    Settings s;
    bool ok = false;
    const std::string text = gc::readFile(dir_ + "/settings.txt", ok);
    int arabic = 1, shadows = 1, effects = 80, music = 50, rich = s.rich, alerts = -1, camera = s.camera, reports = s.reports, interval = s.interval;  // older files end after the music or the graphics
    if (ok && std::sscanf(text.c_str(), "arabic %d shadows %d effects %d music %d graphics %d alerts %d camera %d reports %d interval %d", &arabic, &shadows, &effects, &music, &rich, &alerts, &camera, &reports, &interval) >= 4)
        s = {arabic != 0, shadows != 0, static_cast<float>(std::clamp(effects, 0, 100)) / 100, static_cast<float>(std::clamp(music, 0, 100)) / 100, rich != 0, static_cast<float>(std::clamp(alerts < 0 ? effects : alerts, 0, 100)) / 100, std::clamp(camera, 0, 2), std::clamp(reports, 0, 2), std::clamp(interval, 15, 60)};
    return s;
}

Progress Storage::progress() const {
    Progress p;
    bool ok = false;
    std::istringstream text(gc::readFile(dir_ + "/campaign.txt", ok));
    std::string line;
    while (ok && std::getline(text, line)) {  // a line that makes no sense is left out, the others count
        std::istringstream words(line);
        std::string id;
        std::array<int, 3> s{};
        if (words >> id >> s[0] >> s[1] >> s[2] && id.size() <= 24 && std::all_of(s.begin(), s.end(), [](int n) { return n >= 0 && n <= 3; })) p.stars[id] = s;
    }
    return p;
}

void Storage::keep(const Progress& p) const {
    std::string text;
    for (const auto& [id, s] : p.stars) text += id + " " + std::to_string(s[0]) + " " + std::to_string(s[1]) + " " + std::to_string(s[2]) + "\n";
    write("campaign.txt", text);
}

void Storage::keep(const Settings& s) const {
    char text[128];
    std::snprintf(text, sizeof text, "arabic %d\nshadows %d\neffects %.0f\nmusic %.0f\ngraphics %d\nalerts %.0f\ncamera %d\nreports %d\ninterval %d\n", s.arabic, s.shadows, static_cast<double>(s.effects * 100), static_cast<double>(s.music * 100), s.rich, static_cast<double>(s.alerts * 100), s.camera, s.reports, s.interval);
    write("settings.txt", text);
}

Online Storage::online() const {
    Online o;
    bool ok = false;
    std::istringstream text(gc::readFile(dir_ + "/online.txt", ok));
    for (std::string* s : {&o.name, &o.address, &o.code, &o.token}) if (!ok || !std::getline(text, *s) || s->size() > 200) { s->clear(); break; }
    return o;
}

void Storage::keep(const Online& o) const { write("online.txt", o.name + "\n" + o.address + "\n" + o.code + "\n" + o.token + "\n"); }
