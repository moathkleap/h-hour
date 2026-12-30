// The finished picture of the enhanced graphics level. The world is drawn in real amounts of light into a buffer of its
// own; then follow the shade in corners and under vehicles, the glow around bright things, and the tones of a film.
#pragma once
#include <array>
#include "raylib.h"

class Picture {
public:
    bool open();   // needs an open window; false if this graphics chip cannot do it
    void close();
    bool opened() const { return film_.id != 0; }
    bool begin(int width, int height);                                          // everything is drawn into the buffer from here on
    void shade(float nearPlane, float farPlane, float fovy, float distance);     // once all solid things are drawn, inside the 3D mode
    void end(const RenderTexture2D* onto = nullptr);                             // puts the picture on the window, or into another one
    const std::array<float, 4>& lens() const { return lens_; }                   // near, far, and how much is seen sideways and upwards at a distance of 1
    static constexpr int kFarUnit = 15;                                          // after shade() a picture of half the size with the distance of all solid things is here

private:
    struct Target { unsigned buffer = 0, texture = 0; int width = 0, height = 0; };
    bool make(Target& t, int width, int height, unsigned format, unsigned kind);
    void drop(Target& t);
    bool size(int width, int height);
    void unsize();
    void pass(const Shader& s, const Target& to, std::initializer_list<unsigned> from, bool add = false);

    Shader far_{}, corners_{}, soften_{}, darken_{}, shrink_{}, grow_{}, film_{};
    RenderTexture2D stage_{};            // many samples for each point; its texture is the one of flat_
    unsigned colours_ = 0, depths_ = 0;  // of the stage: a buffer, and a texture with several samples for each point
    Target flat_, distance_, corner_, corner2_;
    std::array<Target, 5> glow_{};
    std::array<float, 4> lens_{};
};
