// Mouse and keyboard, read from the devices or replayed from a script file. The game cannot tell
// the difference, so scripted runs exercise the same code path as a person playing.
#pragma once
#include <deque>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "raylib.h"

class Input {
public:
    enum Button { Left, Right, Middle };
    Vector2 mouse{0, 0}, delta{0, 0};
    float wheel = 0;
    std::string typed;                                // letters typed since the last frame
    bool erase = false;                               // the backspace key, also while it is held

    bool down(Button b) const { return down_[b]; }
    bool pressed(Button b) const { return down_[b] && !before_[b]; }
    bool released(Button b) const { return !down_[b] && before_[b]; }
    bool keyDown(int k) const { return scripted_ ? keys_.count(k) != 0 : IsKeyDown(k); }
    bool keyPressed(int k) const { return scripted_ ? keys_.count(k) && !keysBefore_.count(k) : IsKeyPressed(k); }
    bool shift() const { return keyDown(KEY_LEFT_SHIFT) || keyDown(KEY_RIGHT_SHIFT); }
    bool ctrl() const { return keyDown(KEY_LEFT_CONTROL) || keyDown(KEY_RIGHT_CONTROL); }
    bool scripted() const { return scripted_; }

    std::string loadScript(const std::string& path);  // empty on success
    void poll();                                      // once per frame, before the game reads anything

    // What a script needs from the game.
    std::map<std::string, Rectangle> widgets;                  // named controls drawn in the last frame, in pixels
    std::function<bool(const std::string&, Vector2&)> locate;  // "hq 5 -2", "site hail", "unit own 0" to a pixel
    std::function<void(const std::string&, const std::vector<std::string>&)> command;  // sim, look, print, ...
    std::function<bool(const std::vector<std::string>&)> ready;  // until <metric> <op> <value> [seconds]: true once it is so
    std::string screenshot;  // set when the finished frame has to be saved
    bool quit = false;
    size_t left() const { return steps_.size(); }  // steps of the script not done yet
    int failures = 0;

private:
    struct Step { std::string verb; std::vector<std::string> args; };
    void run(const Step& s);
    void release() { for (bool& b : down_) b = false; }

    bool scripted_ = false;
    bool down_[3] = {}, before_[3] = {};
    std::set<int> keys_, keysBefore_;
    std::deque<Step> steps_;
    int wait_ = 0;
    double since_ = -1;  // when the wait for something began
};
