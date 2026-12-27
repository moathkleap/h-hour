// The H-Hour match server.
//   H-Hour-server [--port 7420] [--rooms 4] [--data <folder>] [--local]
// --local: reachable from this computer only, for tests.
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include "net/Server.h"

namespace {
std::atomic<bool> gStop{false};
void line(const std::string& s) {
    char at[32];
    const std::time_t t = std::time(nullptr);
    std::strftime(at, sizeof at, "%Y-%m-%d %H:%M:%S", std::localtime(&t));
    std::printf("%s  %s\n", at, s.c_str());
    std::fflush(stdout);
}
}  // namespace

int main(int argc, char** argv) {
    net::Server::Options o;
    o.log = line;
    std::string data;
    for (int i = 1; i < argc; ++i) {
        const auto value = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (!std::strcmp(argv[i], "--port")) o.port = static_cast<uint16_t>(std::atoi(value()));
        else if (!std::strcmp(argv[i], "--rooms")) o.rooms = std::max(1, std::min(64, std::atoi(value())));
        else if (!std::strcmp(argv[i], "--data")) data = value();
        else if (!std::strcmp(argv[i], "--local")) o.local = true;
        else { std::printf("H-Hour-server [--port 7420] [--rooms 4] [--data <folder>] [--local]\n"); return 2; }
    }
    o.guests = o.rooms * gc::World::kMaxPlayers + 16;
    const std::string exe = argv[0];
    const size_t cut = exe.find_last_of("/\\");
    const std::string here = cut == std::string::npos ? "." : exe.substr(0, cut);
    std::vector<std::string> files;
    for (const std::string& dir : data.empty() ? std::vector<std::string>{here + "/data", here + "/../data", "data"} : std::vector<std::string>{data}) {
        files.clear();
        bool all = true;
        for (const char* f : net::kDataFiles) { bool ok = false; files.push_back(gc::readFile(dir + "/" + f, ok)); all = all && ok; }
        if (all) break;
        files.clear();
    }
    if (files.empty()) { std::printf("The game's data folder was not found. Name it with --data.\n"); return 1; }
    gc::GameData rules;
    gc::Map map;
    std::string error = rules.load(files[0], files[1], files[2]);
    if (error.empty()) error = map.load(files[3], files[4], files[5]);
    if (!error.empty()) { std::printf("%s\n", error.c_str()); return 1; }

    net::Server server(rules, map, net::dataHash(files), o);
    if (!server.open(error)) { std::printf("%s\n", error.c_str()); return 1; }
    std::signal(SIGINT, [](int) { gStop = true; });
    std::signal(SIGTERM, [](int) { gStop = true; });
    line("H-Hour match server, port " + std::to_string(server.port()) + ", up to " + std::to_string(o.rooms) + " rooms");
    if (!o.local) for (const std::string& a : net::ownAddresses()) line("on this network: " + a + (server.port() == net::kPort ? "" : ":" + std::to_string(server.port())));
    server.run(gStop);
    line("stopped");
    return 0;
}
