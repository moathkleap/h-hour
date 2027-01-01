#include "Landmarks.h"
#include "Render.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "Device.h"
#include "Gl.h"
#include "Shaders.h"
#include "Text.h"
#include "raymath.h"
#include "rlgl.h"

using namespace gc;

namespace {
constexpr float kRutLife = 70, kScorchLife = 160;  // seconds that tracks and burnt ground stay
constexpr size_t kScorches = 110;
constexpr int kChunk = 32;            // cells per terrain chunk
constexpr int kNoiseUnit = 14;        // raylib uses the units below 12, Materials 12 and 13, Picture 15
constexpr Vector3 kSun{-0.5145f, 0.7409f, -0.4322f};

float mix(float a, float b, float t) { return a + (b - a) * t; }
float mixAngle(float a, float b, float t) { return a + wrapAngle(b - a) * t; }
uint32_t scramble(uint32_t v) { v ^= v >> 16; v *= 0x45d9f3bu; v ^= v >> 16; v *= 0x45d9f3bu; return v ^ (v >> 16); }
float unitHash(uint32_t v) { return static_cast<float>(scramble(v) & 0xFFFF) / 65535.0f; }

constexpr float kUnitDetail = 46, kBuildingDetail = 62, kTownDetail = 34;  // farther away the coarse meshes are drawn
constexpr Vec2 kBlock{2.18f, 1.58f};  // city block with its streets, 3 by 2 plots of kPlot; see kLineFs
constexpr float kPlot = 0.60f;
constexpr float kShip = 2000;  // "cut" of ships: nothing is cut, and the shader shows salt and rust in place of dust

// x forward, y up, z right; the bottom row carries per-instance values for the shader.
Matrix basis(Vector3 pos, Vector3 f, Vector3 u, float s) {
    const Vector3 r = Vector3CrossProduct(f, u);
    return {f.x * s, u.x * s, r.x * s, pos.x, f.y * s, u.y * s, r.y * s, pos.y, f.z * s, u.z * s, r.z * s, pos.z, 0, 0, 0, 1};
}
}  // namespace

std::array<uint8_t, Renderer::kTones> Renderer::tones{0, 1, 2, 3, 4, 5, 6, 7};

Color Renderer::teamColor(PlayerId p) {
    constexpr Color all[kTones] = {{16, 138, 62, 255}, {214, 30, 28, 255}, {24, 88, 226, 255}, {60, 212, 226, 255}, {196, 58, 206, 255},  // far apart from each other and from sand
                                       {255, 214, 20, 255}, {240, 112, 20, 255}, {236, 236, 240, 255}};
    return p < kTones ? all[tones[p] % kTones] : Color{206, 204, 196, 255};
}

std::string Renderer::toneName(PlayerId p) {
    constexpr std::pair<const char*, const char*> all[kTones] = {{"أخضر", "green"}, {"أحمر", "red"}, {"أزرق", "blue"}, {"سماوي", "cyan"}, {"بنفسجي", "purple"}, {"أصفر", "yellow"}, {"برتقالي", "orange"}, {"أبيض", "white"}};
    const auto& n = all[p < kTones ? tones[p] % kTones : kTones - 1];
    return text::pick(n.first, n.second);
}

void Renderer::iconsFor(PlayerId p) {
    const uint8_t tone = p < kTones ? tones[p] : 0;
    if (tone == iconTone_) return;
    // makeIcons() kept only the pictures, and UnloadRenderTexture() frees nothing once the framebuffer is gone.
    for (RenderTexture2D& t : unitIcons_) { UnloadTexture(t.texture); t = {}; }
    for (RenderTexture2D& t : buildingIcons_) { UnloadTexture(t.texture); t = {}; }
    const std::array<uint8_t, kTones> kept = tones;
    tones[0] = iconTone_ = tone;  // they are drawn as those of the first player
    makeIcons([](float) {});
    tones = kept;
}

float CameraRig::pitch() const {
    const float far = std::clamp((distance - 30) / 260, 0.0f, 1.0f);
    return std::clamp(mix(0.86f, 1.36f, far) + tilt, lowest, 1.50f);
}

Camera3D CameraRig::camera() const {
    const float p = pitch();
    Camera3D c{};
    c.target = target;
    c.position = {target.x + distance * std::cos(p) * std::sin(yaw), target.y + distance * std::sin(p), target.z + distance * std::cos(p) * std::cos(yaw)};
    c.up = {0, 1, 0};
    c.fovy = 40;
    c.projection = CAMERA_PERSPECTIVE;
    return c;
}

Shader Renderer::makeShader(const char* vs, const char* fs, bool instanced, bool rich, const char* with) const {
    const std::string head = glslStart() + (rich ? "#define RICH\n" : "") + with + "#define SHADOW " + std::to_string(shadowSize_) + ".0\n";
    const std::string v = head + vs, f = head + kGlslCommon + fs;
    Shader s = LoadShaderFromMemory(v.c_str(), f.c_str());
    s.locs[SHADER_LOC_MAP_ROUGHNESS] = GetShaderLocation(s, "shadowMap");
    if (instanced) s.locs[SHADER_LOC_MATRIX_MODEL] = GetShaderLocationAttrib(s, "instanceTransform");
    const std::pair<const char*, int> units[] = {{"noiseMap", kNoiseUnit}, {"farMap", Picture::kFarUnit}};
    for (const auto& [name, unit] : units) if (const int at = GetShaderLocation(s, name); at >= 0) SetShaderValue(s, at, &unit, SHADER_UNIFORM_INT);
    return s;
}

namespace {
Color smokeTone(float grey, unsigned char alpha) { return {static_cast<unsigned char>(grey * 1.04f), static_cast<unsigned char>(grey), static_cast<unsigned char>(grey * 0.95f), alpha}; }

Image makePuffs() {
    constexpr int kTile = 128;
    auto* px = static_cast<Color*>(MemAlloc(kTile * kTile * 4 * sizeof(Color)));
    // Smoke is a heap of round lumps: each covers its spot and is brighter towards the top left.
    for (int tile = 0; tile < 4; ++tile) {
        Rng rng{0x51ED270Bull * static_cast<uint64_t>(tile + 3) | 1};
        struct Lump { float x, y, r, tone; };
        std::vector<Lump> lumps;
        for (int i = 0; i < 46; ++i) {
            const float a = rng.unit() * 6.2832f, d = std::sqrt(rng.unit()) * 0.31f, r = (0.09f + 0.12f * rng.unit()) * (1.25f - d * 1.6f);
            lumps.push_back({0.5f + std::cos(a) * d, 0.5f + std::sin(a) * d, r, 0.85f + 0.15f * rng.unit()});
        }
        for (int y = 0; y < kTile; ++y)
            for (int x = 0; x < kTile; ++x) {
                const float u = (static_cast<float>(x) + 0.5f) / kTile, v = (static_cast<float>(y) + 0.5f) / kTile;
                float alpha = 0, light = 0.8f;
                if (tile == 0) { alpha = std::clamp(1 - std::hypot(u - 0.5f, v - 0.5f) * 2, 0.0f, 1.0f); alpha *= alpha; light = 1; }
                else
                    for (const Lump& l : lumps) {
                        const float dx = (u - l.x) / l.r, dy = (v - l.y) / l.r, d2 = dx * dx + dy * dy;
                        if (d2 >= 1) continue;
                        const float cover = (1 - d2) * (1 - d2) * 0.75f, shade = std::clamp(0.68f - 0.24f * dx - 0.42f * dy, 0.18f, 1.0f) * l.tone;
                        light += (shade - light) * std::min(1.0f, cover * 1.7f);
                        alpha += (1 - alpha) * cover;
                    }
                const unsigned char g = static_cast<unsigned char>(255 * light);
                px[(y + (tile / 2) * kTile) * kTile * 2 + x + (tile % 2) * kTile] = {g, g, g, static_cast<unsigned char>(255 * alpha)};
            }
    }
    return {px, kTile * 2, kTile * 2, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
}
}  // namespace

std::string Renderer::change(const std::function<void(float)>& told) {
    if (made_ && wanted == rich_) return "";
    rich_ = wanted;
    if (rich_ && (!able_ || !picture_.open())) { able_ = false; wanted = rich_ = false; }
    if (!rich_) { picture_.close(); lamps_.clear(); }
    little_.close();  // opened again when it is needed
    const int size = rich_ ? 3072 : 1024;
    if (size != shadowSize_) {
        if (shadow_.id) rlUnloadFramebuffer(shadow_.id);  // and the depth with it
        shadow_ = {};
        shadow_.id = rlLoadFramebuffer();
        shadow_.texture.width = shadow_.texture.height = shadowSize_ = size;
        if (shadow_.id) {
            rlEnableFramebuffer(shadow_.id);
            shadow_.depth.id = rlLoadTextureDepth(size, size, false);
            shadow_.depth.width = shadow_.depth.height = size;
            shadow_.depth.format = 19;
            shadow_.depth.mipmaps = 1;
            rlFramebufferAttach(shadow_.id, shadow_.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
            if (!rlFramebufferComplete(shadow_.id)) shadow_.id = 0;
            rlDisableFramebuffer();
        }
    }
    for (Shader* s : programs(true)) { if (s->id && s->id != rlGetShaderIdDefault()) UnloadShader(*s); *s = {}; }
    const char* kinds[] = {"#define LAND\n", "#define LAND\n#define WATER\n", "#define WATER\n"};
    for (size_t i = 0; i < terrainShader_.size(); ++i) terrainShader_[i] = makeShader(kTerrainVs, kTerrainFs, false, rich_, (std::string(kinds[i / 2]) + (i % 2 ? "" : "#define CLOSE\n")).c_str());
    lineShader_ = makeShader(kLineVs, kLineFs, false, rich_);
    for (size_t i = 0; i < 2; ++i) {
        objectShader_[i] = makeShader(kObjectVs, kObjectFs, true, rich_, i ? "#define UNFINISHED\n" : "");
        depthShader_[i] = makeShader(kObjectVs, kDepthFs, true, rich_, i ? "#define DEPTH\n#define UNFINISHED\n" : "#define DEPTH\n");
    }
    if (rich_) effectShader_ = makeShader(kEffectVs, kEffectFs, false, true);
    told(0.1f);
    for (const Shader* s : programs(true))
        if ((s != &effectShader_ || rich_) && (!IsShaderValid(*s) || s->id == rlGetShaderIdDefault())) return "this graphics card could not compile the shaders (OpenGL 3.3 is needed, or OpenGL ES 3.0 on a phone)";
    if (!materials_.create(rich_ ? 512 : 256, [&](float f) { told(0.1f + 0.9f * f); })) return "this graphics card has no texture arrays (OpenGL 3.3 is needed)";
    for (const Shader& s : objectShader_) materials_.attach(s);
    for (const Shader& s : terrainShader_) materials_.attach(s);

    if (!made_) for (Material* m : {&terrainMat_, &lineMat_, &objectMat_, &depthMat_}) *m = LoadMaterialDefault();
    for (const auto& [m, s] : {std::pair<Material*, Shader>{&terrainMat_, terrainShader_[0]}, {&lineMat_, lineShader_}, {&objectMat_, objectShader_[0]}}) {
        m->shader = s;
        m->maps[2].texture = fog_;
        m->maps[3].texture = shadow_.depth;
    }
    terrainMat_.maps[0].texture = albedo_;
    terrainMat_.maps[1].texture = normal_;
    made_ = true;
    return "";
}

std::string Renderer::load(const World& world, const std::string& dir, bool rich, const std::function<void(float)>& told) {
    map_ = &world.map();
    const auto part = [&](float from, float to) { return [&told, from, to](float f) { told(from + (to - from) * f); }; };
    double since = GetTime();
    std::string took;
    const auto mark = [&](const char* what) { const double now = GetTime(); took += std::string(" ") + what + " " + text::fixed(static_cast<float>(now - since)); since = now; };
    models_.build(world.data(), dir, part(0, 0.5f));
    mark("models");
    const Image ground = LoadImage((dir + "/map/albedo.png").c_str());
    albedo_ = LoadTextureFromImage(ground);
    told(0.53f);
    normal_ = LoadTexture((dir + "/map/normal.png").c_str());
    if (!albedo_.id || !normal_.id) return "cannot read data/map/albedo.png or normal.png";
    for (Texture2D* t : {&albedo_, &normal_}) {
        GenTextureMipmaps(t);
        SetTextureFilter(*t, TEXTURE_FILTER_TRILINEAR);  // the anisotropic setting alone leaves nearest sampling on
        SetTextureFilter(*t, TEXTURE_FILTER_ANISOTROPIC_8X);
        SetTextureWrap(*t, TEXTURE_WRAP_CLAMP);
    }
    const int vw = world.visionW(), vh = world.visionH();
    const size_t n = static_cast<size_t>(vw * vh);
    fogNow_.assign(n, 0);
    fogPixels_.assign(n, 0);
    fogViewPixels_.assign(n * 2, 0);
    fog_ = LoadTextureFromImage({fogPixels_.data(), vw, vh, 1, PIXELFORMAT_UNCOMPRESSED_GRAYSCALE});
    fogView_ = LoadTextureFromImage({fogViewPixels_.data(), vw, vh, 1, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA});
    for (Texture2D* t : {&fog_, &fogView_}) { SetTextureFilter(*t, TEXTURE_FILTER_BILINEAR); SetTextureWrap(*t, TEXTURE_WRAP_CLAMP); }
    {   // Particles: a soft light and three billows of smoke, the billows shaded as if lit from above.
        const Image puffs = makePuffs();
        dot_ = LoadTextureFromImage(puffs);
        UnloadImage(puffs);
        GenTextureMipmaps(&dot_);
        SetTextureFilter(dot_, TEXTURE_FILTER_TRILINEAR);
    }

    {   // chance values for everything uneven: sand, rust, dust, clouds
        Rng rng{0x2545F4914F6CDD1Dull};
        std::vector<unsigned char> chance(256 * 256), px(chance.size() * 4);
        for (unsigned char& c : chance) c = static_cast<unsigned char>(rng.next() >> 20);
        for (size_t i = 0; i < chance.size(); ++i) {  // each point also holds its three neighbours, so that one look is enough
            const size_t x = i % 256, y = i / 256, x1 = (x + 1) % 256, y1 = (y + 1) % 256 * 256;
            px[i * 4] = chance[i]; px[i * 4 + 1] = chance[y * 256 + x1]; px[i * 4 + 2] = chance[y1 + x]; px[i * 4 + 3] = chance[y1 + x1];
        }
        const Texture2D noise = LoadTextureFromImage({px.data(), 256, 256, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8});
        SetTextureWrap(noise, TEXTURE_WRAP_REPEAT);
        rlActiveTextureSlot(kNoiseUnit);
        rlEnableTexture(noise.id);
        rlActiveTextureSlot(0);
    }

    told(0.58f);
    mark("map");
    wanted = rich;
    if (const std::string err = change(part(0.58f, 0.82f)); !err.empty()) return err;
    mark("surfaces");
    buildTerrain(ground, part(0.82f, 0.92f));
    UnloadImage(ground);
    mark("ground");
    if (const std::string err = buildLines(dir + "/map/lines.bin"); !err.empty()) return err;
    buildCities();
    told(0.94f);
    mark("cities");
    makeIcons(part(0.94f, 1));
    mark("icons");
    if (getenv("GC_LOADING") || device::kPhone) std::printf("loading, seconds:%s\n", took.c_str());
    reset(world);
    return "";
}

void Renderer::reset(const World& world) {
    ceremony = 0;
    map_ = &world.map();
    std::fill(fogNow_.begin(), fogNow_.end(), 0.0f);
    before_.clear(); after_.clear();
    exhibits.clear(); particles_.clear(); wrecks_.clear(); tracers_.clear(); sparks_.clear(); scorches_.clear(); wakes_.clear(); trails_.clear(); lamps_.clear(); ruts_.clear(); remembered_.clear();
}

// ---------------------------------------------------------------- static geometry

void Renderer::buildTerrain(const Image& ground, const std::function<void(float)>& told) {
    const Map& m = *map_;
    // How blue the ground is under a piece, at least and at most, by the same measure as in the shader.
    const auto kindOf = [&](int cx, int cy, int w, int h) -> size_t {
        const auto at = [](int cell, int cells, int points, int more) { return std::clamp(cell * points / cells + more, 0, points - 1); };
        int low = 255, high = -255;
        for (int y = at(cy, m.h, ground.height, -3); y <= at(cy + h, m.h, ground.height, 3); ++y)
            for (int x = at(cx, m.w, ground.width, -3); x <= at(cx + w, m.w, ground.width, 3); ++x) {
                const Color c = GetImageColor(ground, x, y);
                low = std::min(low, c.b - c.r);
                high = std::max(high, c.b - c.r);
            }
        return high <= -4 ? 0 : low >= 13 ? 2 : 1;
    };
    const int V = m.verts, stride = m.w * V + 1;
    for (int cy = 0; cy < m.h; cy += kChunk) {
        told(static_cast<float>(cy) / static_cast<float>(m.h));
        for (int cx = 0; cx < m.w; cx += kChunk) {
            Chunk c;
            const int w = std::min(kChunk, m.w - cx), h = std::min(kChunk, m.h - cy);
            float low = 1e9f, high = 0;
            for (int l = 0; l < 3; ++l) {
                const int step = 1 << l, nx = w * V / step, ny = h * V / step;
                // One extra ring of vertices hangs down as a skirt and hides gaps between detail levels.
                const int sx = nx + 3, sy = ny + 3;
                Mesh mesh{};
                mesh.vertexCount = sx * sy;
                mesh.triangleCount = (sx - 1) * (sy - 1) * 2;
                mesh.vertices = static_cast<float*>(MemAlloc(static_cast<unsigned>(mesh.vertexCount * 12)));
                mesh.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned>(mesh.triangleCount * 6)));
                float* v = mesh.vertices;
                for (int j = 0; j < sy; ++j)
                    for (int i = 0; i < sx; ++i) {
                        const int gx = cx * V + std::clamp(i - 1, 0, nx) * step, gy = cy * V + std::clamp(j - 1, 0, ny) * step;
                        const float y = std::max(0.0f, static_cast<float>(m.metres[static_cast<size_t>(gy * stride + gx)]) * m.exaggeration / m.cellMetres);
                        const bool skirt = i == 0 || j == 0 || i == sx - 1 || j == sy - 1;
                        *v++ = static_cast<float>(gx) / static_cast<float>(V);
                        *v++ = skirt ? y - 0.5f : y;
                        *v++ = static_cast<float>(gy) / static_cast<float>(V);
                        low = std::min(low, y);
                        high = std::max(high, y);
                    }
                unsigned short* t = mesh.indices;
                for (int j = 0; j + 1 < sy; ++j)
                    for (int i = 0; i + 1 < sx; ++i) {
                        const auto at = [&](int a, int b) { return static_cast<unsigned short>(b * sx + a); };
                        for (unsigned short k : {at(i, j), at(i, j + 1), at(i + 1, j), at(i + 1, j), at(i, j + 1), at(i + 1, j + 1)}) *t++ = k;
                    }
                onCard(mesh);
                c.lod[static_cast<size_t>(l)] = mesh;
            }
            c.centre = {static_cast<float>(cx) + static_cast<float>(w) / 2, (low + high) / 2, static_cast<float>(cy) + static_cast<float>(h) / 2};
            c.radius = std::sqrt(static_cast<float>(w * w + h * h)) / 2 + (high - low) / 2;
            c.kind = kindOf(cx, cy, w, h);
            chunks_.push_back(c);
        }
    }
}

std::string Renderer::buildLines(const std::string& file) {
    bool ok = false;
    const std::string raw = readFile(file, ok);
    if (!ok || raw.size() < 8 || raw.compare(0, 4, "GCLN") != 0) return "cannot read data/map/lines.bin";
    size_t at = 4;
    const auto u32 = [&]() { uint32_t v = 0; if (at + 4 <= raw.size()) std::memcpy(&v, raw.data() + at, 4); at += 4; return v; };
    const auto f32 = [&]() { float v = 0; if (at + 4 <= raw.size()) std::memcpy(&v, raw.data() + at, 4); at += 4; return v; };

    roadMask_.assign(static_cast<size_t>(map_->w * map_->h * kFine * kFine), false);
    std::vector<float> pos, side, uv;
    std::vector<unsigned short> index;
    const auto upload = [&] {
        if (index.empty()) return;
        Mesh m{};
        m.vertexCount = static_cast<int>(pos.size() / 3);
        m.triangleCount = static_cast<int>(index.size() / 3);
        const auto copy = [](const auto& v) { const unsigned n = static_cast<unsigned>(v.size() * sizeof(v[0])); void* p = MemAlloc(n); std::memcpy(p, v.data(), n); return p; };
        m.vertices = static_cast<float*>(copy(pos));
        m.normals = static_cast<float*>(copy(side));
        m.texcoords = static_cast<float*>(copy(uv));
        m.indices = static_cast<unsigned short*>(copy(index));
        onCard(m);
        lines_.push_back(m);
        pos.clear(); side.clear(); uv.clear(); index.clear();
    };
    const uint32_t count = u32();
    for (uint32_t l = 0; l < count && at < raw.size(); ++l) {
        const uint32_t kind = u32(), n = u32();
        if (n > (raw.size() - at) / 8) return "data/map/lines.bin is damaged";
        std::vector<Vec2> pts;
        for (uint32_t i = 0; i < n; ++i) {
            const float x = f32(), y = f32();
            const Vec2 p{x, y};
            if (!pts.empty()) {  // follow the ground closely between distant points
                const Vec2 a = pts.back();
                const int parts = static_cast<int>(distance(a, p) / 0.45f);
                for (int k = 1; k <= parts; ++k) pts.push_back(a + (p - a) * (static_cast<float>(k) / static_cast<float>(parts + 1)));
                if (distance(pts.back(), p) < 1e-4f) continue;
            }
            pts.push_back(p);
        }
        if (pts.size() < 2) continue;
        float along = 0;
        for (size_t i = 0; i < pts.size(); ++i) {
            if (pos.size() / 3 > 65000) {  // 16-bit indices: continue the line in the next mesh
                upload();
                if (i) --i;
            }
            const Vec2 a = pts[i ? i - 1 : 0], b = pts[std::min(i + 1, pts.size() - 1)];
            const Vec2 d = (b - a) * (1 / std::max(1e-5f, distance(a, b)));
            if (i) along += distance(pts[i - 1], pts[i]);
            if (kind && i)
                for (int k = 0; k < 4; ++k) {
                    const Vec2 q = pts[i - 1] + (pts[i] - pts[i - 1]) * (static_cast<float>(k) / 4);
                    const int fx = static_cast<int>(q.x * kFine), fy = static_cast<int>(q.y * kFine);
                    if (map_->inside(q)) roadMask_[static_cast<size_t>(fy * map_->w * kFine + fx)] = true;
                }
            const float y = ground(pts[i]) + 0.012f;
            const unsigned short base = static_cast<unsigned short>(pos.size() / 3);
            for (float s : {-1.0f, 1.0f}) {
                pos.insert(pos.end(), {pts[i].x, y, pts[i].y});
                side.insert(side.end(), {-d.y * s, s, d.x * s});
                uv.insert(uv.end(), {along, static_cast<float>(kind)});
            }
            bool coast = false;  // the sea shows where the country ends there; no line is needed
            if (!kind)
                for (int a = -1; a <= 1; ++a) for (int b2 = -1; b2 <= 1; ++b2) {
                    const Vec2 q = pts[i] + Vec2{static_cast<float>(a), static_cast<float>(b2)};
                    coast = coast || (map_->inside(q) && map_->terrain(map_->index(q)) == Terrain::Sea);
                }
            if (!coast && i + 1 < pts.size() && pos.size() / 3 <= 65000)
                for (int k : {0, 2, 1, 1, 2, 3}) index.push_back(static_cast<unsigned short>(base + k));
        }
    }
    upload();
    return "";
}

void Renderer::buildCities() {
    cities_.clear();
    const auto pickKind = [&](TownPlan::Kind kind, float r) -> const Models::Shape* {
        std::vector<size_t> fit;
        for (size_t i = 0; i < townPlans().size(); ++i) if (townPlans()[i].kind == kind) fit.push_back(i);
        return &models_.town[fit[std::min(fit.size() - 1, static_cast<size_t>(r * static_cast<float>(fit.size())))]];
    };
    for (size_t s = 0; s < map_->sites.size(); ++s) {
        const Site& site = map_->sites[s];
        const float R = site.radius();
        const auto firm = [&](Vec2 p) {
            if (!map_->inside(p)) return false;
            const Terrain t = map_->terrain(map_->index(p));
            return t != Terrain::Sea && t != Terrain::Mountain && t != Terrain::Outside;
        };
        // Ground: streets and plots, fading into the desert.
        const int side = static_cast<int>(R * 1.1f * 4);
        Mesh g{};
        g.vertexCount = (2 * side + 1) * (2 * side + 1);
        g.triangleCount = 8 * side * side;
        const auto room = [](int n, size_t bytes) { return MemAlloc(static_cast<unsigned>(static_cast<size_t>(n) * bytes)); };
        g.vertices = static_cast<float*>(room(g.vertexCount, 12));
        g.normals = static_cast<float*>(room(g.vertexCount, 12));
        g.texcoords = static_cast<float*>(room(g.vertexCount, 8));
        g.indices = static_cast<unsigned short*>(room(g.triangleCount, 6));
        int v = 0, t = 0;
        for (int j = -side; j <= side; ++j)
            for (int i = -side; i <= side; ++i, ++v) {
                const Vec2 off{static_cast<float>(i) / 4, static_cast<float>(j) / 4}, p = site.pos + off;
                const float vertex[3] = {p.x, ground(p) + 0.012f, p.y}, local[3] = {off.x, 0, off.y};
                std::memcpy(g.vertices + v * 3, vertex, 12);
                std::memcpy(g.normals + v * 3, local, 12);
                bool dry = firm(p);
                for (Vec2 d : {Vec2{0.35f, 0}, Vec2{-0.35f, 0}, Vec2{0, 0.35f}, Vec2{0, -0.35f}}) dry = dry && firm(p + d);
                g.texcoords[v * 2] = dry ? std::clamp(1.12f - length(off) / R, 0.0f, 1.0f) : 0;
                g.texcoords[v * 2 + 1] = 3;
                if (i < side && j < side)
                    for (int k : {0, 2 * side + 1, 1, 1, 2 * side + 1, 2 * side + 2}) g.indices[t++] = static_cast<unsigned short>(v + k);
            }
        onCard(g);
        lines_.insert(lines_.begin(), g);  // under the roads

        std::vector<CityBlock> blocks;
        const auto put = [&](Vec2 off, const Models::Shape* shape, float turn, float size, float clear) {
            const Vec2 p = site.pos + off;
            if (!firm(p)) return;
            for (int a = -1; a <= 1; ++a) for (int b = -1; b <= 1; ++b) if (onRoad(p + Vec2{static_cast<float>(a), static_cast<float>(b)} * clear)) return;
            blocks.push_back({p, shape, turn, size});
        };
        const int nx = static_cast<int>(R / kBlock.x) + 1, ny = static_cast<int>(R / kBlock.y) + 1;
        for (int by = -ny; by <= ny; ++by)
            for (int bx = -nx; bx <= nx; ++bx) {
                const uint32_t block = static_cast<uint32_t>(s * 7919 + static_cast<size_t>((by + 40) * 97 + bx + 40) * 61);
                const Vec2 centre{static_cast<float>(bx) * kBlock.x, static_cast<float>(by) * kBlock.y};
                const int mosque = unitHash(block) < 0.30f ? static_cast<int>(unitHash(block + 1) * 5.99f) : -1;
                for (int i = 0; i < 6; ++i) {
                    const uint32_t seed = block + 7 + static_cast<uint32_t>(i) * 5;
                    const bool south = i >= 3;
                    const Vec2 off = centre + Vec2{static_cast<float>(i % 3 - 1) * kPlot, south ? kPlot / 2 : -kPlot / 2};
                    const float r = length(off), pick = unitHash(seed), kind = unitHash(seed + 1), core = 1 - r / R;
                    if (r < 0.5f || r > R * (0.76f + 0.26f * unitHash(seed + 2))) continue;
                    TownPlan::Kind k = TownPlan::Villa;
                    if (i == mosque) k = TownPlan::Mosque;
                    else if (site.tier == 1 && !site.isProtected && core > 0.62f) k = pick < 0.34f ? TownPlan::Tower : pick < 0.80f ? TownPlan::Office : TownPlan::Flats;
                    else if (site.tier <= 2 && core > 0.45f) k = pick < 0.22f && !site.isProtected ? TownPlan::Office : pick < 0.78f ? TownPlan::Flats : TownPlan::Shop;
                    else if (core > 0.28f) k = pick < 0.34f ? TownPlan::Flats : pick < 0.52f ? TownPlan::Shop : pick < 0.88f ? TownPlan::Villa : TownPlan::OldHouse;
                    else k = pick < 0.56f ? TownPlan::Villa : pick < 0.78f ? TownPlan::OldHouse : pick < 0.90f ? TownPlan::Warehouse : TownPlan::Shop;
                    if (k == TownPlan::Villa && unitHash(seed + 3) < 0.10f) {  // a palm garden instead
                        for (int g2 = 0; g2 < 4; ++g2) put(off + Vec2{unitHash(seed + 20 + static_cast<uint32_t>(g2)) - 0.5f, unitHash(seed + 30 + static_cast<uint32_t>(g2)) - 0.5f} * 0.4f, &models_.palm, kind * 6 + static_cast<float>(g2), 0.8f + 0.3f * kind, 0.1f);
                        continue;
                    }
                    put(off, pickKind(k, kind), south ? 0 : kPi, 1, 0.27f);
                }
                for (int i = 0; i < 4; ++i) {  // palms at the street corners
                    const uint32_t seed = block + 50 + static_cast<uint32_t>(i);
                    const Vec2 off = centre + Vec2{(i % 2 ? 0.94f : -0.94f), (i / 2 ? 0.64f : -0.64f)};
                    if (unitHash(seed) < 0.55f && length(off) < R * 0.9f) put(off, &models_.palm, unitHash(seed + 9) * 6, 0.62f + 0.2f * unitHash(seed + 5), 0.08f);
                }
            }
        const float landmarkScales[] = {1.35f, 1.25f, 1.10f, 1.10f, 1.15f};
        for (size_t landmark = 0; landmark < presentation::landmarks.size(); ++landmark) {
            if (site.id != presentation::landmarks[landmark]) continue;
            const auto plan = std::find_if(townPlans().begin(), townPlans().end(), [](const TownPlan& p) { return p.kind == TownPlan::Landmark; });
            size_t first = static_cast<size_t>(std::distance(townPlans().begin(), plan));
            const size_t model = first + landmark;
            if (model >= models_.town.size()) continue;
            // Keep the flag and roads clear. Never despawn a landmark to make room for traffic.
            const Vec2 anchor = presentation::anchor(site, firm, [&](Vec2 p) { return onRoad(p); });
            std::erase_if(blocks, [&](const CityBlock& b) { return distance(b.pos, anchor) < 1.15f; });
            blocks.push_back({anchor, &models_.town[model], 0, landmarkScales[landmark], true});
        }
        // Reserve three separated lots from the same street grid as ordinary buildings.
        // Replacing an occupied plot would create overlaps, so clear its neighbours too.
        size_t feature = townPlans().size() - std::size(skyline::features);
        for (const auto& f : skyline::features) {
            const auto* shape = &models_.town[feature++];
            if (site.id != f.city) continue;
            const Vec2 preferred = site.pos + Vec2{f.x, f.z};
            float best = 1e9f;
            Vec2 lot{};
            for (const CityBlock& a : blocks) {
                if (a.landmark || distance(a.pos, site.pos) < 1.06f || distance(a.pos, site.pos) > R - 0.53f) continue;
                const float score = distance(a.pos, preferred);
                if (score >= best || std::any_of(blocks.begin(), blocks.end(), [&](const CityBlock& o) {
                    return o.landmark && distance(a.pos, o.pos) < 1.46f;
                })) continue;
                lot = a.pos;
                best = score;
            }
            if (best > 1e8f) continue;
            std::erase_if(blocks, [&](const CityBlock& a) { return !a.landmark && distance(a.pos, lot) < 0.93f; });
            blocks.push_back({lot,shape,0,1,true});
        }
        cities_.push_back(blocks);
    }
}

void Renderer::makeIcons(const std::function<void(float)>& told) {
    // Finished pictures, so drawn with the program that writes finished colours.
    const Shader plain = makeShader(kObjectVs, kObjectFs, true, false, "#define PREVIEW\n");
    const float noClip = -1000.f;
    SetShaderValue(plain,GetShaderLocation(plain,"previewFloor"),&noClip,SHADER_UNIFORM_FLOAT);
    materials_.attach(plain);
    const std::array<Shader, 2> usual = objectShader_;
    objectShader_ = {plain, plain};
    const auto shoot = [&](const Models::Pair& p, float size, float lift, bool ship = false) {
        RenderTexture2D rt = LoadRenderTexture(512, 384);
        Camera3D cam{ship ? Vector3{size * 0.62f, size * 0.72f, size * 1.7f} : Vector3{size * 1.05f, size * 0.95f, size * 1.35f}, {0, lift, 0}, {0, 1, 0}, 32, CAMERA_PERSPECTIVE};
        rlSetClipPlanes(0.05, 100);
        BeginTextureMode(rt);
        ClearBackground(BLANK);
        BeginMode3D(cam);
        setUniforms(plain, cam.position, size, false, false);
        batches_.clear();
        const Vector3 f = Vector3Normalize({1, 0, 0.35f});
        add(p.body, 0, basis({0, 0, 0}, f, {0, 1, 0}, 1), {0, ship ? 2000.0f : 1000.0f});
        if (p.hasHead) add(p.head, 0, basis({f.x * p.headX, p.headY, f.z * p.headX}, f, {0, 1, 0}, 1), {0, ship ? 2000.0f : 1000.0f});
        flush();
        EndMode3D();
        EndTextureMode();
        rlUnloadFramebuffer(rt.id);      // the picture stays, the depth is not needed again
        rt.id = 0;
        GenTextureMipmaps(&rt.texture);  // smooth edges when the small icon is drawn
        SetTextureFilter(rt.texture, TEXTURE_FILTER_TRILINEAR);
        return rt;
    };
    const std::array<float, kUnitTypes> unitSize{0.78f, 0.70f, 1.05f, 1.2f, 1.5f, 1.65f, 1.4f, 1.15f, 1.35f, 1.3f, 1.45f, 0.72f, 1.26f, 1.52f, 1.2f, 1.24f, 1.62f, 0.75f, 1.5f, 1.65f, 1.4f, 1.1f, 1.4f, 0.82f, 1.8f, 1.55f, 1.48f, 1.55f, 0.94f, 0.88f};
    for (size_t i = 0; i < unitIcons_.size(); ++i) unitIcons_[i] = shoot(i == static_cast<size_t>(UnitType::Mbt) ? models_.unit(UnitType::Mbt, 2) : models_.units[i], unitSize[i], i < 2 ? 0.17f : i == static_cast<size_t>(UnitType::AntiAir) ? 0.33f : GameData::ship(static_cast<UnitType>(i)) ? unitSize[i] * 0.05f : i == static_cast<size_t>(UnitType::Extractor) ? 0.36f : 0.24f, GameData::ship(static_cast<UnitType>(i)));
    told(0.5f);
    const std::array<float, kBuildingTypes> buildingSize{5.0f, 2.7f, 3.4f, 4.5f, 3.7f, 3.0f, 3.6f, 3.5f, 2.5f, 2.5f, 4.7f, 6.3f, 2.4f, 4.9f};
    for (size_t i = 0; i < buildingIcons_.size(); ++i) buildingIcons_[i] = shoot(models_.buildings[i], buildingSize[i], models_.buildings[i].height * 0.36f);
    batches_.clear();
    objectShader_ = usual;
    if (previewShader_.id) UnloadShader(previewShader_);
    previewShader_ = plain;
}

// Draw the selected production model using the same mesh and material as the field.
void Renderer::turntable(UnitType type, int level, PlayerId owner, float angle, bool large) {
    const auto& p = models_.unit(type, level);
    const bool ship = GameData::ship(type);
    const bool squad = type == UnitType::Rifle || type == UnitType::AntiTank || type == UnitType::Scout || type == UnitType::Sentinel;
    const bool tank = type == UnitType::Mbt;
    const float size = squad ? .70f : ship ? 1.75f : tank ? 1.23f : type == UnitType::Recon ? 1.02f : 1.38f;
    Camera3D cam{{size * 1.6f, size * .92f, size}, {0, ship ? .10f : tank ? .32f : .24f, 0}, {0,1,0}, 34, CAMERA_PERSPECTIVE};
    if (tank) {
        // The muzzle extends beyond the hull. Centre on the rotating envelope.
        const Vector3 shift{.20f * std::cos(angle), 0, .20f * std::sin(angle)};
        cam.target = Vector3Add(cam.target, shift);
        cam.position = Vector3Add(cam.position, shift);
    }
    drawPreview(cam,size,large,[&] {
        addPair(p, owner, {0,0,0}, angle, angle, false, {0, ship ? 2000.f : 1000.f, 0, 0});
    });
}

void Renderer::buildingPreview(BuildingType t, int level, PlayerId owner, float angle) {
    constexpr float distance[] = {4.55f,2.34f,2.91f,4.08f,3.44f,2.58f,3.28f,3.13f,2.22f,2.21f,4.14f,5.53f,2.42f,4.48f};
    static_assert(std::size(distance)==kBuildingTypes);
    const float size=distance[static_cast<size_t>(t)];
    if (t==BuildingType::AirBase) angle+=PI;
    Camera3D cam{{size*1.05f,size*1.24f,size*1.27f},{0,size*.154f,0},{0,1,0},34,CAMERA_PERSPECTIVE};
    drawPreview(cam,size,true,[&] {
        addBuilding(t,level,owner,{0,0,0},angle,angle+.78f,{0,1000,0,time_},1e9f);
    },true);
}

void Renderer::drawPreview(Camera3D cam, float size, bool large, const std::function<void()>& draw, bool groundClip) {
    const int width = large ? 768 : 384;
    if (preview_.id && preview_.texture.width != width) {
        UnloadRenderTexture(preview_);
        preview_ = {};
    }
    if (!preview_.id) {
        preview_ = LoadRenderTexture(width, width * 5 / 8);
        if (preview_.texture.id) SetTextureFilter(preview_.texture, TEXTURE_FILTER_BILINEAR);
    }
    if (!IsRenderTextureValid(preview_)) return;
    const auto saved = objectShader_;
    objectShader_ = {previewShader_, previewShader_};
    materials_.attach(previewShader_);
    rlSetClipPlanes(.05, 100);
    BeginTextureMode(preview_);
    ClearBackground(BLANK);
    BeginMode3D(cam);
    setUniforms(previewShader_, cam.position, size, false, false);
    const float floor = groundClip ? -.025f : -1000.f;
    SetShaderValue(previewShader_,GetShaderLocation(previewShader_,"previewFloor"),&floor,SHADER_UNIFORM_FLOAT);
    batches_.clear();
    draw();
    flush();
    batches_.clear();
    EndMode3D();
    EndTextureMode();
    objectShader_ = saved;
}

// ---------------------------------------------------------------- per frame

std::vector<Shader*> Renderer::programs(bool depth) {
    std::vector<Shader*> all{&lineShader_, &objectShader_[0], &objectShader_[1], &effectShader_};
    for (Shader& s : terrainShader_) all.push_back(&s);
    if (depth) for (Shader& s : depthShader_) all.push_back(&s);
    return all;
}

void Renderer::setUniforms(const Shader& s, Vector3 eye, float dist, bool shadowsOn, bool fogOn) const {
    const float misc[4] = {time_, dist, shadowsOn ? 1.0f : 0.0f, fogOn ? 1.0f : 0.0f};
    const float size[2] = {static_cast<float>(map_->w), static_cast<float>(map_->h)};
    SetShaderValue(s, GetShaderLocation(s, "viewPos"), &eye, SHADER_UNIFORM_VEC3);
    SetShaderValue(s, GetShaderLocation(s, "mapSize"), size, SHADER_UNIFORM_VEC2);
    SetShaderValue(s, GetShaderLocation(s, "misc"), misc, SHADER_UNIFORM_VEC4);
    if (shadowsOn) SetShaderValueMatrix(s, GetShaderLocation(s, "lightVP"), lightVP_);
}

void Renderer::setLamps(const Shader& s) const {
    SetShaderValue(s, GetShaderLocation(s, "lamps"), &lampCount_, SHADER_UNIFORM_INT);
    if (!lampCount_) return;
    SetShaderValueV(s, GetShaderLocation(s, "lamp"), lampAt_.data(), SHADER_UNIFORM_VEC4, lampCount_);
    SetShaderValueV(s, GetShaderLocation(s, "lampGlow"), lampGlow_.data(), SHADER_UNIFORM_VEC3, lampCount_);
}

void Renderer::setFrustum(const Matrix& m) {
    const float r[4][4] = {{m.m0, m.m4, m.m8, m.m12}, {m.m1, m.m5, m.m9, m.m13}, {m.m2, m.m6, m.m10, m.m14}, {m.m3, m.m7, m.m11, m.m15}};
    for (int i = 0; i < 6; ++i) {
        const float s = i % 2 ? -1.0f : 1.0f;
        const float* a = r[i / 2];
        Vector3 n{r[3][0] + s * a[0], r[3][1] + s * a[1], r[3][2] + s * a[2]};
        const float len = Vector3Length(n);
        planes_[static_cast<size_t>(i)] = {Vector3Scale(n, 1 / len), (r[3][3] + s * a[3]) / len};
    }
}

bool Renderer::inView(Vector3 c, float r) const {
    return std::all_of(planes_.begin(), planes_.end(), [&](const Plane& p) { return Vector3DotProduct(p.n, c) + p.d > -r; });
}

void Renderer::add(const Models::Shape& shape, PlayerId owner, Matrix m, Extra e, float fineRange) {
    m.m3 = e.damage;
    m.m7 = e.cut;
    m.m11 = e.ghost;
    m.m15 = e.phase;
    const bool coarse = Vector3Distance(camera_.position, {m.m12, m.m13, m.m14}) > fineRange;
    const bool unfinished = e.cut < 500;
    for (Batch& b : batches_)
        if (b.shape == &shape && b.coarse == coarse && b.unfinished == unfinished && b.owner == owner) { b.at.push_back(m); return; }
    batches_.push_back({&shape, coarse, unfinished, owner, {m}});
}

// The map, fog memory, placement ghost, gallery and scripted views use the same level.
void Renderer::addBuilding(BuildingType t, int level, PlayerId owner, Vector3 at, float yaw, float turn,
                           Extra e, float detail, float reveal) {
    const auto index=static_cast<size_t>(t);
    const bool replace=level>1 && replacesBody(t);
    if (!replace) addPair(models_.buildings[index],owner,at,yaw,turn,false,e,detail);
    if (level<=1 || (!replace && e.cut<500)) return;
    e.cut=std::min(e.cut,reveal);
    add(models_.extensions[index][level],owner,basis(at,{std::cos(yaw),0,std::sin(yaw)},{0,1,0},1),e,detail);
}

void Renderer::addPair(const Models::Pair& p, PlayerId owner, Vector3 pos, float heading, float head, bool tilt, Extra e, float fineRange, float pitch, float roll) {
    Vector3 up{0, 1, 0};
    if (tilt) {
        const Vec2 at{pos.x, pos.z};
        const float r = 0.45f;
        up = Vector3Normalize({ground(at - Vec2{r, 0}) - ground(at + Vec2{r, 0}), 2 * r, ground(at - Vec2{0, r}) - ground(at + Vec2{0, r})});
        const float c = std::cos(heading), s = std::sin(heading);  // the body on its springs
        up = Vector3Normalize(Vector3Add(up, {-c * pitch - s * roll, 0, -s * pitch + c * roll}));
    }
    const auto along = [&](float a) {
        const Vector3 d{std::cos(a), 0, std::sin(a)};
        return Vector3Normalize(Vector3Subtract(d, Vector3Scale(up, Vector3DotProduct(d, up))));
    };
    const Vector3 f = along(heading);
    add(p.body, owner, basis(pos, f, up, 1), e, fineRange);
    if (!p.hasHead || e.cut < p.headY) return;
    e.cut = 1000;
    const Vector3 at = Vector3Add(pos, Vector3Add(Vector3Scale(f, p.headX), Vector3Scale(up, p.headY)));
    add(p.head, owner, basis(at, along(head), up, 1), e, fineRange);
}

void Renderer::addAircraft(const Models::Pair& p, PlayerId owner, Vector3 pos, float heading, float pitch, float roll, bool part, float turn, Extra e, float fineRange) {
    const Vector3 f{std::cos(heading) * std::cos(pitch), std::sin(pitch), std::sin(heading) * std::cos(pitch)}, side{-std::sin(heading), 0, std::cos(heading)};
    const Vector3 up0 = Vector3CrossProduct(side, f), up = Vector3Add(Vector3Scale(up0, std::cos(roll)), Vector3Scale(side, std::sin(roll)));
    const float middle = 0.2f;  // it turns about its body, not its wheels
    const Vector3 at = Vector3Subtract(Vector3Add(pos, {0, middle, 0}), Vector3Scale(up, middle));
    add(p.body, owner, basis(at, f, up, 1), e, fineRange);
    if (!part || !p.hasHead) return;
    const float whole = e.cut;
    const Vector3 right = Vector3CrossProduct(f, up), ahead = Vector3Add(Vector3Scale(f, std::cos(turn)), Vector3Scale(right, std::sin(turn)));
    e.cut = whole;
    add(p.head, owner, basis(Vector3Add(at, Vector3Add(Vector3Scale(f, p.headX), Vector3Scale(up, p.headY))), ahead, up, 1), e, fineRange);
}

float Renderer::yardTurn(BuildingType t, const GameData& data, Vec2 pos) const {
    const BuildingDef& d = data[t];
    return d.coast ? map_->seaward(static_cast<int>(std::lround(pos.x - static_cast<float>(d.w) / 2)), static_cast<int>(std::lround(pos.y - static_cast<float>(d.h) / 2)), d.w, d.h) : 0;
}

// Troops and vehicles stand on the open deck, from the ramp backwards.
void Renderer::addLoad(const World& w, const Unit& ship, Vector3 at, float heading) {
    const float berths = static_cast<float>(w.data()[ship.type].hold), length = 1.06f;
    const Vector3 f{std::cos(heading), 0, std::sin(heading)};
    float x = 0.7f;
    for (const Rider& r : ship.riders) {
        const UnitDef& d = w.data()[r.type];
        const float room = length * static_cast<float>(d.berth()) / berths, size = d.berth() == 1 ? 0.45f : d.berth() == 2 ? 0.33f : 0.36f;
        const Vector3 p = Vector3Add(at, Vector3Add(Vector3Scale(f, x - room / 2), {0, 0.103f, 0}));
        const Models::Pair& m = models_.unit(r.type, r.level);
        add(m.body, ship.owner, basis(p, f, {0, 1, 0}, size), {}, kUnitDetail * 0.6f);
        if (m.hasHead) add(m.head, ship.owner, basis(Vector3Add(p, Vector3Add(Vector3Scale(f, m.headX * size), {0, m.headY * size, 0})), f, {0, 1, 0}, size), {}, kUnitDetail * 0.6f);
        x -= room;
    }
}

float Renderer::floorHeight(const World& w, BuildingType t, Vec2 pos, float* low) const {
    const BuildingDef& d = w.data()[t];
    const float hw = static_cast<float>(d.w) / 2 - 0.2f, hh = static_cast<float>(d.h) / 2 - 0.2f;
    float y = ground(pos), least = y;
    if (t != BuildingType::Hq && w.earthworks(t, static_cast<int>(pos.x - static_cast<float>(d.w) / 2 + 0.1f), static_cast<int>(pos.y - static_cast<float>(d.h) / 2 + 0.1f)) > 0) {
        for (float sy = -hh - 0.15f; sy <= hh + 0.16f; sy += 0.25f)
            for (float sx = -hw - 0.15f; sx <= hw + 0.16f; sx += 0.25f) { const float g = ground(pos + Vec2{sx, sy}); y = std::max(y, g); least = std::min(least, g); }
        if (low) *low = least;
        return y + 0.04f;
    }
    for (float sx : {-1.0f, 1.0f}) for (float sy : {-1.0f, 1.0f}) y = std::max(y, ground(pos + Vec2{sx * hw, sy * hh}));
    return y;
}

float Renderer::standHeight(const World& w, const Building& b) const { return floorHeight(w, b.type, b.pos) + 0.06f; }

float Renderer::unitHeight(const Unit& u, float alpha) const {
    const size_t slot = (u.id & 0xFFFF) - 1u;
    if (u.flight == Flight::None || slot >= after_.size() || before_[slot].id != u.id || after_[slot].id != u.id) return ground(u.pos) + u.alt;
    return mix(before_[slot].y, after_[slot].y, alpha);
}

void Renderer::collect(const World& w, const CameraRig& rig, float alpha, PlayerId me, bool all) {
    for (Batch& b : batches_) b.at.clear();
    discs_.clear();
    std::vector<Vec2> busy;  // city blocks make room for units

    for (const Unit& u : w.units()) {
        if (!u.alive || (!all && !w.sees(me, u))) continue;
        const Pose& a = before_[(u.id & 0xFFFF) - 1u];
        const Pose& b = after_[(u.id & 0xFFFF) - 1u];
        const Vec2 p = unitPos(u, alpha);
        Vector3 at{p.x, ground(p), p.y};
        if (w.data()[u.type].flies()) {
            at.y = unitHeight(u, alpha);
            if (!inView(at, 1.5f)) continue;
            if (!u.aloft()) busy.push_back(p);
            const Models::Pair& model = models_.unit(u.type, u.level);
            const bool whole = a.id == b.id, hover = w.data()[u.type].hovers();
            const auto now = [&](float Pose::*v) { return whole ? mix(a.*v, b.*v, alpha) : b.*v; };
            const float heading = whole ? mixAngle(a.heading, b.heading, alpha) : b.heading, spun = now(&Pose::travel), engine = now(&Pose::engine);
            addAircraft(model, u.owner, at, heading, now(&Pose::pitch), now(&Pose::roll), hover || u.alt < 1.3f, hover ? spun * 23 : 0, {(1 - u.hp / w.def(u).hp) * 0.8f, 1000, 0, spun}, kUnitDetail);
            if (hover && engine > 0.3f) discs_.push_back({{at.x, at.y + model.headY, at.z}, Vector3Normalize({std::cos(heading) * -std::sin(now(&Pose::pitch)), 1, std::sin(heading) * -std::sin(now(&Pose::pitch))}), 0.55f, engine});
            continue;
        }
        if (w.data()[u.type].floats()) {
            const bool same = a.id == b.id;
            const float n = static_cast<float>(u.id % 97), heading = same ? mixAngle(a.heading, b.heading, alpha) : b.heading, swell = w.data()[u.type].radius < 0.6f ? 1.7f : 1.0f;
            at.y = (same ? mix(a.y, b.y, alpha) : b.y) + 0.006f * swell * std::sin(time_ * 0.9f + n);
            if (!inView(at, 1.6f)) continue;
            const float roll = (same ? mix(a.roll, b.roll, alpha) : b.roll) + 0.022f * swell * std::sin(time_ * 1.15f + n * 1.7f), pitch = (same ? mix(a.pitch, b.pitch, alpha) : b.pitch) + 0.01f * swell * std::sin(time_ * 0.83f + n * 2.3f);
            addAircraft(models_.unit(u.type, u.level), u.owner, at, heading, pitch, roll, true, (same ? mixAngle(a.turret, b.turret, alpha) : b.turret) - heading, {(1 - u.hp / w.def(u).hp) * 0.8f, kShip, 0, 0}, kUnitDetail);
            if (!u.riders.empty()) addLoad(w, u, at, heading);
            continue;
        }
        if (!inView(at, 1.5f)) continue;
        busy.push_back(p);
        const bool foot = w.data()[u.type].armor == Armor::Infantry;
        const float travel = mix(a.id == b.id ? a.travel : b.travel, b.travel, alpha);
        if (foot && u.moving) at.y += 0.008f * std::fabs(std::cos(travel * 17));
        const float hurt = 1 - u.hp / w.def(u).hp;
        const bool same = a.id == b.id;
        if (w.data()[u.type].pump) {  // the pump rises over the well, the jacks go down
            const Models::Pair& model = models_.unit(u.type, u.level);
            const float heading = same ? mixAngle(a.heading, b.heading, alpha) : b.heading, set = same ? mix(a.engine, b.engine, alpha) : b.engine, r = 0.45f;
            Vec2 q = p;
            if (set > 0 && u.well >= 0)  // drawn exactly over the wellhead; the rules let it stop a hand's breadth beside it
                if (const Vec2 stand = map_->wells[static_cast<size_t>(u.well)].pos() + direction(heading) * World::kWellStand; distance(stand, p) < 0.4f) q = p + (stand - p) * set;
            const Vector3 spot{q.x, ground(q), q.y};
            const Vector3 up = Vector3Normalize({ground(p - Vec2{r, 0}) - ground(p + Vec2{r, 0}), 2 * r, ground(p - Vec2{0, r}) - ground(p + Vec2{0, r})}), d{std::cos(heading), 0, std::sin(heading)};
            const Vector3 f = Vector3Normalize(Vector3Subtract(d, Vector3Scale(up, Vector3DotProduct(d, up))));
            add(model.body, u.owner, basis(spot, f, up, 1), {hurt * 0.8f, 1000, 0, travel}, kUnitDetail);
            add(model.head, u.owner, basis(Vector3Add(spot, Vector3Add(Vector3Scale(f, model.headX), Vector3Scale(up, model.headY - 0.13f * (1 - set)))), f, up, 1), {hurt * 0.8f, 1000, 0, same ? mix(a.roll, b.roll, alpha) : b.roll}, kUnitDetail);
            if (set > 0.05f) add(models_.outriggers, u.owner, basis(Vector3Add(spot, Vector3Scale(up, 0.12f * (1 - set))), f, up, 1), {}, kUnitDetail);
            continue;
        }
        addPair(models_.unit(u.type, u.level), u.owner, at, same ? mixAngle(a.heading, b.heading, alpha) : b.heading,
                same ? mixAngle(a.turret, b.turret, alpha) : b.turret, !foot, {foot ? 0 : hurt * 0.8f, 1000, 0, foot && !u.moving ? 0 : travel}, kUnitDetail, foot ? 0 : same ? mix(a.pitch, b.pitch, alpha) : b.pitch, foot ? 0 : same ? mix(a.roll, b.roll, alpha) : b.roll);
    }
    for (const Wreck& k : wrecks_) {
        if (w.data()[k.type].floats()) {  // settles by the stern or the bow, rolls over and goes down
            const float t = std::min(1.0f, k.age / 13), side = static_cast<int>(k.pos.x * 7) % 2 ? 1.0f : -1.0f;
            const Vector3 at{k.pos.x, k.y - 0.03f * std::min(1.0f, k.age) - 0.95f * t * t * t, k.pos.y};
            if (inView(at, 1.6f)) addAircraft(models_.unit(k.type, k.level), kNeutral, at, k.heading, side * 0.62f * t * std::sqrt(t), side * 0.75f * t, true, 0.7f, {1, kShip, 0, 0}, kUnitDetail);
            continue;
        }
        if (k.falling || w.data()[k.type].flies()) {
            const Vector3 at{k.pos.x, (k.falling ? k.y : ground(k.pos) - 0.04f) - std::max(0.0f, k.age - 22) * 0.06f, k.pos.y};
            if (inView(at, 1.5f)) addAircraft(models_.unit(k.type, k.level), kNeutral, at, k.heading, k.pitch, k.roll, w.data()[k.type].hovers(), 0.5f, {1, 1000, 0, 0}, kUnitDetail);
            continue;
        }
        const Vector3 at{k.pos.x, ground(k.pos) - std::max(0.0f, k.age - 22) * 0.06f, k.pos.y};
        if (inView(at, 1.5f)) addPair(models_.unit(k.type, k.level), kNeutral, at, k.heading, k.heading + 0.7f, true, {1, 1000, 0, 0}, kUnitDetail);
    }
    const auto building = [&](BuildingType t, int level, PlayerId owner, Vec2 pos, float progress, float hurt, float turn, float phase) {
        const BuildingDef& d = w.data()[t];
        const float hw = static_cast<float>(d.w) / 2 - 0.2f, hh = static_cast<float>(d.h) / 2 - 0.2f;
        if (!inView({pos.x, ground(pos), pos.y}, 3.5f)) return;
        float low = 1e9f;
        const float y = floorHeight(w, t, pos, &low);
        const Vector3 at{pos.x, y, pos.y};
        if (low < 1e8f) foundation(pos, d.w, d.h, y, low);
        const float height = models_.heights[static_cast<size_t>(t)][level];
        const bool rising = owner == me && ceremony > 0 && progress >= 1 && level > 1;
        const float reveal = rising ? std::clamp(1.f-ceremony/3.f,0.f,1.f)*height : 1000.f;
        addBuilding(t,level,owner,at,yardTurn(t,w.data(),pos),turn,
                    {hurt,progress>=1 ? 1000.f : .06f+progress*height,0,phase},kBuildingDetail,reveal);
        if (progress < 1 || rising) {
            const float a = 2.4f + std::sin(time_ * 0.35f + pos.x) * 1.1f, size = 0.55f + 0.16f * height;
            add(models_.crane, kNeutral, basis({pos.x + hw - 0.05f, y + 0.05f, pos.y - hh + 0.05f}, {std::cos(a), 0, std::sin(a)}, {0, 1, 0}, size), {}, kBuildingDetail);
        }
    };
    for (const Building& b : w.buildings()) {
        if (!b.alive || (!all && !w.sees(me, b))) continue;
        const bool powered = !w.player(b.owner).lowPower();
        const float turn = b.type == BuildingType::Radar ? (powered ? time_ * 0.8f : 0.6f) : b.turret;
        building(b.type, b.level, b.owner, b.pos, b.progress, 1 - b.hp / w.def(b).hp, turn, b.done() && b.owner < work_.size() ? work_[b.owner] + static_cast<float>(b.id % 11) : 0);
    }
    if (!all)
        for (const auto& [id, r] : remembered_) {
            const Building* b = w.building(id);
            if (!b || !w.sees(me, *b)) building(r.type, r.level, r.owner, r.pos, r.progress, 0, 0, static_cast<float>(id % 11));
        }

    for (const Exhibit& x : exhibits) {
        const Vector3 at{x.pos.x, ground(x.pos), x.pos.y};
        if (x.town >= 0 && x.town < static_cast<int>(models_.town.size())) add(models_.town[static_cast<size_t>(x.town)], kNeutral, basis(at, {std::cos(x.yaw), 0, std::sin(x.yaw)}, {0, 1, 0}, 1), {});
        if (x.building >= 0) {
            const auto type=static_cast<BuildingType>(x.building);
            const auto& d=w.data()[type];
            Vector3 floor=at;
            const Vec2 forward=direction(x.yaw), side{-forward.y,forward.x};
            for (int i=-d.w; i<=d.w; ++i) for (int j=-d.h; j<=d.h; ++j)
                floor.y=std::max(floor.y,ground(x.pos+forward*(i*.5f)+side*(j*.5f)));
            addBuilding(type,x.level,x.owner,floor,x.yaw,x.yaw,
                        {x.damage,x.done<1 ? x.done*models_.heights[x.building][x.level] : 1000,0,time_},kBuildingDetail);
        }
        if (x.unit >= 0 && w.data().units[static_cast<size_t>(x.unit)].flies()) addAircraft(models_.unit(static_cast<UnitType>(x.unit), x.level), x.owner, at, x.yaw, 0, 0, true, w.data().units[static_cast<size_t>(x.unit)].hovers() ? 0.6f : 0, {x.damage, 1000, 0, 0});
        else if (x.unit >= 0 && w.data().units[static_cast<size_t>(x.unit)].floats()) addAircraft(models_.unit(static_cast<UnitType>(x.unit), x.level), x.owner, at, x.yaw, 0, 0, true, 0, {x.damage, kShip, 0, 0});
        else if (x.unit >= 0) addPair(models_.unit(static_cast<UnitType>(x.unit), x.level), x.owner, at, x.yaw, x.yaw, true, {x.damage, 1000, 0, 0});
    }
    for (const Well& well : map_->wells) {  // wells nobody is known to use
        const Vec2 p = well.pos();
        const Vector3 at{p.x, ground(p), p.y};
        if (!inView(at, 1)) continue;
        bool used = false;
        for (const Building& b : w.buildings()) used = used || (b.alive && b.cx == well.cx && b.cy == well.cy && (all || w.sees(me, b) || remembered_.count(b.id)));
        if (!used) add(models_.well, kNeutral, basis(at, {1, 0, 0}, {0, 1, 0}, 1), {}, kUnitDetail);
    }

    for (size_t s = 0; s < map_->sites.size(); ++s) {
        const Site& site = map_->sites[s];
        const Vector3 at{site.pos.x, ground(site.pos), site.pos.y};
        if (!inView(at, 6)) continue;
        if (!site.isProtected) add(models_.flag, w.siteStates()[s].owner, basis(at, Vector3Normalize({1, 0, 0.12f * std::sin(time_ * 1.7f + at.x)}), {0, 1, 0}, 0.8f), {}, kBuildingDetail);
        for (const CityBlock& b : cities_[s]) {
            if (b.landmark) {
                add(*b.shape, kNeutral, basis({b.pos.x,ground(b.pos),b.pos.y}, {1,0,0}, {0,1,0}, b.size), {}, kTownDetail);
                continue;
            }
            float room = 1;
            for (Vec2 p : busy) room = std::min(room, std::clamp((distance(p, b.pos) - 0.42f) / 0.30f, 0.0f, 1.0f));
            for (const Building& g : w.buildings())
                if (g.alive && w.distanceTo(g, b.pos) < 0.45f && (all || w.sees(me, g))) room = 0;
            if (room <= 0.02f) continue;
            add(*b.shape, kNeutral, basis({b.pos.x, ground(b.pos), b.pos.y}, {std::cos(b.turn), 0, std::sin(b.turn)}, {0, 1, 0}, b.size * room), {}, kTownDetail);
        }
    }

    // Stones and shrubs near the camera, always the same ones for the same cell.
    if (rig.distance < 62) {
        const int reach = static_cast<int>(rig.distance * 0.9f) + 4;
        const int tx = static_cast<int>(rig.target.x), ty = static_cast<int>(rig.target.z);
        for (int y = std::max(0, ty - reach); y <= std::min(map_->h - 1, ty + reach); ++y)
            for (int x = std::max(0, tx - reach); x <= std::min(map_->w - 1, tx + reach); ++x) {
                const int cell = map_->index(x, y);
                const Terrain t = map_->terrain(cell);
                if (map_->road(cell) || t == Terrain::Sea || t == Terrain::Outside) continue;
                for (int k = 0; k < (t == Terrain::Mountain ? 3 : t == Terrain::Rough ? 2 : 1); ++k) {
                const uint32_t seed = static_cast<uint32_t>(cell) * 5 + static_cast<uint32_t>(k) * 7919063u;
                const float pick = unitHash(seed);
                const bool stony = t == Terrain::Rough || t == Terrain::Mountain;
                if (pick > (stony ? 0.62f : t == Terrain::Plain ? 0.24f : 0.05f)) continue;
                const Vec2 p{static_cast<float>(x) + unitHash(seed + 1), static_cast<float>(y) + unitHash(seed + 2)};
                const Vector3 at{p.x, ground(p), p.y};
                if (!inView(at, 0.5f)) continue;
                bool blocked = false;
                for (const Building& g : w.buildings()) blocked = blocked || (g.alive && w.distanceTo(g, p) < 0.2f);
                if (blocked) continue;
                const float a = unitHash(seed + 3) * 2 * kPi;
                add(stony || pick < 0.05f ? models_.rocks[stony ? 1 + scramble(seed) % 2 : 0] : models_.shrub, kNeutral, basis(at, {std::cos(a), 0, std::sin(a)}, {0, 1, 0}, (0.7f + 0.9f * unitHash(seed + 4)) * (t == Terrain::Mountain && k == 0 ? 1.9f : 1)), {}, 26);  // great blocks only where nothing can be built anyway
                }
            }
    }
}

void Renderer::flush(bool shadow) {
    Material& mat = shadow ? depthMat_ : objectMat_;
    for (const Batch& b : batches_) {
        if (b.at.empty()) continue;
        mat.shader = (shadow ? depthShader_ : objectShader_)[b.unfinished];
        mat.maps[0].color = teamColor(b.owner);
        const Texture2D saved = mat.maps[0].texture;
        if (!shadow && b.shape->skin.id) mat.maps[0].texture = b.shape->skin;
        DrawMeshInstanced(b.coarse || shadow ? b.shape->coarse : b.shape->fine, mat, b.at.data(), static_cast<int>(b.at.size()));
        mat.maps[0].texture = saved;
    }
}

void Renderer::shadowPass(const CameraRig& rig) {
    shadowOn_ = shadows && shadow_.id && rig.distance < 90;
    if (!shadowOn_) return;
    const float size = std::clamp(std::ceil(rig.distance / 4) * 4 * 1.9f, 14.0f, 150.0f), texel = size / static_cast<float>(shadowSize_);
    const Vector3 r = Vector3Normalize(Vector3CrossProduct(Vector3Negate(kSun), {0, 1, 0})), u = Vector3CrossProduct(r, Vector3Negate(kSun));
    Vector3 t = rig.target;
    // Moving in whole texels keeps shadow edges still while the camera pans.
    for (const Vector3& axis : {r, u}) {
        const float d = Vector3DotProduct(t, axis);
        t = Vector3Add(t, Vector3Scale(axis, std::round(d / texel) * texel - d));
    }
    const Camera3D light{Vector3Add(t, Vector3Scale(kSun, 110)), t, {0, 1, 0}, size, CAMERA_ORTHOGRAPHIC};
    rlSetClipPlanes(1, 220);
    BeginTextureMode(shadow_);
    ClearBackground(WHITE);
    BeginMode3D(light);
    lightVP_ = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());
    flush(true);
    EndMode3D();
    EndTextureMode();
}

void Renderer::updateFog(const World& w, float dt, PlayerId me, bool all) {
    const std::vector<uint8_t>& v = w.player(me).vision;
    const float step = std::min(1.0f, dt * 5);
    for (size_t i = 0; i < fogNow_.size(); ++i) {
        const float goal = all ? 1.0f : static_cast<float>(v[i]) * 0.5f;
        fogNow_[i] += (goal - fogNow_[i]) * step;
        fogPixels_[i] = static_cast<unsigned char>(std::clamp(fogNow_[i] * 255 + 0.5f, 0.0f, 255.0f));
        fogViewPixels_[i * 2 + 1] = static_cast<unsigned char>((1 - fogNow_[i]) * 190);
    }
    UpdateTexture(fog_, fogPixels_.data());
    UpdateTexture(fogView_, fogViewPixels_.data());
}

void Renderer::begin(const World& w, const CameraRig& rig, float alpha, float dt, PlayerId me, bool all) {
    time_ += dt;
    ceremony = std::max(0.f, ceremony - dt);
    if (after_.size() < w.units().size()) onTick(w, me, all);
    updateFog(w, dt, me, all);
    for (PlayerId p = 0; p < work_.size() && p < w.playerCount(); ++p) work_[p] += dt * (w.player(p).lowPower() ? 0.35f : 1.0f);

    prepare(w, rig, alpha, me, all, static_cast<float>(GetScreenWidth()) / static_cast<float>(GetScreenHeight()), true);

    developed_ = rich_ && picture_.begin(static_cast<int>(static_cast<float>(GetRenderWidth()) * share), static_cast<int>(static_cast<float>(GetRenderHeight()) * share));
    if (rich_ && !developed_) able_ = wanted = false;  // out of memory: the light level takes over before the next picture
    shrunk_ = !rich_ && share < 0.99f;
    if (shrunk_) {
        const int wide = static_cast<int>(static_cast<float>(GetScreenWidth()) * share), high = static_cast<int>(static_cast<float>(GetScreenHeight()) * share);
        if (small_.texture.width != wide || small_.texture.height != high) {
            if (small_.id) UnloadRenderTexture(small_);
            small_ = LoadRenderTexture(wide, high);
            SetTextureFilter(small_.texture, TEXTURE_FILTER_BILINEAR);
        }
        shrunk_ = small_.id != 0;
    }
    if (shrunk_) { BeginTextureMode(small_); ClearBackground({9, 13, 19, 255}); }
    solids(rig, picture_);
}

// What one camera can see is gathered, and the shadows are cast.
void Renderer::prepare(const World& w, const CameraRig& rig, float alpha, PlayerId me, bool all, float aspect, bool shade) {
    distance_ = rig.distance;
    camera_ = rig.camera();
    me_ = me;
    all_ = all;
    const Vector2 depth = depths(rig);
    setFrustum(MatrixMultiply(MatrixLookAt(camera_.position, camera_.target, camera_.up), MatrixPerspective(camera_.fovy * DEG2RAD, static_cast<double>(aspect), static_cast<double>(depth.x), static_cast<double>(depth.y))));
    collect(w, rig, alpha, me, all);
    if (shade) shadowPass(rig); else shadowOn_ = false;
}

// The ground and all solid things, into the buffer that is open now. Leaves 3D mode open.
void Renderer::solids(const CameraRig& rig, Picture& into) {
    const auto [nearPlane, farPlane] = depths(rig);
    rlSetClipPlanes(static_cast<double>(nearPlane), static_cast<double>(farPlane));
    BeginMode3D(camera_);
    for (const Shader* s : programs(false)) if (s != &effectShader_) setUniforms(*s, camera_.position, rig.distance, shadowOn_, true);
    if (developed_) {
        const auto weight = [&](const Lamp& l) { const float left = 1 - l.age / l.life; return left * left * l.reach * (l.glow.x + l.glow.y) / (4 + Vector3Distance(l.at, camera_.target)); };
        std::vector<const Lamp*> best;
        for (const Lamp& l : lamps_) if (inView(l.at, l.reach)) best.push_back(&l);
        lampCount_ = static_cast<int>(std::min(best.size(), lampAt_.size()));
        std::partial_sort(best.begin(), best.begin() + lampCount_, best.end(), [&](const Lamp* a, const Lamp* b) { return weight(*a) > weight(*b); });
        for (size_t i = 0; i < static_cast<size_t>(lampCount_); ++i) {
            const Lamp& l = *best[i];
            const float left = 1 - l.age / l.life;
            lampAt_[i] = {l.at.x, l.at.y, l.at.z, l.reach};
            lampGlow_[i] = Vector3Scale(l.glow, left * left);
        }
        setUniforms(effectShader_, camera_.position, rig.distance, shadowOn_, true);
        for (const Shader* s : programs(false)) setLamps(*s);
    }
    for (const Chunk& c : chunks_) {
        if (!inView(c.centre, c.radius + 0.5f)) continue;
        const float d = Vector3Distance(c.centre, camera_.position) - c.radius;
        terrainMat_.shader = terrainShader_[c.kind * 2 + (d > 130 ? 1 : 0)];
        DrawMesh(c.lod[d < 60 ? 0 : d < 170 ? 1 : 2], terrainMat_, MatrixIdentity());
    }
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    for (const Mesh& m : lines_) DrawMesh(m, lineMat_, MatrixIdentity());
    drawRuts();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
    flush();
    if (!developed_) return;
    into.shade(nearPlane, farPlane, camera_.fovy, rig.distance);
    SetShaderValue(effectShader_, GetShaderLocation(effectShader_, "lens"), into.lens().data(), SHADER_UNIFORM_VEC4);
    rlNormal3f(0, 0, 1);
    BeginShaderMode(effectShader_);  // for all that is drawn piece by piece until the end
}

// Two lines where the wheels or tracks went. They lie a little nearer to the eye than the ground, so that it never hides them.
void Renderer::drawRuts() const {
    if (distance_ > 80) return;
    if (developed_) BeginShaderMode(effectShader_);
    else rlDrawRenderBatchActive();
    rlBegin(RL_QUADS);
    rlNormal3f(0, 1, 1);
    for (const Rut& r : ruts_)
        for (size_t i = 0; i + 1 < r.points.size(); ++i) {
            const RutPoint &a = r.points[i], &b = r.points[i + 1];
            if (distance(a.at, b.at) > 0.9f || !inView({a.at.x, ground(a.at), a.at.y}, 0.5f)) continue;
            for (float s : {-r.half, r.half}) {
                const auto edge = [&](const RutPoint& p, float x) {
                    const Vec2 q = p.at + p.aside * (s + x);
                    const Vector3 g{q.x, ground(q) + 0.012f, q.y}, d = Vector3Subtract(camera_.position, g);
                    rlColor4ub(88, 72, 53, static_cast<unsigned char>(p.deep * std::clamp((kRutLife - p.age) / 25, 0.0f, 1.0f)));
                    const Vector3 v = Vector3Add(g, Vector3Scale(d, 0.10f / Vector3Length(d)));
                    rlVertex3f(v.x, v.y, v.z);
                };
                edge(a, -r.wide); edge(a, r.wide); edge(b, r.wide); edge(b, -r.wide);
            }
        }
    rlEnd();
    if (developed_) EndShaderMode();
    else rlDrawRenderBatchActive();
}

// Where slopes were levelled or the shore filled up: a base of concrete from the lowest ground to the floor of the building.
void Renderer::foundation(Vec2 pos, int w, int h, float top, float low) {
    const float sx = static_cast<float>(w) + 0.1f, sz = static_cast<float>(h) + 0.1f, deep = top - low + 0.25f;
    add(models_.footing, kNeutral, {sx, 0, 0, pos.x, 0, deep, 0, top + 0.015f, 0, 0, sz, pos.y, 0, 0, 0, 1}, {0, 1000, 0, 0}, kBuildingDetail);
}

void Renderer::ghost(const World& w, BuildingType t, int cx, int cy, bool ok, PlayerId me) {
    const BuildingDef& d = w.data()[t];
    const Vec2 pos{static_cast<float>(cx) + static_cast<float>(d.w) / 2, static_cast<float>(cy) + static_cast<float>(d.h) / 2};
    for (Batch& b : batches_) b.at.clear();
    addBuilding(t,w.player(me).tech,me,{pos.x,floorHeight(w,t,pos)+.03f,pos.y},yardTurn(t,w.data(),pos),0,
                {0,1000,ok ? 1.f : 2.f},kBuildingDetail);
    flush();
    if (d.weapon.armed()) ring(pos, d.weapon.range, {255, 196, 70, 170});
}

void Renderer::ring(Vec2 at, float radius, Color c, float width, float level) const {
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    const int n = std::clamp(static_cast<int>(radius * 14), 24, 96);
    const auto p = [&](int i, float r) {
        const float a = 2 * kPi * static_cast<float>(i) / static_cast<float>(n);
        const Vec2 q = at + direction(a) * r;
        rlVertex3f(q.x, std::max(ground(q) + 0.05f, level), q.y);
    };
    rlBegin(RL_QUADS);
    rlColor4ub(c.r, c.g, c.b, c.a);
    for (int i = 0; i < n; ++i) { p(i, radius); p(i + 1, radius); p(i + 1, radius - width); p(i, radius - width); }
    rlEnd();
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
}

void Renderer::arc(Vec2 at, float radius, float from, float to, Color c, float width) const {
    const float turn = to - from <= 0 ? to - from + 2 * kPi : to - from;
    const int n = std::max(2, static_cast<int>(turn * radius * 3));
    const auto p = [&](int i, float r) {
        const Vec2 q = at + direction(from + turn * static_cast<float>(i) / static_cast<float>(n)) * r;
        rlVertex3f(q.x, ground(q) + 0.06f, q.y);
    };
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    rlBegin(RL_QUADS);
    rlColor4ub(c.r, c.g, c.b, c.a);
    for (int i = 0; i < n; ++i) { p(i, radius); p(i + 1, radius); p(i + 1, radius - width); p(i, radius - width); }
    for (float r = radius - 3; r < radius; r += 0.75f) { p(0, r); p(0, r + 0.4f); const Vec2 q = direction(from + kPi / 2) * width; for (float k : {r + 0.4f, r}) { const Vec2 v = at + direction(from) * k + q; rlVertex3f(v.x, ground(v) + 0.06f, v.y); } }  // where the next district begins
    rlEnd();
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
}

void Renderer::cells(const std::vector<Cell>& list) const {
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    rlBegin(RL_TRIANGLES);
    for (const Cell& c : list) {
        rlColor4ub(c.c.r, c.c.g, c.c.b, c.c.a);
        const auto v = [&](float x, float y) { const Vec2 q{static_cast<float>(c.x) + x, static_cast<float>(c.y) + y}; rlVertex3f(q.x, ground(q) + 0.045f, q.y); };
        constexpr float a = 0.05f, m = 0.5f, b = 0.95f;  // four parts, because the ground bends in the middle of a cell
        for (const auto& [x0, x1] : {std::pair{a, m}, std::pair{m, b}})
            for (const auto& [y0, y1] : {std::pair{a, m}, std::pair{m, b}}) { v(x0, y0); v(x0, y1); v(x1, y1); v(x0, y0); v(x1, y1); v(x1, y0); }
    }
    rlEnd();
    rlDrawRenderBatchActive();
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
}

Vec2 Renderer::unitPos(const Unit& u, float alpha) const {
    const size_t slot = (u.id & 0xFFFF) - 1u;
    if (slot >= after_.size() || before_[slot].id != u.id || after_[slot].id != u.id) return u.pos;
    return before_[slot].pos + (after_[slot].pos - before_[slot].pos) * alpha;
}

// ---------------------------------------------------------------- effects

void Renderer::puff(Vector3 at, Vector3 vel, float life, float size, float grow, Color c, bool glow) {
    if (still_ || particles_.size() >= 2600) return;
    // Short flashes stay soft lights; everything that lives longer is a billow that slowly turns.
    const int look = life < 0.13f || (glow && size > 0.45f && grow == 0) ? 0 : 1 + static_cast<int>(rng_.next() % 3);
    particles_.push_back({at, vel, 0, life, size * (look ? 1.35f : 1), grow * (look ? 1.35f : 1), c, glow, look ? rnd(0, 6.28f) : 0, look ? rnd(-0.7f, 0.7f) : 0, look});
}

void Renderer::burst(Vector3 at, float size, bool fire, bool onGround) {
    const int n = 3 + static_cast<int>(size * 7);
    if (fire) {
        shine(Vector3Add(at, {0, 0.35f * size, 0}), 3.0f * size + 0.8f, {3.6f, 1.7f, 0.55f}, 0.55f);
        puff(at, {0, 0, 0}, 0.12f, size * 3.4f, 0, {255, 226, 160, 255}, true);
        puff(at, {0, 0.2f, 0}, 0.5f, size * 4.2f, 0, {255, 130, 50, 70}, true);  // light thrown on the surroundings
        for (int i = 0; i < n; ++i)
            puff(at, {rnd(-1, 1) * size, rnd(0.2f, 1.6f) * size, rnd(-1, 1) * size}, rnd(0.3f, 0.75f), size * rnd(0.5f, 1.0f), size * 0.9f, {255, static_cast<unsigned char>(rnd(110, 180)), 48, 230}, true);
        for (int i = 0; i < n + 3; ++i)
            puff(at, {rnd(-0.5f, 0.5f) * size, rnd(0.4f, 1.3f) * (0.6f + 0.4f * size), rnd(-0.5f, 0.5f) * size}, rnd(1.4f, 3.4f), size * rnd(0.6f, 1.0f), size * 0.7f, smokeTone(rnd(70, 128), 165), false);
        for (int i = 0; i < 5 + static_cast<int>(size * 9); ++i)
            sparks_.push_back({at, {rnd(-2.2f, 2.2f) * size, rnd(1.2f, 4.2f) * std::sqrt(size), rnd(-2.2f, 2.2f) * size}, 0, rnd(0.35f, 0.95f)});
        if (!onGround) return;
        if (scorches_.size() >= kScorches) scorches_.erase(scorches_.begin());
        scorches_.push_back({{at.x, at.z}, size * 2.3f, rnd(0, 6.28f), 0});
    }
    for (int i = 0; i < n; ++i)
        puff(at, {rnd(-1.2f, 1.2f) * size, rnd(0.1f, 0.8f) * size, rnd(-1.2f, 1.2f) * size}, rnd(0.4f, 1.1f), size * 0.5f, size * 1.1f, {186, 160, 118, 130}, false);
}

// A column of water that falls back into a patch of foam.
void Renderer::splash(Vec2 at, float size) {
    const int n = 7 + static_cast<int>(size * 12);
    for (int i = 0; i < n; ++i) {
        const float up = rnd(0.5f, 2.5f) * std::sqrt(size), out = (1 - up / (2.6f * std::sqrt(size))) * 0.9f * size;
        const Vec2 d = direction(rnd(0, 6.28f));
        puff({at.x + d.x * 0.1f * size, 0.05f, at.y + d.y * 0.1f * size}, {d.x * out, up, d.y * out}, rnd(0.55f, 1.15f), 0.15f * size, 0.34f * size, {240, 246, 250, 200}, false);
    }
    if (scorches_.size() >= kScorches) scorches_.erase(scorches_.begin());
    scorches_.push_back({at, size * 1.5f, rnd(0, 6.28f), 0, true});
}

void Renderer::onTick(const World& w, PlayerId me, bool all) {
    before_ = after_;
    before_.resize(w.units().size());
    after_.resize(w.units().size());
    for (const Unit& u : w.units()) {
        const size_t i = (u.id & 0xFFFF) - 1u;
        if (i >= after_.size()) continue;
        const Vec2 step = u.pos - before_[i].pos, ahead = direction(u.heading);
        after_[i] = {u.alive ? u.id : 0, u.pos, u.heading, u.turret, before_[i].travel + step.x * ahead.x + step.y * ahead.y};
        after_[i].level = u.level;
        if (u.alive && w.data()[u.type].flies()) {
            const bool known = before_[i].id == u.id, hover = w.data()[u.type].hovers();
            const Pose& a = before_[i];
            Pose& b = after_[i];
            const Building* base = u.flight == Flight::Air || u.flight == Flight::None ? nullptr : w.building(u.base);
            const float under = base ? standHeight(w, *base) : !u.aloft() ? ground(u.pos) : std::max({ground(u.pos), ground(u.pos + ahead * 1.5f), ground(u.pos + ahead * 3)});
            b.floor = !known || !u.aloft() ? under : a.floor + (under - a.floor) * std::min(1.0f, kDt * (base ? 7.0f : 3.5f));
            b.y = b.floor + u.alt;
            const float rate = known ? wrapAngle(u.heading - a.heading) / kDt : 0, climb = known ? (b.y - a.y) / kDt : 0, top = w.data()[u.type].speed;
            const float roll = !u.aloft() ? 0 : hover ? std::clamp(rate * 0.16f, -0.35f, 0.35f) : std::clamp(rate * 0.52f, -1.15f, 1.15f);
            const float pitch = hover ? (u.aloft() ? -0.26f * u.speed / top : 0) : u.flight == Flight::TakeOff && u.speed > 4 ? 0.2f : u.aloft() ? std::clamp(std::atan2(climb, std::max(2.0f, u.speed)) * 0.8f + (u.flight == Flight::Landing ? 0.12f : 0), -0.45f, 0.45f) : 0;
            b.roll = known ? a.roll + (roll - a.roll) * std::min(1.0f, kDt * 5) : 0;
            b.pitch = known ? a.pitch + (pitch - a.pitch) * std::min(1.0f, kDt * 4) : 0;
            const float run = u.flight == Flight::Parked ? 0.0f : 1.0f;
            b.engine = known ? a.engine + std::clamp(run - a.engine, -0.35f * kDt, 0.6f * kDt) : run;
            b.travel = known ? a.travel + kDt * b.engine : 0;
            if (!hover && u.aloft() && inView({u.pos.x, b.y, u.pos.y}, 6)) {
                auto t = std::find_if(trails_.begin(), trails_.end(), [&](const Trail& q) { return q.id == u.id; });
                if (t == trails_.end()) { trails_.push_back({}); t = trails_.end() - 1; t->id = u.id; }
                const Vec2 aside{-ahead.y, ahead.x};
                const float half = u.type == UnitType::Bomber ? 0.52f : 0.47f, c = std::cos(b.roll) * half, s = std::sin(b.roll) * half;
                const Vec2 back = u.pos - ahead * 0.3f;
                t->tips.push_back({Vector3{back.x + aside.x * c, b.y + 0.2f - s, back.y + aside.y * c}, Vector3{back.x - aside.x * c, b.y + 0.2f + s, back.y - aside.y * c}});
                if (t->tips.size() > 22) t->tips.erase(t->tips.begin());
                t->strength = std::clamp(std::fabs(b.roll) * 1.5f + 0.18f, 0.0f, 1.0f);
            }
        }
        const UnitDef& kind = w.data()[u.type];
        if (u.alive && u.moving && kind.armor != Armor::Infantry && !kind.flies() && !kind.floats() && map_->inside(u.pos) && !map_->road(map_->index(u.pos)) && !wet(u.pos) && distance_ < 130 && (all || w.sees(me, u))) {
            auto r = std::find_if(ruts_.begin(), ruts_.end(), [&](const Rut& q) { return q.id == u.id; });
            if (r == ruts_.end()) { 
                const bool tracks = kind.move == MoveClass::Tracked;  // broad ones from a tank, narrow ones from wheels
                ruts_.push_back({u.id, tracks ? 0.16f : 0.14f, tracks ? 0.050f : 0.026f, {}});
                r = ruts_.end() - 1;
            }
            if (r->points.empty() || distance(r->points.back().at, u.pos) > 0.3f) {
                const Terrain on = map_->terrain(map_->index(u.pos));  // deep in sand, faint on stony ground
                if (r->points.size() >= 160) r->points.erase(r->points.begin());
                r->points.push_back({u.pos, {-ahead.y, ahead.x}, 0, on == Terrain::Sand ? 96.0f : on == Terrain::Plain ? 74.0f : 34.0f});
            }
        }
        if (u.alive && kind.armor != Armor::Infantry && !kind.flies() && !kind.floats() && !kind.pump) {  // it squats when it drives off, dips when it halts and rocks over stones, but not on a road
            const bool known = before_[i].id == u.id;
            const Pose& a = before_[i];
            Pose& b = after_[i];
            const float speed = (step.x * ahead.x + step.y * ahead.y) / kDt;
            const Terrain on = map_->inside(u.pos) ? map_->terrain(map_->index(u.pos)) : Terrain::Plain;
            const float rough = !map_->inside(u.pos) || map_->road(map_->index(u.pos)) ? 0.0f : on == Terrain::Rough || on == Terrain::Mountain ? 0.050f : on == Terrain::Sand ? 0.026f : 0.018f;
            const float shake = rough * std::min(1.0f, std::fabs(speed) / kind.speed), n = b.travel * 5 + static_cast<float>(u.id % 31);
            b.pace = known ? a.pace + (speed - a.pace) * 0.22f : speed;
            const float pitch = std::clamp((speed - b.pace) / kind.speed * 0.13f, -0.10f, 0.10f) + shake * std::sin(n), roll = shake * std::sin(n * 0.71f + 1.3f);
            b.pitch = known ? a.pitch + (pitch - a.pitch) * 0.45f : 0;
            b.roll = known ? a.roll + (roll - a.roll) * 0.45f : 0;
        }
        if (u.alive && w.data()[u.type].pump) {
            const bool known = before_[i].id == u.id;
            const float run = w.pumping(u) ? 1.0f : 0.0f;
            after_[i].engine = known ? before_[i].engine + std::clamp(run - before_[i].engine, -2 * kDt, 1.1f * kDt) : run;
            after_[i].roll = known ? before_[i].roll + 1.7f * kDt * after_[i].engine * run : 0;
        }
        if (u.alive && w.data()[u.type].floats()) {
            const UnitDef& d = w.data()[u.type];
            const bool known = before_[i].id == u.id;
            const Pose& a = before_[i];
            Pose& b = after_[i];
            const float deep = d.dives() && u.surfaced <= 0 ? -0.175f : 0;
            b.y = known ? a.y + std::clamp(deep - a.y, -0.12f * kDt, 0.3f * kDt) : deep;
            const float rate = known ? wrapAngle(u.heading - a.heading) / kDt : 0, way = u.speed / d.speed;
            b.roll = known ? a.roll + (std::clamp(rate * 0.09f * way, -0.1f, 0.1f) - a.roll) * std::min(1.0f, kDt * 2) : 0;
            b.pitch = known ? a.pitch + ((d.radius < 0.6f ? 0.055f * way : 0) - a.pitch) * std::min(1.0f, kDt * 1.5f) : 0;
            if (w.now() % 2 == 0 && u.speed > 0.25f && distance_ < 130 && (all || w.sees(me, u)) && inView({u.pos.x, 0, u.pos.y}, 8)) {
                auto t = std::find_if(wakes_.begin(), wakes_.end(), [&](const Wake& q) { return q.id == u.id; });
                if (t == wakes_.end()) { wakes_.push_back({}); t = wakes_.end() - 1; t->id = u.id; t->beam = b.y < -0.1f ? 0.035f : d.radius * 0.17f; }
                t->points.push_back({u.pos - ahead * d.radius * (b.y < -0.1f ? -0.1f : 0.95f), {-ahead.y, ahead.x}, 0, std::min(1.0f, 0.25f + way) * (b.y < -0.1f ? 0.5f : 1.0f), rnd(0, 6.28f)});
            }
        }
        if (before_[i].id != after_[i].id) {
            for (const Event& e : w.events())  // the pose of a unit that just died, for its wreck
                if (e.type == EventType::UnitDied && e.id == before_[i].id && static_cast<UnitType>(e.what) >= UnitType::Recon && (all || w.vision(me, e.pos) == 2))
                {
                    Wreck k{static_cast<UnitType>(e.what), e.pos, before_[i].heading, 0};
                    k.level = before_[i].level;
                    if (w.data().units[e.what].floats()) k.y = before_[i].y;
                    if (e.high > 0.3f) {  // shot down: it keeps its way and falls
                        k.falling = true;
                        k.y = before_[i].y;
                        k.rise = 0.6f;
                        k.roll = before_[i].roll;
                        k.pitch = before_[i].pitch;
                        k.speed = direction(k.heading) * (w.data().units[e.what].hovers() ? 0.7f : w.data().units[e.what].speed * 0.7f);
                    }
                    wrecks_.push_back(k);
                }
            before_[i] = after_[i];
        }
    }
    std::erase_if(trails_, [&](Trail& t) {  // a trail whose aircraft landed or fell fades from its old end
        const Unit* u = w.unit(t.id);
        if (u && u->aloft()) return false;
        if (!t.tips.empty()) t.tips.erase(t.tips.begin());
        return t.tips.empty();
    });
    const bool mirror = w.mirrored() != kNeutral;  // the server then remembers what this player has seen
    for (const Building& b : w.buildings())
        if (b.alive && b.owner != me && (mirror || w.sees(me, b))) remembered_[b.id] = {b.type, b.owner, b.pos, b.progress, b.level};
    std::erase_if(remembered_, [&](const auto& r) { return !w.building(r.first) && (mirror || w.vision(me, r.second.pos) == 2); });

    for (const Event& e : w.events()) {
        if (!all && w.vision(me, e.pos) != 2) continue;
        Vector3 at{e.pos.x, ground(e.pos), e.pos.y};
        if (!noted(at, 12)) continue;
        switch (e.type) {
        case EventType::Shot: {
            if (e.warhead == Warhead::Bomb) break;  // simply let go
            Vector3 to{e.to.x, ground(e.to) + (e.low > 1 ? e.low + 0.2f : 0.25f), e.to.y};
            if (e.high > 1) if (const Unit* u = w.unit(e.id)) at.y = unitHeight(*u, 1);
            const Vector3 dir = Vector3Normalize(Vector3Subtract(to, at));
            const Unit* shooter = w.unit(e.id);
            const Building* post = w.building(e.id);
            const Vector2 gun = shooter ? models_.unit(shooter->type, shooter->level).muzzle : post ? models_.buildings[static_cast<size_t>(post->type)].muzzle : Vector2{0.3f, 0.36f};
            if (shooter) {  // from the turret, wherever it sits
                const Vec2 pivot = direction(shooter->heading) * models_.unit(shooter->type, shooter->level).headX;
                at.x += pivot.x; at.z += pivot.y;
            }
            if (e.warhead == Warhead::Torpedo) { splash(e.pos + Vec2{dir.x, dir.z} * gun.x, 0.35f); break; }
            const float aside = e.warhead == Warhead::Bullet && shooter && w.data()[shooter->type].armor == Armor::Infantry ? rnd(-0.18f, 0.18f) : 0;
            const Vector3 flat = Vector3Normalize({dir.x, 0, dir.z}), muzzle = Vector3Add(at, {flat.x * gun.x - flat.z * aside, gun.y, flat.z * gun.x + flat.x * aside});
            const float s = e.warhead == Warhead::Bullet ? 0.16f : e.warhead == Warhead::Autocannon ? 0.24f : 0.5f;
            puff(muzzle, {0, 0, 0}, 0.08f, s * 1.5f, 0, {255, 214, 130, 255}, true);
            shine(Vector3Add(muzzle, {0, 0.1f, 0}), 0.7f + 3.2f * s, {3.4f * s + 0.6f, 2.0f * s + 0.35f, 0.8f * s + 0.1f}, 0.1f);
            for (int i = 0; i < 2; ++i) puff(Vector3Add(muzzle, Vector3Scale(dir, s * (0.3f + 0.35f * static_cast<float>(i)))), Vector3Scale(dir, 1.5f), 0.1f, s * (0.9f - 0.3f * static_cast<float>(i)), 0, {255, 178, 84, 255}, true);
            if (e.warhead == Warhead::Bullet) {
                to = Vector3Add(to, {rnd(-0.2f, 0.2f), rnd(-0.1f, 0.15f), rnd(-0.2f, 0.2f)});
                tracers_.push_back({muzzle, to, 0, 0.09f, 0.018f, {255, 220, 130, 230}});
            } else if (e.warhead != Warhead::Autocannon)
                for (int i = 0; i < 7; ++i) puff(muzzle, {dir.x * rnd(0.2f, 1.6f) + rnd(-0.2f, 0.2f), rnd(0, 0.4f), dir.z * rnd(0.2f, 1.6f) + rnd(-0.2f, 0.2f)}, rnd(0.5f, 1.3f), 0.2f, 0.5f, {186, 176, 160, 130}, false);
            break;
        }
        case EventType::Impact:
            if (e.high <= 1 && wet(e.pos)) {
                bool hit = false;
                for (const Unit& u : w.units()) hit = hit || (w.data()[u.type].floats() && distance(u.pos, e.pos) < w.data()[u.type].radius + 0.25f);
                at.y = 0.12f;
                if (e.warhead == Warhead::Bullet || e.warhead == Warhead::Autocannon) {
                    if (hit) puff(at, {0, 0.2f, 0}, 0.12f, 0.24f, 0, {255, 200, 110, 255}, true);
                    puff({at.x + rnd(-0.2f, 0.2f), 0.04f, at.z + rnd(-0.2f, 0.2f)}, {0, 0.9f, 0}, 0.45f, 0.08f, 0.25f, {240, 246, 250, 190}, false);
                    break;
                }
                const float size = e.warhead == Warhead::Torpedo ? 1.5f : e.warhead == Warhead::Bomb ? 1.4f : e.warhead == Warhead::Shell ? 0.95f : 0.6f;
                splash(e.pos, size);
                if (hit) burst(at, size * 0.62f, true, false);
                break;
            }
            at.y += e.high > 1 ? e.high + 0.2f : 0.15f;
            if (e.high > 1) {  // hits in the air leave no dust and no burnt ground
                if (e.warhead == Warhead::Bullet || e.warhead == Warhead::Autocannon) puff(at, {0, 0, 0}, 0.1f, 0.2f, 0, {255, 200, 110, 255}, true);
                else burst(at, 0.45f, true, false);
            } else if (e.warhead == Warhead::Bullet) puff(at, {rnd(-0.3f, 0.3f), 0.5f, rnd(-0.3f, 0.3f)}, 0.3f, 0.10f, 0.3f, {190, 165, 124, 150}, false);
            else if (e.warhead == Warhead::Autocannon) { puff(at, {0, 0.2f, 0}, 0.12f, 0.26f, 0, {255, 200, 110, 255}, true); puff(at, {rnd(-0.4f, 0.4f), 0.6f, rnd(-0.4f, 0.4f)}, 0.5f, 0.14f, 0.5f, {180, 156, 118, 140}, false); }
            else burst(at, e.warhead == Warhead::Bomb ? 1.45f : e.warhead == Warhead::Shell ? 0.95f : 0.5f, true);
            break;
        case EventType::UnitDied:
            at.y += e.high > 0.3f ? e.high + 0.2f : 0.2f;
            if (w.data().units[e.what].floats()) {
                const float half = w.data().units[e.what].radius;
                for (int i = 0; i < 3; ++i) burst(Vector3Add(at, {rnd(-0.5f, 0.5f) * half, 0, rnd(-0.5f, 0.5f) * half}), rnd(0.6f, 0.95f), true, false);
                splash(e.pos, 1.2f * half + 0.3f);
            } else if (static_cast<UnitType>(e.what) >= UnitType::Recon) burst(at, e.high > 0.3f ? 0.8f : 1.0f, true, e.high <= 0.3f);
            else for (int i = 0; i < 5; ++i) puff(at, {rnd(-0.5f, 0.5f), rnd(0.1f, 0.5f), rnd(-0.5f, 0.5f)}, 0.7f, 0.2f, 0.5f, {176, 152, 116, 130}, false);
            break;
        case EventType::Landed: splash(e.to + direction(rnd(0, 6.28f)) * 0.9f, 0.25f); break;
        case EventType::BuildingDestroyed:
            for (int i = 0; i < 6; ++i) burst(Vector3Add(at, {rnd(-0.5f, 0.5f) * e.size, rnd(0.1f, 0.9f), rnd(-0.5f, 0.5f) * e.size}), rnd(0.9f, 1.7f), true);
            break;
        case EventType::BuildingPlaced:
            for (int i = 0; i < 14; ++i) puff(Vector3Add(at, {rnd(-0.6f, 0.6f) * 2.5f, 0.1f, rnd(-0.6f, 0.6f) * 2.5f}), {rnd(-0.5f, 0.5f), rnd(0.1f, 0.4f), rnd(-0.5f, 0.5f)}, rnd(0.6f, 1.3f), 0.4f, 0.7f, {190, 166, 126, 110}, false);
            break;
        default: break;
        }
    }

    // Smoke from damage, chimneys and wheels; ten times a second is plenty.
    if (w.now() % 2 || (distance_ > 90 && !watching_)) return;
    for (const Unit& u : w.units()) {
        if (!u.alive || w.data()[u.type].armor == Armor::Infantry || (!all && !w.sees(me, u))) continue;
        const Vector3 at{u.pos.x, unitHeight(u, 1), u.pos.y};
        if (!noted(at, 1)) continue;
        const Vec2 back = direction(u.heading) * -0.5f;
        if (w.data()[u.type].flies()) {
            if (w.data()[u.type].hovers() && u.flight != Flight::Parked && u.alt < 1.4f)  // the rotor blows the sand away
                for (int i = 0; i < 4; ++i) {
                    const Vec2 d = direction(rnd(0, 6.28f));
                    puff({u.pos.x + d.x * 0.4f, at.y - u.alt + 0.08f, u.pos.y + d.y * 0.4f}, {d.x * 1.5f, 0.12f, d.y * 1.5f}, rnd(0.6f, 1.1f), 0.2f, 0.6f, {204, 178, 134, 90}, false);
                }
            if (u.flight == Flight::Landing && !u.aloft() && !w.data()[u.type].hovers()) for (int i = 0; i < 2; ++i) puff({at.x, at.y + 0.05f, at.z}, {rnd(-0.2f, 0.2f), 0.2f, rnd(-0.2f, 0.2f)}, 0.8f, 0.12f, 0.5f, {200, 198, 194, 120}, false);
        } else if (w.data()[u.type].floats()) {
            const UnitDef& d = w.data()[u.type];
            const Pose& pose = after_[(u.id & 0xFFFF) - 1u];
            const Vec2 ahead = direction(u.heading), side{-ahead.y, ahead.x};
            const float way = u.speed / d.speed;
            if (way > 0.35f && pose.y > -0.1f)  // spray at the bow
                for (float s : {-1.0f, 1.0f}) {
                    const Vec2 p = u.pos + ahead * d.radius * rnd(0.72f, 0.92f) + side * s * d.radius * 0.07f;
                    puff({p.x, 0.035f, p.y}, {ahead.x * u.speed * 0.4f + side.x * s * 0.35f, 0.2f * way, ahead.y * u.speed * 0.4f + side.y * s * 0.35f}, rnd(0.4f, 0.7f), 0.05f + 0.05f * way, 0.16f, {240, 246, 250, static_cast<unsigned char>(70 + 90 * way)}, false);
                }
            if (rnd() < 0.25f + 0.35f * way)
                for (const Vent& vent : models_.unit(u.type, u.level).vents) {
                    const Vec2 p = u.pos + ahead * vent.at.x;
                    puff({p.x, vent.at.y, p.y}, {rnd(0.2f, 0.35f), rnd(0.25f, 0.4f), rnd(-0.1f, 0)}, rnd(1.0f, 1.8f), 0.07f, 0.2f, smokeTone(rnd(120, 160), 46), false);
                }
        } else if (w.pumping(u)) {  // the engine under load
            if (rnd() < 0.4f)
                for (const Vent& vent : models_.unit(u.type, u.level).vents) {
                    const Vec2 ahead = direction(u.heading), p = u.pos + ahead * vent.at.x + Vec2{-ahead.y, ahead.x} * vent.at.z;
                    puff({p.x, at.y + vent.at.y, p.y}, {rnd(0.15f, 0.3f), rnd(0.35f, 0.55f), rnd(-0.06f, 0.04f)}, rnd(0.9f, 1.5f), 0.05f, 0.18f, smokeTone(rnd(86, 128), 92), false);
                }
        } else if (u.moving) {  // the dust depends on the ground and on the weight: a cloud behind a tank in sand, hardly any on a road
            const int cell = map_->index(u.pos);
            const Terrain on = map_->terrain(cell);
            const bool heavy = w.data()[u.type].move == MoveClass::Tracked;
            const float much = map_->road(cell) ? 0.10f : on == Terrain::Sand ? 1.0f : on == Terrain::Plain ? 0.75f : 0.42f, big = heavy ? 1.3f : 0.95f;
            const Color tone = on == Terrain::Sand ? Color{214, 180, 126, 0} : on == Terrain::Plain ? Color{198, 172, 128, 0} : Color{168, 152, 128, 0};
            for (float s : {-0.14f, 0.14f})
                if (rnd() < much * 0.5f)
                    puff({at.x + back.x - back.y * 2 * s + rnd(-0.07f, 0.07f), at.y + 0.06f, at.z + back.y + back.x * 2 * s + rnd(-0.07f, 0.07f)}, {back.x * 0.5f + rnd(0.02f, 0.14f), rnd(0.12f, 0.24f), back.y * 0.5f}, rnd(0.8f, 1.7f) * big, 0.15f * big, 0.52f * big,
                         {tone.r, tone.g, tone.b, static_cast<unsigned char>(50 + 34 * much)}, false);
        }
        if (u.hp < w.def(u).hp * 0.4f && rnd() < 0.6f) puff({at.x, at.y + (u.aloft() ? 0.2f : 0.4f), at.z}, {rnd(0.28f, 0.52f), 0.8f, rnd(-0.18f, 0.02f)}, 1.6f, 0.13f, 0.32f, smokeTone(rnd(74, 122), 105), false);
    }
    for (const Wreck& k : wrecks_)
        if (!k.falling && k.age < (w.data()[k.type].floats() ? 8.5f : 22.0f) && noted({k.pos.x, ground(k.pos), k.pos.y}, 2)) {
            if (rnd() < 0.7f) puff({k.pos.x + rnd(-0.12f, 0.12f), ground(k.pos) + 0.4f, k.pos.y + rnd(-0.12f, 0.12f)}, {rnd(0.34f, 0.60f), rnd(0.7f, 1.1f), rnd(-0.20f, 0.02f)}, 3.4f, 0.22f, 0.36f, smokeTone(rnd(52, 104), 150), false);
            if (k.age < 9) shine({k.pos.x, ground(k.pos) + 0.45f, k.pos.y}, 1.9f, Vector3Scale({1.9f, 0.85f, 0.25f}, rnd(0.6f, 1.2f)), 0.22f);
            if (k.age < 9) for (int i = 0; i < 2; ++i) puff({k.pos.x + rnd(-0.22f, 0.22f), ground(k.pos) + 0.3f, k.pos.y + rnd(-0.22f, 0.22f)}, {0.05f, rnd(0.5f, 0.9f), 0}, 0.4f, 0.3f, -0.3f, {255, static_cast<unsigned char>(rnd(110, 170)), 46, 220}, true);
        }
    for (const Building& b : w.buildings()) {
        if (!b.alive || !b.done() || (!all && !w.sees(me, b))) continue;
        const Vector3 at{b.pos.x, ground(b.pos), b.pos.y};
        if (!noted(at, 3)) continue;
        for (const Vent& vent : models_.buildings[static_cast<size_t>(b.type)].vents) {
            const Vector3 p = Vector3Add(at, vent.at);
            if (vent.kind == Vent::Steam && rnd() < 0.45f) puff(p, {rnd(0.16f, 0.34f), rnd(0.42f, 0.62f), rnd(-0.08f, 0.04f)}, rnd(1.8f, 2.8f), rnd(0.32f, 0.42f), 0.17f, {255, 255, 255, 88}, false);
            if (vent.kind == Vent::Smoke && !b.queue.empty() && rnd() < 0.5f) puff(p, {rnd(0.2f, 0.4f), rnd(0.5f, 0.7f), rnd(-0.08f, 0.04f)}, 2.6f, 0.12f, 0.30f, smokeTone(rnd(110, 150), 80), false);
            if (vent.kind == Vent::Flame) {
                for (int i = 0; i < 3; ++i) puff(p, {rnd(0.05f, 0.22f), rnd(0.5f, 1.1f), rnd(-0.05f, 0.05f)}, rnd(0.22f, 0.42f), 0.15f, -0.12f, {255, static_cast<unsigned char>(rnd(110, 180)), 50, 235}, true);
                puff(p, {0, 0.1f, 0}, 0.16f, 0.5f, 0, {255, 150, 60, 46}, true);
                shine(p, 2.4f, Vector3Scale({1.7f, 0.8f, 0.25f}, rnd(0.7f, 1.2f)), 0.22f);
                if (rnd() < 0.3f) puff({p.x + 0.08f, p.y + 0.3f, p.z}, {0.3f, 0.6f, 0.06f}, 2.2f, 0.12f, 0.35f, {60, 56, 54, 80}, false);
            }
        }
        const float hp = b.hp / w.def(b).hp;
        // This pass runs every other tick. Offset work by building to avoid synchronized bursts.
        const auto phase = w.now() / 2 + b.id;
        const Vector3 vent = Vector3Add(at, {0.38f, 0.86f, 0.32f});
        const bool welding = ((!b.queue.empty() && !b.upgrading()) || (ceremony > 0 && b.owner == me)) && phase % 12 < 2;
        const bool shortCircuit = hp < 0.75f && phase % 8 == 0;
        if ((welding || shortCircuit) && sparks_.size() < 1200) {
            for (int i = 0; i < 3; ++i)
                sparks_.push_back({vent, {rnd(-1.1f, 1.1f), rnd(0.6f, 1.7f), rnd(-1.1f, 1.1f)}, 0, 0.32f});
            shine(vent, 1.2f, welding ? Vector3{0.45f, 0.8f, 1.6f} : Vector3{1.4f, 0.6f, 0.1f}, 0.12f);
        }
        if (hp >= 1) continue;
        if (hp >= 0.75f) {
            if (phase % 20 == 0) puff(vent, {0.12f, 0.45f, 0}, 1.1f, 0.09f, 0.12f, smokeTone(132, 65), false);
            continue;
        }
        if (hp >= 0.5f && phase % 4) continue;
        const bool critical = hp < 0.25f;
        const Vector3 p = Vector3Add(at, {rnd(-0.6f, 0.6f), 0.7f, rnd(-0.6f, 0.6f)});
        puff(p, {rnd(0.3f, 0.55f), rnd(0.7f, 1.1f), rnd(-0.18f, 0.02f)}, 2.6f,
             critical ? 0.48f : 0.29f, 0.45f, smokeTone(critical ? 55 : 94, critical ? 170 : 120), false);
        if (hp < 0.5f) {
            shine(p, critical ? 2.6f : 1.8f, {1.8f, 0.8f, 0.25f}, 0.22f);
            puff(p, {0, 0.85f, 0}, 0.5f, critical ? 0.68f : 0.4f, -0.38f, {255, 140, 50, 220}, true);
            if (critical && phase % 6 == 0) shine(vent, 3.1f, {2.5f, 0.04f, 0.02f}, 0.28f);
        }
    }
}

bool Renderer::noted(Vector3 c, float r) const {
    if (distance_ <= 130 && inView(c, r)) return true;
    return watching_ && std::all_of(watched_.begin(), watched_.end(), [&](const Plane& p) { return Vector3DotProduct(p.n, c) + p.d > -r; });
}

bool Renderer::glance(const World& w, const CameraRig& rig, float alpha, PlayerId me, bool all, int width, int height, const std::function<void()>& marks) {
    if (glance_.texture.width != width || glance_.texture.height != height) {
        if (glance_.id) UnloadRenderTexture(glance_);
        glance_ = LoadRenderTexture(width, height);
        SetTextureFilter(glance_.texture, TEXTURE_FILTER_BILINEAR);
    }
    if (!glance_.id || (rich_ && !little_.opened() && !little_.open())) return false;
    prepare(w, rig, alpha, me, all, static_cast<float>(width) / static_cast<float>(height), rich_);
    watched_ = planes_;
    watching_ = still_ = true;
    developed_ = rich_ && little_.begin(width, height);
    if (!developed_) { BeginTextureMode(glance_); ClearBackground({9, 13, 19, 255}); }
    solids(rig, little_);
    marks();
    const size_t shots = tracers_.size();
    loose(w, alpha, 0);
    tracers_.resize(shots);
    still_ = false;
    if (developed_) { little_.end(&glance_); BeginTextureMode(glance_); }  // the pair sets the window up again
    EndTextureMode();
    return true;
}

// Everything without a solid surface; closes the 3D mode.
void Renderer::loose(const World& w, float alpha, float dt) {
    for (Batch& b : batches_) b.at.clear();
    const auto pivot = [&](const Projectile& p) {  // guns and launchers of ships sit far from the middle
        const Unit* u = w.unit(p.source);
        return u && w.data()[u->type].floats() ? direction(u->heading) * models_.unit(u->type, u->level).headX : Vec2{};
    };
    for (const Projectile& p : w.projectiles()) {
        if (p.duration <= 0) continue;
        const float t = std::clamp((p.t + alpha * kDt) / p.duration, 0.0f, 1.0f);
        const auto at = [&](float k) {
            const Vec2 q = p.from + (p.to - p.from) * k + pivot(p) * (1 - k);
            if (p.weapon.warhead == Warhead::Torpedo) return Vector3{q.x, 0.004f, q.y};
            const Building* post = w.building(p.source);
            const Unit* goal = w.unit(p.target);
            const float a = ground(p.from) + (p.high > 1 ? p.high + 0.12f : post ? models_.buildings[static_cast<size_t>(post->type)].muzzle.y : 0.4f);
            const float b = goal && goal->aloft() ? unitHeight(*goal, alpha) + 0.2f : ground(p.to) + (p.low > 1 ? p.low + 0.2f : 0.2f);
            const float lift = p.weapon.warhead == Warhead::Bomb ? 0 : p.arc ? distance(p.from, p.to) * 0.9f * k * (1 - k) : post && p.weapon.warhead == Warhead::AntiAir ? 2.6f * k * (1 - k) : p.weapon.warhead == Warhead::SeaMissile ? 1.5f * k * (1 - k) : 0;
            return Vector3{q.x, (p.weapon.warhead == Warhead::Bomb ? mix(a, b, k * k) : mix(a, b, k)) + lift, q.y};
        };
        const Vector3 pos = at(t);
        if (!all_ && w.vision(me_, {pos.x, pos.z}) != 2) continue;
        if (!inView(pos, 1)) continue;
        const Vector3 dir = Vector3Normalize(Vector3Subtract(at(std::min(1.0f, t + 0.02f)), at(std::max(0.0f, t - 0.02f))));
        const bool guided = p.weapon.warhead == Warhead::Missile || p.weapon.warhead == Warhead::AntiAir || p.weapon.warhead == Warhead::SeaMissile;
        if (p.weapon.warhead == Warhead::Torpedo) {  // runs just under the surface: a line of bubbles
            add(models_.torpedo, p.owner, basis(pos, dir, {0, 1, 0}, 1.25f), {});
            const float was = std::max(0.0f, t - dt / p.duration);
            const int n = std::clamp(static_cast<int>(Vector3Distance(at(was), pos) / 0.1f), 1, 5);
            for (int i = 0; i < n; ++i) { const Vector3 q = at(mix(was, t, static_cast<float>(i) / static_cast<float>(n))); puff({q.x + rnd(-0.03f, 0.03f), 0.03f, q.z + rnd(-0.03f, 0.03f)}, {-0.42f * 0.6f, -0.1f, 0.07f}, rnd(1.2f, 1.9f), 0.08f, 0.07f, {236, 244, 248, 130}, false); }
            continue;
        }
        if (guided || p.weapon.warhead == Warhead::Shell || p.weapon.warhead == Warhead::Bomb) {
            const Vector3 up = Vector3Normalize(Vector3CrossProduct(Vector3CrossProduct(dir, {0, 1, 0}), dir));
            const bool big = w.building(p.source) && p.weapon.warhead == Warhead::AntiAir;
            add(guided ? models_.missile : p.weapon.warhead == Warhead::Bomb ? models_.bomb : models_.shell, p.owner, basis(pos, dir, up, big ? 2.1f : 1.2f), {});
            if (guided) {
                const float was = std::max(0.0f, t - dt / p.duration);  // smoke all along the way since the last picture
                const int n = std::clamp(static_cast<int>(Vector3Distance(at(was), pos) / 0.12f), 1, 5);
                for (int i = 0; i < n; ++i) puff(at(mix(was, t, static_cast<float>(i) / static_cast<float>(n))), {0, 0.05f, 0}, big ? 1.7f : 0.9f, big ? 0.16f : 0.10f, big ? 0.22f : 0.25f, {224, 222, 218, 130}, false);
                puff(Vector3Subtract(pos, Vector3Scale(dir, 0.12f)), {0, 0, 0}, 0.05f, 0.24f, 0, {255, 190, 100, 255}, true);
            }
        } else
            tracers_.push_back({Vector3Subtract(pos, Vector3Scale(dir, p.weapon.warhead == Warhead::Cannon ? 0.9f : 0.5f)), pos, 0, 0.001f, p.weapon.warhead == Warhead::Cannon ? 0.05f : 0.03f, {255, 206, 120, 255}});
    }
    flush();

    // Flames of the jets, smoke of falling aircraft
    if (distance_ < 78)
        for (const Unit& u : w.units()) {
            if (!u.alive || !w.data()[u.type].flies() || w.data()[u.type].hovers() || u.speed < 2.5f || u.flight == Flight::Landing || u.flight == Flight::Rollout || (!all_ && !w.sees(me_, u))) continue;
            const Vec2 q = unitPos(u, alpha), f = direction(u.heading), aside{-f.y, f.x};
            const Vector3 c{q.x, unitHeight(u, alpha) + 0.19f, q.y};
            if (!inView(c, 1)) continue;
            const float hot = u.flight == Flight::TakeOff || u.alt < 3 ? 1.0f : 0.55f;
            for (float s : {-0.052f, 0.052f}) for (int i = 0; i < 3; ++i) {
                const float back = 0.62f + 0.07f * static_cast<float>(i) * hot;
                puff({c.x - f.x * back + aside.x * s, c.y, c.z - f.y * back + aside.y * s}, {0, 0, 0}, 0.03f, (0.13f - 0.03f * static_cast<float>(i)) * (0.6f + 0.5f * hot), 0, i ? Color{255, 150, 70, 200} : Color{190, 200, 255, 230}, true);
            }
        }
    for (Wreck& k : wrecks_) {
        if (!k.falling) continue;
        k.rise -= 5.5f * dt;
        k.y += k.rise * dt;
        k.pos = k.pos + k.speed * dt;
        k.roll += (w.data()[k.type].hovers() ? 0.8f : 2.1f) * dt;
        k.pitch = std::max(-0.9f, k.pitch - 0.55f * dt);
        if (w.data()[k.type].hovers()) k.heading += 4.5f * dt;
        const Vector3 at{k.pos.x, k.y + 0.2f, k.pos.y};
        if (inView(at, 1)) {
            puff(at, {rnd(-0.1f, 0.1f), 0.2f, rnd(-0.1f, 0.1f)}, 2.2f, 0.2f, 0.4f, smokeTone(rnd(48, 90), 160), false);
            puff(at, {0, 0.1f, 0}, 0.25f, 0.24f, -0.3f, {255, static_cast<unsigned char>(rnd(120, 180)), 50, 230}, true);
        }
        if (k.y > ground(k.pos)) continue;
        k.falling = false;
        k.age = 0;
        k.roll = 0.32f;
        k.pitch = -0.06f;
        crashes.push_back(k.pos);
        if (inView(at, 3)) burst({k.pos.x, ground(k.pos) + 0.15f, k.pos.y}, 1.3f, true);
    }

    const Vector3 look = Vector3Normalize(Vector3Subtract(camera_.target, camera_.position));
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(look, camera_.up)), up = Vector3CrossProduct(right, look);
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    rlDisableDepthMask();
    // Only the enhanced level listens to this: how softly things meet the ground, and 1 lit by the sun or more for their own light.
    const auto way = [](float soft, float light) { rlNormal3f(soft, light, 1); };
    for (const bool glow : {false, true}) {
        BeginBlendMode(glow ? BLEND_ADDITIVE : BLEND_ALPHA);
        way(0, 1);
        rlSetTexture(dot_.id);
        rlBegin(RL_QUADS);
        if (!glow && distance_ < 130) {  // foam and shadows lying on the water
            const auto lay = [&](Vec2 c, Vec2 ax, Vec2 ay, Color k, int look, float y = 0.03f) {
                const float tx = look % 2 ? 0.5f : 0, ty = look / 2 ? 0.5f : 0;
                rlColor4ub(k.r, k.g, k.b, k.a);
                const auto corner = [&](float a, float b) { rlTexCoord2f(tx + 0.004f + (a * 0.5f + 0.5f) * 0.492f, ty + 0.004f + (b * 0.5f + 0.5f) * 0.492f); rlVertex3f(c.x + ax.x * a + ay.x * b, y, c.y + ax.y * a + ay.y * b); };
                corner(-1, -1); corner(-1, 1); corner(1, 1); corner(1, -1);
            };
            for (const Wake& k : wakes_)
                for (const WakePoint& p : k.points) {
                    if (!wet(p.at)) continue;
                    const Vec2 ax = direction(p.turn), ay{-ax.y, ax.x};
                    const float wash = k.beam * 1.5f + 0.055f * p.age, fade = 1 - p.age / 5.5f;
                    lay(p.at, ax * wash, ay * wash, {236, 244, 248, static_cast<unsigned char>(105 * p.force * fade * fade)}, 1 + static_cast<int>(p.turn * 10) % 3);
                    if (p.age > 3.2f) continue;
                    const float arm = k.beam * 1.2f + 0.34f * p.age * p.force, thin = 0.045f + 0.03f * p.age, soft = 1 - p.age / 3.2f;
                    for (float s : {-1.0f, 1.0f}) lay(p.at + p.aside * (s * arm), ax * thin, ay * thin, {236, 244, 248, static_cast<unsigned char>(110 * p.force * soft)}, 1 + static_cast<int>(p.turn * 7) % 3);
                }
            for (const Unit& u : w.units()) {
                if (!u.alive || !w.data()[u.type].floats() || (!all_ && !w.sees(me_, u))) continue;
                const Vec2 q = unitPos(u, alpha), f = direction(after_[(u.id & 0xFFFF) - 1u].heading), side{-f.y, f.x};
                if (!inView({q.x, 0, q.y}, 1.5f)) continue;
                const float r = w.data()[u.type].radius, deep = -after_[(u.id & 0xFFFF) - 1u].y;
                if (deep > 0.02f) for (int i = 0; i < 3; ++i) lay(q - f * 0.03f, f * (r * 1.3f), side * 0.2f, {4, 16, 24, static_cast<unsigned char>(std::min(1.0f, deep * 6) * 175)}, 0, 0.012f);  // a dark hull below
                else lay(q, f * (r * 1.32f), side * (r * 0.17f + 0.13f), {226, 238, 244, 80}, 1 + static_cast<int>(u.id) % 3);
            }
            for (const Scorch& b : scorches_) {
                if (!b.foam) continue;
                const Vec2 ax = direction(b.turn), ay{-ax.y, ax.x};
                const float wide = b.size * (0.35f + 0.16f * b.age);
                lay(b.pos, ax * wide, ay * wide, {240, 246, 250, static_cast<unsigned char>(210 * std::clamp(1 - b.age / 5, 0.0f, 1.0f))}, 1 + static_cast<int>(b.turn * 10) % 3);
            }
        }
        if (!glow)  // burnt ground: a dark billow laid over the terrain
            for (const Scorch& b : scorches_) {
                if (b.foam || !inView({b.pos.x, ground(b.pos), b.pos.y}, b.size)) continue;
                constexpr int kGrid = 5;
                const Vec2 ax = direction(b.turn), ay{-ax.y, ax.x};
                const float seen = std::clamp((kScorchLife - b.age) / 40, 0.0f, 1.0f) * std::min(1.0f, b.age * 6);
                // Earth thrown out all around, then what is burnt, then the hole in the middle.
                struct Coat { float wide, lift; Color tone; int look; };
                for (const Coat& k : {Coat{1.55f, 0.030f, {122, 92, 62, 105}, 1}, Coat{1.0f, 0.035f, {24, 20, 17, 200}, 3}, Coat{0.42f, 0.040f, {10, 8, 7, 190}, 0}}) {
                    rlColor4ub(k.tone.r, k.tone.g, k.tone.b, static_cast<unsigned char>(static_cast<float>(k.tone.a) * seen));
                    const auto spot = [&](int i, int j) {
                        const float u = static_cast<float>(i) / kGrid, v = static_cast<float>(j) / kGrid;
                        const Vec2 q = b.pos + ax * ((u - 0.5f) * b.size * k.wide) + ay * ((v - 0.5f) * b.size * k.wide);
                        rlTexCoord2f((k.look % 2 ? 0.5f : 0.0f) + 0.004f + 0.492f * u, (k.look / 2 ? 0.5f : 0.0f) + 0.004f + 0.492f * v);
                        rlVertex3f(q.x, ground(q) + k.lift, q.y);
                    };
                    for (int i = 0; i < kGrid; ++i) for (int j = 0; j < kGrid; ++j) { spot(i, j); spot(i, j + 1); spot(i + 1, j + 1); spot(i + 1, j); }
                }
            }
        for (const Particle& p : particles_) {
            if (p.glow != glow) continue;
            const float k = p.age / p.life, s = std::max(0.01f, p.size + p.grow * p.age);
            way(s * 0.35f, !glow ? 1.0f : p.look ? 1.5f + 2.2f * (1 - k) * (1 - k) : 3.6f);  // flames cool down
            const auto pale = [&](unsigned char c) { return glow ? c : static_cast<unsigned char>(static_cast<float>(c) + (178 - static_cast<float>(c)) * 0.35f * k); };
            rlColor4ub(pale(p.color.r), pale(p.color.g), pale(p.color.b), static_cast<unsigned char>(static_cast<float>(p.color.a) * (1 - k) * (glow ? 1 : 1.1f - 0.7f * k) * std::min(1.0f, 0.3f + k * 8)));
            const float ca = std::cos(p.turn) * s, sa = std::sin(p.turn) * s, tx = p.look % 2 ? 0.5f : 0, ty = p.look / 2 ? 0.5f : 0;
            const Vector3 r = Vector3Add(Vector3Scale(right, ca), Vector3Scale(up, sa)), u = Vector3Subtract(Vector3Scale(up, ca), Vector3Scale(right, sa));
            const auto corner = [&](float a, float b, float tu, float tv) {
                rlTexCoord2f(tx + 0.004f + tu * 0.492f, ty + 0.004f + tv * 0.492f);
                rlVertex3f(p.pos.x + r.x * a + u.x * b, p.pos.y + r.y * a + u.y * b, p.pos.z + r.z * a + u.z * b);
            };
            corner(-0.5f, 0.5f, 0, 0); corner(-0.5f, -0.5f, 0, 1); corner(0.5f, -0.5f, 1, 1); corner(0.5f, 0.5f, 1, 0);
        }
        rlEnd();
        rlSetTexture(0);
        if (!glow) {  // vapour trails and rotor blur
            rlBegin(RL_QUADS);
            way(0, 0);
            for (const Trail& t : trails_)
                for (size_t side = 0; side < 2; ++side)
                    for (size_t i = 0; i + 1 < t.tips.size(); ++i) {
                        const Vector3 p = t.tips[i][side], q = t.tips[i + 1][side];
                        const Vector3 s = Vector3Scale(Vector3Normalize(Vector3CrossProduct(Vector3Subtract(q, p), look)), 0.018f * std::max(1.0f, distance_ / 30));
                        const float n = static_cast<float>(t.tips.size()), a0 = static_cast<float>(i) / n, a1 = static_cast<float>(i + 1) / n;
                        rlColor4ub(240, 244, 248, static_cast<unsigned char>(150 * t.strength * a0 * a0));
                        rlVertex3f(p.x + s.x, p.y + s.y, p.z + s.z);
                        rlVertex3f(p.x - s.x, p.y - s.y, p.z - s.z);
                        rlColor4ub(240, 244, 248, static_cast<unsigned char>(150 * t.strength * a1 * a1));
                        rlVertex3f(q.x - s.x, q.y - s.y, q.z - s.z);
                        rlVertex3f(q.x + s.x, q.y + s.y, q.z + s.z);
                    }
            for (const Disc& d : discs_) {
                const Vector3 u = Vector3Normalize(Vector3CrossProduct(d.up, {0, 0, 1})), v = Vector3CrossProduct(d.up, u);
                const auto rim = [&](int i, float r) { const float a = 2 * kPi * static_cast<float>(i) / 28; const Vector3 q = Vector3Add(d.at, Vector3Add(Vector3Scale(u, std::cos(a) * r), Vector3Scale(v, std::sin(a) * r))); rlVertex3f(q.x, q.y, q.z); };
                const unsigned char dim = static_cast<unsigned char>(46 * d.strength), edge = static_cast<unsigned char>(80 * d.strength);
                for (int i = 0; i < 28; ++i) {
                    rlColor4ub(30, 30, 32, static_cast<unsigned char>(dim / 2)); rim(i, 0.06f); rim(i + 1, 0.06f);
                    rlColor4ub(30, 30, 32, dim); rim(i + 1, d.radius * 0.93f); rim(i, d.radius * 0.93f);
                    rlColor4ub(196, 160, 70, edge); rim(i, d.radius * 0.93f); rim(i + 1, d.radius * 0.93f); rim(i + 1, d.radius); rim(i, d.radius);
                }
            }
            rlEnd();
        }
        if (glow) {
            rlBegin(RL_QUADS);
            way(0, 6);
            for (const Tracer& t : tracers_) {
                const Vector3 d = Vector3Subtract(t.to, t.from);
                const Vector3 s = Vector3Scale(Vector3Normalize(Vector3CrossProduct(d, look)), t.width * std::max(1.0f, distance_ / 28));
                rlColor4ub(t.color.r, t.color.g, t.color.b, 40);
                rlVertex3f(t.from.x + s.x, t.from.y + s.y, t.from.z + s.z);
                rlVertex3f(t.from.x - s.x, t.from.y - s.y, t.from.z - s.z);
                rlColor4ub(t.color.r, t.color.g, t.color.b, t.color.a);
                rlVertex3f(t.to.x - s.x, t.to.y - s.y, t.to.z - s.z);
                rlVertex3f(t.to.x + s.x, t.to.y + s.y, t.to.z + s.z);
            }
            for (const Spark& p : sparks_) {
                const Vector3 d = Vector3Scale(p.vel, 0.035f), s = Vector3Scale(Vector3Normalize(Vector3CrossProduct(d, look)), 0.016f * std::max(1.0f, distance_ / 28));
                const unsigned char a = static_cast<unsigned char>(255 * (1 - p.age / p.life));
                rlColor4ub(255, 150, 60, 0);
                rlVertex3f(p.pos.x - d.x + s.x, p.pos.y - d.y + s.y, p.pos.z - d.z + s.z);
                rlVertex3f(p.pos.x - d.x - s.x, p.pos.y - d.y - s.y, p.pos.z - d.z - s.z);
                rlColor4ub(255, 214, 130, a);
                rlVertex3f(p.pos.x - s.x, p.pos.y - s.y, p.pos.z - s.z);
                rlVertex3f(p.pos.x + s.x, p.pos.y + s.y, p.pos.z + s.z);
            }
            rlEnd();
        }
        EndBlendMode();
    }
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
    rlNormal3f(0, 0, 1);
    if (developed_) EndShaderMode();
    EndMode3D();
}

void Renderer::end(const World& w, float alpha, float dt) {
    loose(w, alpha, dt);
    if (developed_) picture_.end();
    if (shrunk_) {
        EndTextureMode();
        rlDisableColorBlend();  // smoke leaves holes in the picture's own transparency
        const Texture2D& t = small_.texture;
        DrawTexturePro(t, {0, 0, static_cast<float>(t.width), -static_cast<float>(t.height)}, {0, 0, static_cast<float>(GetScreenWidth()), static_cast<float>(GetScreenHeight())}, {0, 0}, 0, WHITE);
        rlDrawRenderBatchActive();
        rlEnableColorBlend();
    }

    for (Spark& p : sparks_) { p.age += dt; p.vel.y -= 7 * dt; p.pos = Vector3Add(p.pos, Vector3Scale(p.vel, dt)); if (p.pos.y < ground({p.pos.x, p.pos.z})) p.age = p.life; }
    for (Scorch& b : scorches_) b.age += dt;
    for (Lamp& l : lamps_) l.age += dt;
    std::erase_if(lamps_, [](const Lamp& l) { return l.age >= l.life; });
    for (Rut& r : ruts_) { for (RutPoint& p : r.points) p.age += dt; std::erase_if(r.points, [](const RutPoint& p) { return p.age >= kRutLife; }); }
    std::erase_if(ruts_, [](const Rut& r) { return r.points.empty(); });
    std::erase_if(sparks_, [](const Spark& p) { return p.age >= p.life; });
    std::erase_if(scorches_, [](const Scorch& b) { return b.age >= (b.foam ? 5 : kScorchLife); });
    for (Wake& k : wakes_) { for (WakePoint& p : k.points) p.age += dt; std::erase_if(k.points, [](const WakePoint& p) { return p.age >= 5.4f; }); }
    std::erase_if(wakes_, [](const Wake& k) { return k.points.empty(); });
    for (Particle& p : particles_) { p.age += dt; p.turn += p.spin * dt; p.pos = Vector3Add(p.pos, Vector3Scale(p.vel, dt)); const float slow = std::min(0.9f, dt * 1.6f);  // smoke ends up moving with the wind, fire simply stops
        p.vel = Vector3Add(Vector3Scale(p.vel, 1 - slow), p.glow ? Vector3{0, 0, 0} : Vector3Scale({0.42f, 0.22f, -0.12f}, slow)); }
    for (Tracer& t : tracers_) t.age += dt;
    for (Wreck& k : wrecks_) k.age += dt;
    std::erase_if(particles_, [](const Particle& p) { return p.age >= p.life; });
    std::erase_if(tracers_, [](const Tracer& t) { return t.age >= t.life; });
    std::erase_if(wrecks_, [&](const Wreck& k) { return k.age > (w.data()[k.type].floats() ? 13.0f : 30.0f); });
}
