// Immediate-mode interface in the game's style: dark metal, gold edges, blue light.
// Layout is written left to right in units of 1/900 of the window height, or larger ones on a phone; Arabic mirrors it.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "Input.h"
#include "raylib.h"

namespace theme {
constexpr Color gold{214, 170, 84, 255}, goldDim{128, 104, 58, 255}, blue{84, 164, 236, 255}, text{226, 230, 234, 255}, dim{142, 152, 163, 255},
    green{96, 206, 128, 255}, red{236, 92, 78, 255}, amber{240, 184, 72, 255}, ink{9, 12, 16, 255};
}

class Ui {
public:
    enum Align { Start, Centre, End };
    bool rtl = true;

    void begin(Input& in);
    float w() const { return w_; }
    float h() const { return h_; }              // 900, but 560 to 720 on phones and tablets, where everything has to be large enough for a finger
    bool touch() const { return in_ && in_->touch; }
    float dotsPerInch = 420;                    // of the screen; asked only for touch
    float cutLeft = 0, cutRight = 0;            // pixels at the sides taken by a camera
    float scale() const { return s_; }
    Rectangle px(Rectangle r) const;            // layout units to pixels, mirrored for Arabic
    Vector2 mouse() const { return {in_->mouse.x, in_->mouse.y}; }
    bool over(Rectangle r) const { return CheckCollisionPointRec(in_->mouse, px(r)); }
    bool captured() const { return captured_; }  // the mouse is on the interface, not on the battlefield
    void capture(Rectangle r) { if (over(r)) captured_ = true; }

    float label(const std::string& s, float x, float y, float size, Color c, Align a = Start, bool bold = false);  // returns the width
    void labelPx(const std::string& s, float x, float y, float size, Color c, bool bold, Color shadow = {0, 0, 0, 190});  // centred at a pixel
    float width(const std::string& s, float size, bool bold = false);
    std::vector<std::string> lines(const std::string& s, float size, float wide, bool bold = false);  // broken between words
    float paragraph(const std::string& s, float x, float y, float size, Color c, float wide, bool bold = false);  // returns the height
    void star(float x, float y, float r, bool lit);
    void panel(Rectangle r, bool accent = true);
    void box(Rectangle r, Color fill, Color edge);
    void bar(Rectangle r, float part, Color c);
    void image(const Texture2D& t, Rectangle r, Color tint = WHITE);  // never mirrored
    bool button(const std::string& name, const std::string& caption, Rectangle r, float size = 17, bool on = false);
    bool slider(const std::string& name, const std::string& caption, Rectangle r, float& value);  // 0..1; true while it is being moved
    // A line to type into; `focus` names the one that has the keyboard. Returns true when Enter is pressed in it.
    // On a phone the system's keyboard asks for it under the title; `plain` for codes and addresses.
    bool field(const std::string& name, Rectangle r, std::string& value, size_t letters, const std::string& hint, const std::string& title = "", bool plain = false);
    std::string focus;
    int presses = 0;                                     // buttons pressed so far, for the click sound
    bool hot(const std::string& name, Rectangle r);  // registers a control for scripts and says whether the mouse is on it
    bool clicked(Rectangle r) const { return over(r) && in_->pressed(Input::Left); }
    bool rightClicked(Rectangle r) const { return over(r) && in_->pressed(Input::Right); }

private:
    const Font& font(int px, bool bold);
    Input* in_ = nullptr;
    float left() const { return touch() ? cutLeft : 0; }
    float w_ = 1600, h_ = 900, s_ = 1;
    std::string asking_;  // the field the phone's keyboard is open for
    bool captured_ = false;
    std::map<int, Font> fonts_;
};
