// Mesh construction kit: textured, bevelled parts with baked contact shading and simple moving pieces.
// Forward is +X, up is +Y, one unit is one map cell. Every model in the game is made from these parts.
#pragma once
#include <cmath>
#include <initializer_list>
#include <vector>
#include "raylib.h"
#include "raymath.h"

// Surface kinds. Each is one layer of the texture arrays made in Materials.cpp.
enum Mat : unsigned char { Painted, Concrete, Corrugated, Apron, Roof, Glass, Facade, Office, Armour, Track, Rubber, Steel, Rust, Louver, Plaster, Cloth, Najdi, Sand, MatCount };
inline constexpr float kTile[MatCount] = {1.0f, 1.3f, 0.64f, 1.7f, 1.3f, 1.0f, 1.0f, 1.0f, 0.62f, 0.17f, 0.2f, 0.6f, 0.7f, 0.34f, 1.2f, 0.22f, 0.5f, 1.6f};  // cells covered by one repeat

struct Paint {
    unsigned char r, g, b;
    Mat m = Painted;
    unsigned char mask = 0;  // 255: the owner's colour, 128: painted in the owner's colour as light or dark as this paint, 64: glowing lamp
};
constexpr Paint own(Paint p) { p.mask = 128; return p; }
constexpr Paint dye(Paint p, int r, int g, int b) { return {static_cast<unsigned char>(r), static_cast<unsigned char>(g), static_cast<unsigned char>(b), p.m, p.mask}; }

class Builder {
public:
    struct Vert { Vector3 p, n; Vector2 uv; Paint c; Vector4 motion; float ao; };
    std::vector<Vert> v;  // three per triangle
    float coarse = 0;             // for the version drawn from far away: parts smaller than this are left out

    // Moving parts turn about the sideways axis through (x, y). rate is radians per unit of travel (or
    // second); with swing > 0 the part rocks by that angle instead of spinning, with swing < 0 its texture slides.
    void motion(float x, float y, float rate, float swing = 0) { motion_ = {x, y, rate, swing}; }
    void still() { motion_ = {0, 0, 0, 0}; }

    // Everything added until leave() is turned by yaw and moved to o.
    void enter(Vector3 o, float yaw = 0) { stack_.push_back({origin_, yaw_}); origin_ = place(o); yaw_ += yaw; }
    void leave() { origin_ = stack_.back().o; yaw_ = stack_.back().yaw; stack_.pop_back(); }

    // Flat convex polygon, turned to face away from `inside`.
    void face(const std::vector<Vector3>& p, Vector3 inside, Paint c, const Vector2* uv = nullptr);
    void sheet(Vector3 a, Vector3 b, Vector3 d, Vector3 e, Paint c);  // visible from both sides

    void box(Vector3 base, Vector3 size, Paint c, float bevel = 0.012f);
    void slab(Vector3 base, Vector3 size, Paint side, Paint top, float bevel = 0.012f);
    // Convex outline (x, z) at the bottom and at the top; the same number of points.
    void loft(const std::vector<Vector2>& low, const std::vector<Vector2>& high, float y0, float y1, Paint side, Paint top);
    // Convex side view (x, y) pulled sideways to +-half; `lean` narrows the points above `from`.
    void hull(const std::vector<Vector2>& side, float half, Paint c, float from = 1e9f, float lean = 0);
    void tube(Vector3 a, Vector3 b, float r0, float r1, Paint c, int seg = 12, bool caps = true);
    void ball(Vector3 o, float r, Paint c, int seg = 14, float squash = 1, bool half = false);
    void beam(Vector3 a, Vector3 b, float w, Paint c);
    void pipe(std::initializer_list<Vector3> path, float r, Paint c, int seg = 8);
    // Smooth body along the x axis through rounded cross-sections: half width w, half height h, `square` 2 is an ellipse.
    struct Rib { float x, y, w, h, square = 2, z = 0; };
    void body(const std::vector<Rib>& ribs, Paint c, int seg = 20);
    // Tapered wing or fin between two chords (front edge, back edge, thickness, place of the chord).
    struct Chord { float front, back, thick; Vector3 at; };  // front and back are added to at.x
    void wing(const Chord& root, const Chord& tip, Paint c, Vector3 thickness = {0, 1, 0});
    void crate(Vector3 a, Vector3 b, float width, float height, Paint c);  // box around the line a-b, level sideways

    // Compound parts
    void walls(Vector3 base, Vector3 size, Mat m, Paint tint, int floors, float cell, Paint roof, float parapet = 0.05f);
    void lattice(Vector3 base, float h, float w0, float w1, int bays, float t, Paint c);
    void truss(Vector3 a, Vector3 b, float depth, int bays, float t, Paint c);
    void railing(std::initializer_list<Vector3> path, float h, Paint c);
    void ladder(Vector3 foot, float h, float facing, Paint c);
    void wheel(float x, float z, float r, float width, float side, bool heavy = false);
    void track(float half, float r, float z, float width);
    void cooler(Vector3 o, float s);          // roof air conditioner
    void lamp(Vector3 o, float h);
    void sandbags(Vector3 a, Vector3 b, int layers);
    void container(Vector3 o, float yaw, Paint c);
    void barrel(Vector3 o, Paint c);
    void fence(std::initializer_list<Vector3> path, float h);
    void storageTank(Vector3 o, float r, float h, Paint c, Paint band);
    void dish(Vector3 o, float r, float yaw, float pitch);

    // Splits long faces so shading can vary along them, then stores how open each vertex is to the sky.
    void bake(float edge, float voxel, float reach, bool ground);
    Mesh upload() const;

private:
    struct Frame { Vector3 o; float yaw; };
    Vector3 turn(Vector3 p) const { const float c = std::cos(yaw_), s = std::sin(yaw_); return {p.x * c - p.z * s, p.y, p.x * s + p.z * c}; }
    Vector3 place(Vector3 p) const { return Vector3Add(origin_, turn(p)); }
    void tri(Vector3 a, Vector3 b, Vector3 d, Vector3 na, Vector3 nb, Vector3 nd, Vector2 ta, Vector2 tb, Vector2 td, Paint c);

    Vector4 motion_{0, 0, 0, 0};
    Vector3 origin_{0, 0, 0};
    float yaw_ = 0;
    std::vector<Frame> stack_;
};

void onCard(Mesh& m);  // uploads a mesh and lets go of its copy in memory

// Shared paints
inline constexpr Paint kTeam{255, 255, 255, Painted, 255}, kTeamArmour{255, 255, 255, Armour, 255}, kTeamSheet{255, 255, 255, Corrugated, 255};
inline constexpr Paint kTan{196, 172, 128, Armour, 128}, kTanDark{138, 122, 92, Armour, 128}, kGun{74, 74, 70, Steel}, kBlack{34, 34, 36, Painted}, kRubber{58, 56, 54, Rubber};
inline constexpr Paint kSteel{168, 172, 176, Steel}, kSteelDark{96, 100, 106, Steel}, kWhite{226, 224, 216, Painted}, kYellow{222, 170, 40, Painted}, kRed{176, 44, 34, Painted}, kRustPipe{178, 112, 76, Rust};
inline constexpr Paint kConcrete{190, 184, 170, Concrete}, kConcreteDark{146, 141, 130, Concrete}, kPad{176, 168, 150, Apron}, kAsphalt{92, 90, 88, Apron}, kRoof{150, 142, 130, Roof}, kRoofPale{204, 196, 180, Roof};
inline constexpr Paint kWall{216, 200, 168, Plaster}, kWallPale{232, 224, 206, Plaster}, kSheet{188, 190, 186, Corrugated}, kSheetTan{196, 180, 146, Corrugated}, kGlass{150, 178, 192, Glass}, kVent{150, 152, 150, Louver}, kCanvas{160, 146, 108, Cloth}, kLamp{255, 232, 176, Painted, 64}, kBeacon{255, 60, 40, Painted, 64};
