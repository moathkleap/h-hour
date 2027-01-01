// Saved battles. One description of the state (World::io, AiPlayer::io) serves writing and reading,
// so the two cannot drift apart. A file is accepted only if its checksum matches and every value in
// it is one the simulation could have produced; anything else is refused without touching the game.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "gc/Types.h"

namespace gc {

class World;
class AiPlayer;

class Archive {
public:
    Archive() = default;                                              // writes
    explicit Archive(std::string_view bytes, uint32_t version = kVersion) : version(version), in_(bytes), loading_(true) {}  // reads

    // 2: aircraft, 3: start cities, the opponent remembers lost outposts, 4: ships, 5: missions, 6: oil extractors, 7: attacks from two sides, groups on one road, 8: plans
    static constexpr uint32_t kVersion = 13, kOldest = 5;
    bool legacyScouts = false;  // 19-type technology branch, versions 11 and 12
    const uint32_t version = kVersion;  // of the file that is read

    bool loading() const { return loading_; }
    bool ok() const { return ok_; }
    bool finished() const { return ok_ && in_.empty(); }
    const std::string& bytes() const { return out_; }
    // While reading, a value that breaks a rule spoils the whole archive.
    void require(bool rule) { if (loading_ && !rule) ok_ = false; }

    template <class T> requires(std::is_arithmetic_v<T> || std::is_enum_v<T>)
    void operator()(T& v) {
        if constexpr (std::is_same_v<T, bool>) {  // any byte but 0 and 1 is not a bool
            uint8_t b = v;
            (*this)(b);
            require(b < 2);
            v = b == 1;
        } else {
            if (!loading_) { out_.append(reinterpret_cast<const char*>(&v), sizeof v); return; }
            if (!ok_ || in_.size() < sizeof v) { ok_ = false; v = T{}; return; }
            std::memcpy(&v, in_.data(), sizeof v);
            in_.remove_prefix(sizeof v);
            if constexpr (std::is_floating_point_v<T>) if (!std::isfinite(v)) { ok_ = false; v = 0; }
        }
    }
    void operator()(Vec2& v) { (*this)(v.x); (*this)(v.y); }
    void operator()(Rng& r) { (*this)(r.s); require(r.s != 0); }
    void operator()(std::string& s) {
        const size_t n = count(s.size(), 1);
        if (!loading_) { out_ += s; return; }
        s.assign(in_.substr(0, n));
        in_.remove_prefix(n);
    }
    template <class T, class F> void list(std::vector<T>& v, F each) {
        const size_t n = count(v.size(), 1);
        if (loading_) { v.clear(); v.resize(n); }
        for (T& x : v) { each(x); if (!ok_) return; }
    }
    template <class T> void operator()(std::vector<T>& v) { list(v, [this](T& x) { (*this)(x); }); }
    template <class T> void operator()(std::set<T>& s) {
        std::vector<T> v(s.begin(), s.end());
        (*this)(v);
        if (loading_) s = std::set<T>(v.begin(), v.end());
    }
    template <class K, class V, class F> void table(std::map<K, V>& m, F each) {
        const size_t n = count(m.size(), sizeof(K));
        if (!loading_) { for (auto& [k, v] : m) { K key = k; (*this)(key); each(v); } return; }
        m.clear();
        for (size_t i = 0; i < n && ok_; ++i) { K key{}; (*this)(key); each(m[key]); }
    }
    template <class K, class V> void operator()(std::map<K, V>& m) { table(m, [this](V& v) { (*this)(v); }); }

private:
    // A length can never exceed what is left of the file, so a bad one cannot exhaust memory.
    size_t count(size_t have, size_t each) {
        uint32_t n = static_cast<uint32_t>(have);
        (*this)(n);
        require(static_cast<uint64_t>(n) * each <= in_.size());
        return ok_ ? n : 0;
    }

    std::string out_;
    std::string_view in_;
    bool loading_ = false, ok_ = true;
};

void stage(Archive& a, struct Stage& s);  // one stage of a plan, in a file or a message

// The whole battle as bytes. `client` holds whatever the caller wants to keep with it (the camera, say).
std::string saveBattle(const World& world, const AiPlayer& ai, std::string client);
// Which mission it is (empty: a free battle) and at what level, so that the right world can be made for it. False if the file is no good.
bool savedBattle(std::string_view bytes, std::string& mission, Difficulty& level);
// Reads into a world and an opponent made for the same map, mission and players. On false both are
// unusable and must be thrown away.
bool loadBattle(std::string_view bytes, World& world, AiPlayer& ai, std::string& client);

}  // namespace gc
