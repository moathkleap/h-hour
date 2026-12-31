// Files the game writes: saved battles, the campaign's stars and the player's settings, in the "saves" folder.
#pragma once
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include "Device.h"

// Stars won in the campaign, by mission and level. It opens missions and decides nothing in a battle.
struct Progress {
    std::map<std::string, std::array<int, 3>> stars;
    int of(const std::string& id) const { const auto it = stars.find(id); return it == stars.end() ? 0 : std::max({it->second[0], it->second[1], it->second[2]}); }  // the best at any level
    bool won(const std::string& id) const { return of(id) > 0; }
    int total() const { int n = 0; for (const auto& [id, s] : stars) n += of(id); return n; }
};

struct Settings { bool arabic = true, shadows = true; float effects = 0.8f, music = 0.5f; bool rich = !device::kPhone; float alerts = 0.8f; int camera = 2, reports = 0, interval = 30; };  // rich: the enhanced graphics level; camera: see Game::cinema

// For playing online: the name others see, the last server, and the way back into a match after a crash.
struct Online { std::string name, address, code, token; };

class Storage {
public:
    void use(const std::string& dir) { dir_ = dir; }
    // A battle is written beside the old file and then takes its place, so a crash cannot cost both.
    bool save(const std::string& bytes, bool automatic) const;
    bool exists() const { return !newest().empty(); }
    std::string newest() const;              // path of the latest saved battle, empty if there is none
    std::string when() const;                // its local date and time
    std::string load() const;                // its content
    Settings settings() const;
    void keep(const Settings& s) const;
    Progress progress() const;
    void keep(const Progress& p) const;
    Online online() const;
    void keep(const Online& o) const;

private:
    bool write(const std::string& name, const std::string& bytes) const;
    std::string dir_;
};
