// Plays the synthesised sounds: one-shot effects placed on the battlefield, ambience that follows
// what is near the camera, and two pieces of music that change over with the fighting.
#pragma once
#include <array>
#include <atomic>
#include <string>
#include <thread>
#include <vector>
#include "Synth.h"
#include "gc/Types.h"
#include "raylib.h"

class Audio {
public:
    ~Audio() { close(); }
    void open();                             // starts computing the sounds in the background and opens the device
    void record(const std::string& file) { tape_ = file; }  // tests: silent speakers, the mix goes to a file
    void close();

    float effects = 0.8f, music = 0.5f, alerts = 0.8f;  // volumes the player sets, 0..1

    // Call every frame: where the camera looks, and what surrounds it (0..1 each).
    struct Scene { gc::Vec2 at; float yaw = 0, distance = 34, engines = 0, plant = 0, pump = 0, rotor = 0, jets = 0, waves = 0, ships = 0, tracks = 0, battle = 0; bool playing = false, paused = false; };
    void update(const Scene& s, float dt);

    void play(synth::Cue c, float volume = 1, float pan = 0.5f, float pitch = 1);
    void at(synth::Cue c, gc::Vec2 where, float volume = 1);  // louder near the camera, panned to its side
    int count(const std::string& cue) const;                 // how often a cue was asked for, for the tests
    bool working() const { return ready_ && device_; }

private:
    static constexpr int kVoices = 5;                        // of each take
    static constexpr size_t kCues = static_cast<size_t>(synth::Cue::Count), kLoops = static_cast<size_t>(synth::Loop::Count);
    void prepare();
    void upload();
    static void fill(void* out, unsigned frames);
    static void limit(void* out, unsigned frames);   // rounds off the peaks when many things explode at once
    static void listen(void* out, unsigned frames);

    static bool warns(synth::Cue c);                 // belongs to the alerts, which have their own volume and are heard above the rest
    struct Voices { std::array<Sound, static_cast<size_t>(kVoices * synth::kTakes)> v{}; int takes = 0, last = 0; float since = 10; };
    std::array<Voices, kCues> cues_{};
    std::array<int, kCues> asked_{};
    std::array<std::array<synth::Wave, synth::kTakes>, kCues> waves_;
    std::array<synth::Wave, kLoops> loops_;
    std::array<synth::Wave, 2> pieces_;                       // calm, battle
    std::array<std::atomic<float>, kLoops + 2> level_{};      // wanted loudness of loops and pieces, read by the audio thread
    std::array<float, kLoops + 2> now_{};
    size_t clock_ = 0;
    std::thread worker_;
    std::atomic<bool> computed_{false};
    bool device_ = false, ready_ = false;
    AudioStream stream_{};
    Scene scene_;
    float fight_ = 0;
    float crowd_ = 0;                                // how much is being shot just now: small arms step back when it is a lot
    float duck_ = 0, distant_ = 10;                  // everything else steps back for an alert; since the last guns from afar
    gc::Rng rng_;
    std::string tape_;
    std::vector<float> taped_;
    static Audio* self_;
};
