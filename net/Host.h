// A match server that runs inside the game, on a thread of its own, for the friends of whoever opens it.
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include "Server.h"

namespace net {

class Host {
public:
    static std::unique_ptr<Host> open(const gc::GameData& data, const gc::Map& map, uint64_t rules, Server::Options o, std::string& error) {
        std::unique_ptr<Host> h(new Host(data, map, rules, o));
        if (!h->server_.open(error)) return nullptr;
        h->port_ = h->server_.port();
        h->thread_ = std::thread([s = h.get()] { s->server_.run(s->stop_); });
        return h;
    }
    ~Host() { stop_ = true; if (thread_.joinable()) thread_.join(); }
    uint16_t port() const { return port_; }

private:
    Host(const gc::GameData& data, const gc::Map& map, uint64_t rules, Server::Options o) : server_(data, map, rules, o) {}
    Server server_;
    uint16_t port_ = 0;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

}  // namespace net
