// Drawing of the 3D world with raylib (OpenGL 3.3). Reads the simulation, never changes it.
#pragma once
#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "Device.h"
#include "Materials.h"
#include "Models.h"
#include "Picture.h"
#include "gc/World.h"
#include "raylib.h"

struct CameraRig {
    Vector3 target{0, 0, 0};
    float distance = 40, yaw = 0, tilt = 0;
    float lowest = 0.55f;  // angle above the ground; the event camera goes lower
    float pitch() const;
    Camera3D camera() const;
};

class Renderer {
public:
    // Empty on success. It takes a while: `told` is called often with how far it is, 0 to 1, and may draw a picture.
    std::string load(const gc::World& world, const std::string& dataDir, bool rich, const std::function<void(float)>& told);
    // The two graphics levels, light and enhanced (rich). They change nothing but the picture. `wanted` is what the player
    // chose; change() makes it so between two pictures and takes a moment.
    bool rich() const { return rich_; }
    bool canBeRich() const { return able_; }
    bool wanted = false;
    float ceremony = 0; // purely visual, never stalls simulation or remote players
    int landmarkCount() const {
        int count = 0;
        for (const auto& city : cities_) for (const auto& block : city) count += block.landmark;
        return count;
    }
    std::string change(const std::function<void(float)>& told);
    void reset(const gc::World& world);                                    // for a new match on the same map
    void onTick(const gc::World& world, gc::PlayerId me, bool revealAll);

    // begin() draws the world and leaves 3D mode open for ghost() and ring(); end() adds effects and closes it.
    void begin(const gc::World& world, const CameraRig& rig, float alpha, float dt, gc::PlayerId me, bool revealAll);
    void ghost(const gc::World& world, gc::BuildingType t, int cx, int cy, bool ok, gc::PlayerId me);
    void settle() { particles_.clear(); tracers_.clear(); wakes_.clear(); std::erase_if(wrecks_, [](const Wreck& k) { return k.falling; }); }  // after ticks nobody watched
    void ring(gc::Vec2 at, float radius, Color c, float width = 0.07f, float level = -100) const;  // follows the ground, but never below the level
    void arc(gc::Vec2 at, float radius, float from, float to, Color c, float width) const;  // part of a ring, turning from one direction to the other
    struct Cell { int x, y; Color c; bool raised; };
    void cells(const std::vector<Cell>& list) const;                         // coloured squares on the ground
    void end(const gc::World& world, float alpha, float dt);

    // The same moment seen by a second camera, drawn into a small picture of its own. Call it before begin(). Nothing
    // moves or grows older in it. `marks` draws on the ground. False if this graphics chip has no room for it.
    bool glance(const gc::World& world, const CameraRig& rig, float alpha, gc::PlayerId me, bool revealAll, int width, int height, const std::function<void()>& marks);
    const Texture2D& glanced() const { return glance_.texture; }           // upside down, as all such pictures
    void unwatch() { watching_ = false; }                                    // no more smoke and fire for the second camera

    gc::Vec2 unitPos(const gc::Unit& u, float alpha) const;
    float unitHeight(const gc::Unit& u, float alpha) const;  // where the unit is drawn, above the sea; aircraft fly above a smoothed ground
    std::vector<gc::Vec2> crashes;                            // places where a falling aircraft has just hit the ground
    float ground(gc::Vec2 p) const { return std::max(0.0f, map_->height(p)); }
    const Texture2D& icon(gc::UnitType t) const { return unitIcons_[static_cast<size_t>(t)].texture; }
    const Texture2D& icon(gc::BuildingType t) const { return buildingIcons_[static_cast<size_t>(t)].texture; }
    const Texture2D& mapTexture() const { return albedo_; }
    const Texture2D& fogTexture() const { return fogView_; }
    struct Remembered { gc::BuildingType type; gc::PlayerId owner; gc::Vec2 pos; float progress; uint8_t level = 1; };
    const std::map<gc::EntityId, Remembered>& remembered() const { return remembered_; }
    void remember(std::map<gc::EntityId, Remembered> m) { remembered_ = std::move(m); }
    static Color teamColor(gc::PlayerId p);
    static constexpr size_t kTones = 8;
    static std::string toneName(gc::PlayerId p);
    void turntable(gc::UnitType type, int level, gc::PlayerId owner, float angle, bool large);
    void buildingPreview(gc::BuildingType type, int level, gc::PlayerId owner, float angle);
    const Texture2D& preview() const { return preview_.texture; }
    void iconsFor(gc::PlayerId p);             // the pictures on the buttons in the colour of this player
    static std::array<uint8_t, kTones> tones;  // which colour each player has: in a match online, that of the seat in the room

    bool shadows = true;
    float share = 1;  // of the screen's width and height that the world is drawn with, then stretched (see Pace.h)
    // Models placed for close-up screenshots by the test scripts; no part of the match.
    struct Exhibit { int building = -1, unit = -1, town = -1; gc::Vec2 pos; float yaw = 0; gc::PlayerId owner = 0; float damage = 0, done = 1; int level = 1; };
    std::vector<Exhibit> exhibits;

private:
    struct Chunk { std::array<Mesh, 3> lod{}; Vector3 centre{}; float radius = 0; size_t kind = 1; };  // kind: 0 land, 1 land and water, 2 water
    struct Pose { gc::EntityId id = 0; gc::Vec2 pos; float heading = 0, turret = 0, travel = 0, floor = 0, y = 0, roll = 0, pitch = 0, engine = 0, pace = 0; int level = 1; };  // y: where aircraft and ships are drawn; engine: 0..1, of an extractor how far it is set up (its roll is the time it pumped); pace: smoothed speed of a vehicle, which rocks on its springs
    struct Wreck { gc::UnitType type; gc::Vec2 pos; float heading, age; bool falling = false; float y = 0, rise = 0, roll = 0, pitch = 0; gc::Vec2 speed{}; int level = 1; };
    struct Trail { gc::EntityId id = 0; std::vector<std::array<Vector3, 2>> tips; float strength = 0; };  // vapour from the wing tips
    struct Disc { Vector3 at, up; float radius, strength; };                                             // blur of a turning rotor
    struct Tracer { Vector3 from, to; float age, life, width; Color color; };
    struct Particle { Vector3 pos, vel; float age, life, size, grow; Color color; bool glow; float turn, spin; int look; };  // look: tile of the puff texture, 0 = soft light
    struct Spark { Vector3 pos, vel; float age, life; };
    struct Scorch { gc::Vec2 pos; float size, turn, age; bool foam = false; };  // foam: churned water in place of burnt ground
    struct WakePoint { gc::Vec2 at, aside; float age, force, turn; };
    struct Wake { gc::EntityId id = 0; float beam = 0.15f; std::vector<WakePoint> points; };
    struct Batch { const Models::Shape* shape; bool coarse, unfinished; gc::PlayerId owner; std::vector<Matrix> at; };
    struct Plane { Vector3 n; float d; };
    struct Lamp { Vector3 at; float reach; Vector3 glow; float age, life; };    // light thrown by an explosion, a shot or a fire
    struct RutPoint { gc::Vec2 at, aside; float age, deep; };
    struct Rut { gc::EntityId id = 0; float half = 0.15f, wide = 0.035f; std::vector<RutPoint> points; };  // tracks a vehicle leaves: how far from its middle, and half their width
    struct Extra { float damage = 0, cut = 1000, ghost = 0, phase = 0; };  // travels in the unused row of the instance matrix; phase drives moving parts

    void buildTerrain(const Image& ground, const std::function<void(float)>& told);
    std::string buildLines(const std::string& file);
    void buildCities();
    void makeIcons(const std::function<void(float)>& told);
    Shader makeShader(const char* vs, const char* fs, bool instanced, bool rich, const char* with = "") const;  // with: names to define
    void shine(Vector3 at, float reach, Vector3 glow, float life) { if (rich_ && lamps_.size() < 200) lamps_.push_back({at, reach, glow, 0, life}); }
    void drawRuts() const;
    std::vector<Shader*> programs(bool depth);
    void setUniforms(const Shader& s, Vector3 eye, float distance, bool shadowsOn, bool fogOn) const;
    void setLamps(const Shader& s) const;
    void prepare(const gc::World& w, const CameraRig& rig, float alpha, gc::PlayerId me, bool all, float aspect, bool shade);
    void solids(const CameraRig& rig, Picture& into);
    void loose(const gc::World& w, float alpha, float dt);                   // projectiles, smoke, fire
    static Vector2 depths(const CameraRig& rig) { return {std::max(0.2f, rig.distance * 0.05f), rig.distance * 7 + 80}; }
    void setFrustum(const Matrix& viewProjection);
    bool noted(Vector3 c, float r) const;                                    // near enough to one of the cameras to be given smoke and fire
    bool inView(Vector3 c, float r) const;
    void add(const Models::Shape& shape, gc::PlayerId owner, Matrix m, Extra e, float fineRange = 1e9f);
    void addBuilding(gc::BuildingType type, int level, gc::PlayerId owner, Vector3 at, float yaw, float turn,
                     Extra e, float detail, float reveal = 1000);
    void drawPreview(Camera3D camera, float size, bool large, const std::function<void()>& draw, bool groundClip=false);
    void addPair(const Models::Pair& p, gc::PlayerId owner, Vector3 pos, float heading, float head, bool tilt, Extra e, float fineRange = 1e9f, float pitch = 0, float roll = 0);
    void addAircraft(const Models::Pair& p, gc::PlayerId owner, Vector3 pos, float heading, float pitch, float roll, bool part, float turn, Extra e, float fineRange = 1e9f);
    float floorHeight(const gc::World& w, gc::BuildingType t, gc::Vec2 pos, float* low = nullptr) const;  // where a building stands; low: the lowest ground under it, if that had to be levelled
    void foundation(gc::Vec2 pos, int w, int h, float top, float low);
    float standHeight(const gc::World& w, const gc::Building& b) const;  // concrete under a building
    void collect(const gc::World& w, const CameraRig& rig, float alpha, gc::PlayerId me, bool all);
    void flush(bool shadow = false);
    void shadowPass(const CameraRig& rig);
    void updateFog(const gc::World& w, float dt, gc::PlayerId me, bool all);
    void burst(Vector3 at, float size, bool fire, bool ground = true);
    void splash(gc::Vec2 at, float size);
    bool wet(gc::Vec2 p) const { return map_->inside(p) && map_->terrain(map_->index(p)) == gc::Terrain::Sea; }
    float yardTurn(gc::BuildingType t, const gc::GameData& d, gc::Vec2 pos) const;  // a shipyard faces the sea
    void addLoad(const gc::World& w, const gc::Unit& ship, Vector3 at, float heading);
    void puff(Vector3 at, Vector3 vel, float life, float size, float grow, Color c, bool glow);
    float rnd() { return rng_.unit(); }
    float rnd(float a, float b) { return a + (b - a) * rng_.unit(); }

    const gc::Map* map_ = nullptr;
    Models models_;
    Materials materials_;
    std::vector<Chunk> chunks_;
    std::vector<Mesh> lines_;
    Picture picture_, little_;      // little_: for the second camera
    RenderTexture2D glance_{};
    std::array<Plane, 6> watched_{};
    bool watching_ = false, still_ = false;  // still_: the second camera is being drawn
    bool rich_ = false, able_ = !device::kPhone, made_ = false, developed_ = false;  // developed_: this picture goes through picture_
    int shadowSize_ = 0;
    std::vector<Lamp> lamps_;
    std::array<Vector4, 8> lampAt_{};        // the ones that count most in this picture
    std::array<Vector3, 8> lampGlow_{};
    int lampCount_ = 0;
    std::vector<Rut> ruts_;
    std::array<Shader, 6> terrainShader_{};  // kind of piece * 2, + 1 far from the camera
    Shader lineShader_{}, effectShader_{};
    std::array<Shader, 2> objectShader_{}, depthShader_{};  // for finished things, and for buildings under construction
    Material terrainMat_{}, lineMat_{}, objectMat_{};
    Material depthMat_{};
    Texture2D albedo_{}, normal_{}, fog_{}, fogView_{}, dot_{};
    RenderTexture2D shadow_{}, small_{};  // small_: the world when share < 1
    bool shrunk_ = false;
    Matrix lightVP_{};
    bool shadowOn_ = false;
    std::array<Plane, 6> planes_{};
    std::vector<float> fogNow_;
    std::vector<unsigned char> fogPixels_, fogViewPixels_;
    std::vector<Pose> before_, after_;
    struct CityBlock { gc::Vec2 pos; const Models::Shape* shape; float turn, size; bool landmark = false; };
    std::vector<std::vector<CityBlock>> cities_;
    static constexpr int kFine = 4;              // road mask squares per cell side
    std::vector<bool> roadMask_;                  // where roads really run, finer than the map cells
    bool onRoad(gc::Vec2 p) const { const int x = static_cast<int>(p.x * kFine), y = static_cast<int>(p.y * kFine); return x >= 0 && y >= 0 && x < map_->w * kFine && y < map_->h * kFine && roadMask_[static_cast<size_t>(y * map_->w * kFine + x)]; }
    std::vector<Batch> batches_;
    std::vector<Particle> particles_;
    std::vector<Wreck> wrecks_;
    std::vector<Tracer> tracers_;
    std::vector<Trail> trails_;
    std::vector<Wake> wakes_;
    std::vector<Disc> discs_;
    std::vector<Spark> sparks_;
    std::vector<Scorch> scorches_;
    std::map<gc::EntityId, Remembered> remembered_;
    RenderTexture2D preview_{};
    Shader previewShader_{};
    uint8_t iconTone_ = 0;
    std::array<RenderTexture2D, gc::kUnitTypes> unitIcons_{};
    std::array<RenderTexture2D, gc::kBuildingTypes> buildingIcons_{};
    gc::Rng rng_;
    Camera3D camera_{};
    float time_ = 0, distance_ = 40;
    std::array<float, gc::World::kMaxPlayers> work_{};  // running time of each player's pumps, slower when power is short
    gc::PlayerId me_ = 0;
    bool all_ = false;
};
