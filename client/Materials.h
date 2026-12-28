// Procedural surface textures for every model and for the ground (see Builder.h for the list).
#pragma once
#include <functional>
#include "raylib.h"

class Materials {
public:
    // Needs an open window; each surface is a square of `size` points. `told` hears how far it is, 0 to 1.
    bool create(int size, const std::function<void(float)>& told);
    void attach(const Shader& s) const;  // points the shader at the two texture arrays

private:
    static constexpr int kFirstUnit = 12;
    unsigned ids_[2] = {0, 0};
    int size_ = 0;
};
