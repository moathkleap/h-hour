// The match server. It alone runs the battles: players send wishes, and get back what their side can see.
#pragma once
#include <atomic>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "Protocol.h"
#include "Socket.h"
#include "gc/Ai.h"
#include "gc/View.h"

namespace net {

class Server {
public:
    struct Options {
        uint16_t port = kPort;       // 0: any free one
        bool local = false;          // reachable from this computer only
        int rooms = 4, guests = 64;  // rooms at the same time, connections at the same time
        float greeting = 8;          // seconds a new connection has to say who it is
        float standIn = 60;          // seconds until a computer takes over for a player whose connection is gone
        float speed = 1;             // tests only: faster than real time
        void (*log)(const std::string&) = nullptr;
    };
    Server(const gc::GameData& data, const gc::Map& map, uint64_t dataHash, Options o);
    ~Server();
    bool open(std::string& error);
    uint16_t port() const { return door_.port(); }
    void step(int patience);                                    // serves whoever has something to say, and moves the battles on; waits up to so many milliseconds
    void run(const std::atomic<bool>& stop) { while (!stop) step(10); }
    int battles() const;
    double slowest = 0;                                         // milliseconds of the slowest tick so far
    const gc::World* world(const std::string& code) const;      // tests only

private:
    using Clock = std::chrono::steady_clock;
    struct Hall;
    struct Guest {
        explicit Guest(Socket s) : link(std::move(s), kFromPlayer) {}
        Link link;
        std::string from, name;
        bool greeted = false, gone = false;
        Hall* hall = nullptr;
        int slot = -1;
        float allowance = 40;  // messages this guest may still send at once
        int misses = 0;        // wrong room codes
        Clock::time_point since, heard;  // connected, and last message
    };
    struct Commander {         // one player number of a battle
        uint8_t slot = 0;
        std::unique_ptr<gc::ViewWriter> view;
        std::unique_ptr<gc::AiPlayer> ai;
        bool person = false, quit = false;
        double awaySince = -1;
    };
    struct Hall {              // a room and its battle
        Room room;
        std::array<uint64_t, gc::World::kMaxPlayers> tokens{};
        std::array<Guest*, gc::World::kMaxPlayers> guests{};
        std::unique_ptr<gc::World> world;
        std::vector<Commander> commanders;
        Opening opening;
        Clock::time_point due, empty;
        uint64_t seed = 0;
        bool told = false;     // the end of the battle
    };

    void greet();
    void hear(Guest& g, Ask kind, const std::string& content);
    void refuse(Guest& g, Error e);
    void say(Guest& g, Tell kind, gc::Archive& a) { g.link.send(static_cast<uint8_t>(kind), a.bytes()); }
    void sit(Guest& g, Hall& h, int slot);
    void leave(Guest& g, bool forGood);
    void tellRoom(Hall& h);
    void tellNews(Hall& h, News what, int slot);
    void begin(Hall& h, Guest& g);
    void welcomeBack(Hall& h, int slot);
    void move(Hall& h);
    int commanderOf(const Hall& h, int slot) const;
    uint8_t freeCity(const Hall& h) const;
    void log(const std::string& s) const { if (options_.log) options_.log(s); }

    const gc::GameData& data_;
    const gc::Map& map_;
    const uint64_t dataHash_;
    const Options options_;
    std::vector<uint8_t> cities_;
    Socket door_;
    std::vector<std::unique_ptr<Guest>> guests_;
    std::vector<std::unique_ptr<Hall>> halls_;
    Clock::time_point last_;
};

}  // namespace net
