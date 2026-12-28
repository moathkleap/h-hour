// Playing with others: finding a server or opening one, and the room where everyone picks a city and a team.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "Storage.h"
#include "Ui.h"
#include "net/Client.h"
#include "net/Host.h"
#include "net/Robot.h"

class Lobby {
public:
    enum class Choice { None, Back };

    Lobby(const gc::GameData& data, const gc::Map& map, const Storage& files, uint64_t rules, bool scripted, float serverSpeed);
    void open();                     // the screen appears
    void update();                   // the connection; every frame, whatever is on the screen
    void leave();                    // gives up the seat, and closes the server if it runs here
    bool hosting() const { return host_ != nullptr; }
    Choice draw(Ui& ui, Input& in, const Texture2D& country, float time);
    double metric(const std::string& name) const;                                        // for scripts
    void guest(const std::string& name, const std::string& city, uint8_t team);          // for scripts: a player without a person joins the server here
    net::Client line;

private:
    Choice drawDoor(Ui& ui, Input& in);
    Choice drawRoom(Ui& ui, Input& in, const Texture2D& country, float time);
    std::string cityName(uint8_t c) const;
    void drawCountry(Ui& ui, Input& in, const Texture2D& country, Rectangle r, float time);
    bool host();                     // opens a server on this computer
    void remember();
    std::string problem() const;

    const gc::GameData& data_;
    const gc::Map& map_;
    const Storage& files_;
    const uint64_t rules_;
    const bool scripted_;
    const float serverSpeed_;
    std::vector<uint8_t> cities_;
    std::unique_ptr<net::Host> host_;
    std::vector<std::unique_ptr<net::Robot>> guests_;
    std::vector<std::string> addresses_;
    Online kept_;
    std::string code_, trouble_;
    int wish_ = -1;                  // a seat to choose once the server has put a computer there
    uint8_t selected_ = 0;           // the seat whose city the next click on the map chooses
    bool told_ = false;              // the way back into this match has been written down
};
