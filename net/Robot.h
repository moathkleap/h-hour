// A player without a person: goes through the same door as everyone, and plays by what the server shows. For tests only.
#pragma once
#include <memory>
#include <string>
#include "Client.h"
#include "gc/Ai.h"

namespace net {

class Robot {
public:
    Robot(const gc::GameData& data, const gc::Map& map, uint64_t rules, const std::string& address, const std::string& name, const std::string& code, uint8_t city, uint8_t team)
        : line(rules), data_(data), map_(map), city_(city), team_(team) { line.connect(address, name, Client::Aim::Join, code); }
    void update() {
        line.update();
        if (line.phase() == Client::Phase::Room) {
            const Slot& s = line.room().slots[line.room().me];
            if (!asked_) { line.place(city_, team_); asked_ = true; }
            if (!s.ready && !told_) { line.ready(true); told_ = true; }
            if (s.ready) told_ = false;
        }
        if (line.opening) {
            world_ = std::make_unique<gc::World>(data_, map_, setupOf(map_, line.opening->seats));
            world_->mirror(line.opening->me, [this](const gc::Command& c) { line.command(c); });
            hands_ = std::make_unique<gc::AiPlayer>(line.opening->me, gc::Difficulty::Normal, 17);
            reader_ = gc::ViewReader();
            line.opening.reset();
        }
        while (world_ && !line.views.empty()) {
            if (!reader_.apply(line.views.front(), *world_)) { line.leave(); return; }
            line.views.pop_front();
            hands_->tick(*world_);
        }
    }
    Client line;

private:
    const gc::GameData& data_;
    const gc::Map& map_;
    const uint8_t city_, team_;
    bool asked_ = false, told_ = false;
    std::unique_ptr<gc::World> world_;
    std::unique_ptr<gc::AiPlayer> hands_;
    gc::ViewReader reader_;
};

}  // namespace net
