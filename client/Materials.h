// Procedural surface textures for every model and for the ground (see Builder.h for the list).
#pragma once
#include <functional>
#include "raylib.h"

class Materials {
public:
    bool create(const std::function<void(float)>& told);  // needs an open window; `told` hears how far it is, 0 to 1
    void attach(const Shader& s) const;  // points the shader at the two texture arrays

private:
    static constexpr int kFirstUnit = 12;
    unsigned ids_[2] = {0, 0};
};
