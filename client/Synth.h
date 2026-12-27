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
    Victory, Defeat, Count
};
constexpr const char* kCueNames[] = {"rifle", "autocannon", "cannon", "howitzer", "launch", "naval", "torpedo", "ricochet", "hit", "blast", "collapse", "whistle", "bomb", "splash", "place", "built", "ready", "horn",
                                     "research", "city", "citylost", "alarm", "cash", "radio", "goal", "click", "deny", "select", "order", "victory", "defeat"};
enum class Loop { Wind, Engines, Plant, Pump, Rotor, Jets, Waves, Ships, Count };   // mono, seamless
constexpr const char* kLoopNames[] = {"wind", "engines", "plant", "pump", "rotor", "jets", "waves", "ships"};

Wave cue(Cue c);
Wave loop(Loop l);
constexpr float kMusicSeconds = 160.0f / 3;  // both pieces: 16 bars at 72, 24 bars at 108 beats a minute
Wave music(bool battle);                     // stereo, seamless; same harmony, so one can fade into the other

}  // namespace synth
