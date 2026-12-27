#include "Protocol.h"

namespace net {

std::string tidyName(const std::string& s) {
    std::string out;
    int letters = 0;
    for (size_t i = 0; i < s.size() && letters < 16;) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        bool good = n && i + n <= s.size();
        uint32_t code = n == 1 ? c : n == 2 ? c & 0x1Fu : n == 3 ? c & 0x0Fu : c & 0x07u;
        for (size_t k = 1; good && k < n; ++k) {
            const unsigned char d = static_cast<unsigned char>(s[i + k]);
            good = (d & 0xC0) == 0x80;
            code = code << 6 | (d & 0x3Fu);
        }
        if (!good) { ++i; continue; }
        const bool plain = code >= 0x20 && code != 0x7F && !(code >= 0x80 && code < 0xA1) && !(code >= 0x200B && code <= 0x200F) && !(code >= 0x2028 && code <= 0x202E) && !(code >= 0x2060 && code <= 0x206F) &&
                           code != 0x061C && code != 0xFEFF && !(code >= 0xD800 && code < 0xE000) && !(code >= 0xE000 && code < 0xF900) && code < 0x20000;
        if (plain && !(code == ' ' && (out.empty() || out.back() == ' '))) { out.append(s, i, n); ++letters; }
        i += n;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

uint64_t dataHash(const std::vector<std::string>& files) {
    uint64_t h = 1469598103934665603ull;
    const auto mix = [&](unsigned char c) { h = (h ^ c) * 1099511628211ull; };
    for (const std::string& f : files) {
        for (const char c : f) if (c != '\r') mix(static_cast<unsigned char>(c));
        mix(0);
    }
    return h;
}

gc::Setup setupOf(const gc::Map& map, const std::vector<Seat>& seats) {
    gc::Setup s;
    s.fair = true;
    for (const Seat& p : seats) {
        s.startSites.push_back(p.city < map.sites.size() ? map.sites[p.city].id : "");
        s.teams.push_back(p.team);
    }
    return s;
}

std::vector<uint8_t> startCities(const gc::GameData& data, const gc::Map& map) {
    std::vector<uint8_t> v;
    int x = 0, y = 0;
    for (size_t i = 0; i < map.sites.size(); ++i)
        if (!map.sites[i].isProtected && gc::World::startAt(data, map, map.sites[i], true, x, y)) v.push_back(static_cast<uint8_t>(i));
    return v;
}

bool sound(const Opening& o, const std::vector<uint8_t>& cities) {
    if (o.seats.size() < 2 || o.seats.size() > gc::World::kMaxPlayers || o.me >= o.seats.size()) return false;
    for (size_t i = 0; i < o.seats.size(); ++i) {
        const Seat& s = o.seats[i];
        if (s.slot >= gc::World::kMaxPlayers || s.team >= gc::World::kMaxPlayers || std::find(cities.begin(), cities.end(), s.city) == cities.end()) return false;
        for (size_t k = 0; k < i; ++k) if (o.seats[k].slot == s.slot || o.seats[k].city == s.city) return false;
    }
    return true;
}

}  // namespace net
