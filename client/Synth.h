// Every sound of the game, computed at start-up. No recording is used, so nothing needs a licence.
#pragma once
#include <vector>

namespace synth {

constexpr int kRate = 44100;
using Wave = std::vector<float>;  // mono, or interleaved left/right for music

enum class Cue {
    Rifle, Autocannon, Cannon, Howitzer, Launch, Naval, Torpedo,  // firing
    Ricochet, Hit, Blast, Collapse, Whistle, Bomb, Splash,        // arriving
    Place, Built, Ready, Horn, Research, City, CityLost, Alarm, Cash,  // news
    Radio, Goal,                                        // the mission
    Click, Deny, Select, Order,                         // the player's own actions
    Victory, Defeat,
    Foot, Armour, Guns, Lock, Rotary, Turbine, Ship, Rig, Elite,       // a selection answers, by what it is
    Command, Barracks, Works, Airfield, Scope, Hum, Lab, Oil, Dock,    // so does a building
    Go, Strike, Guard, Rally, Mission,                                 // orders confirmed over the radio
    Siren, Contact, Chatter, Far,                                      // the base is attacked, something is on the radar, voices during a battle, guns beyond the horizon
    Count
};
constexpr const char* kCueNames[] = {"rifle", "autocannon", "cannon", "howitzer", "launch", "naval", "torpedo", "ricochet", "hit", "blast", "collapse", "whistle", "bomb", "splash", "place", "built", "ready", "horn",
                                     "research", "city", "citylost", "alarm", "cash", "radio", "goal", "click", "deny", "select", "order", "victory", "defeat",
                                     "foot", "armour", "guns", "lock", "rotary", "turbine", "ship", "rig", "elite", "command", "barracks", "works", "airfield", "scope", "hum", "lab", "oil", "dock",
                                     "go", "strike", "guard", "rally", "mission", "siren", "contact", "chatter", "far"};
static_assert(sizeof kCueNames / sizeof *kCueNames == static_cast<size_t>(Cue::Count));
constexpr int kTakes = 3;
constexpr int takes(Cue c) { return c <= Cue::Blast || c == Cue::Ricochet || c == Cue::Hit || (c >= Cue::Go && c != Cue::Siren && c != Cue::Contact) || c == Cue::Foot || c == Cue::Armour || c == Cue::Select || c == Cue::Order ? kTakes : 1; }  // what is heard often is recorded more than once
enum class Loop { Wind, Engines, Plant, Pump, Rotor, Jets, Waves, Ships, Tracks, Count };   // mono, seamless
constexpr const char* kLoopNames[] = {"wind", "engines", "plant", "pump", "rotor", "jets", "waves", "ships", "tracks"};

Wave cue(Cue c, int take = 0);
Wave loop(Loop l);
constexpr float kMusicSeconds = 160.0f / 3;  // both pieces: 16 bars at 72, 24 bars at 108 beats a minute
Wave music(bool battle);                     // stereo, seamless; same harmony, so one can fade into the other

}  // namespace synth
