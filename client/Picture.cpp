#include "Picture.h"
#include <algorithm>
#include <cmath>
#include <string>
#include "Gl.h"
#include "Shaders.h"
#include "rlgl.h"

namespace {
constexpr int kSamples = 4;
Shader screen(const char* fs, bool many = false) {
    Shader s = LoadShaderFromMemory((glslStart(many) + kScreenVs).c_str(), (glslStart(many) + fs).c_str());
    const char* names[] = {"map0", "map1"};
    for (int i = 0; i < 2; ++i) if (const int at = GetShaderLocation(s, names[i]); at >= 0) SetShaderValue(s, at, &i, SHADER_UNIFORM_INT);
    return s;
}
void set(const Shader& s, const char* name, std::array<float, 4> v) { SetShaderValue(s, GetShaderLocation(s, name), v.data(), SHADER_UNIFORM_VEC4); }
}  // namespace

bool Picture::open() {
    if (!gl::api().whole) return false;
    far_ = screen(kFarFs, true);
    corners_ = screen(kCornersFs);
    soften_ = screen(kSoftenFs);
    darken_ = screen(kDarkenFs);
    shrink_ = screen(kShrinkFs);
    grow_ = screen(kGrowFs);
    film_ = screen(kFilmFs);
    for (const Shader& s : {far_, corners_, soften_, darken_, shrink_, grow_, film_}) if (!IsShaderValid(s) || s.id == rlGetShaderIdDefault()) { close(); return false; }
    if (!size(256, 144)) { close(); return false; }  // some chips cannot draw into such buffers
    return true;
}

void Picture::close() {
    unsize();
    for (Shader* s : {&far_, &corners_, &soften_, &darken_, &shrink_, &grow_, &film_}) { if (s->id && s->id != rlGetShaderIdDefault()) UnloadShader(*s); *s = {}; }
}

bool Picture::make(Target& t, int width, int height, unsigned format, unsigned kind) {
    const gl::Api& g = gl::api();
    t.width = std::max(1, width);
    t.height = std::max(1, height);
    g.genTextures(1, &t.texture);
    g.bindTexture(gl::kTexture2D, t.texture);
    g.texImage2D(gl::kTexture2D, 0, static_cast<int>(format), t.width, t.height, 0, kind, format == gl::kR8 ? gl::kByte : gl::kFloat, nullptr);
    for (unsigned k : {gl::kMinFilter, gl::kMagFilter}) g.texParameteri(gl::kTexture2D, k, static_cast<int>(gl::kLinear));
    for (unsigned k : {gl::kWrapS, gl::kWrapT}) g.texParameteri(gl::kTexture2D, k, static_cast<int>(gl::kClamp));
    g.bindTexture(gl::kTexture2D, 0);
    g.genFramebuffers(1, &t.buffer);
    g.bindFramebuffer(gl::kFramebuffer, t.buffer);
    g.framebufferTexture2D(gl::kFramebuffer, gl::kColour0, gl::kTexture2D, t.texture, 0);
    return g.checkFramebufferStatus(gl::kFramebuffer) == gl::kComplete;
}

void Picture::drop(Target& t) {
    if (t.buffer) gl::api().deleteFramebuffers(1, &t.buffer);
    if (t.texture) gl::api().deleteTextures(1, &t.texture);
    t = {};
}

void Picture::unsize() {
    if (!gl::api().whole) return;
    for (Target* t : {&flat_, &distance_, &corner_, &corner2_}) drop(*t);
    for (Target& t : glow_) drop(t);
    if (stage_.id) gl::api().deleteFramebuffers(1, &stage_.id);
    if (depths_) gl::api().deleteTextures(1, &depths_);
    if (colours_) gl::api().deleteRenderbuffers(1, &colours_);
    colours_ = depths_ = 0;
    stage_ = {};
}

bool Picture::size(int width, int height) {
    unsize();
    const gl::Api& g = gl::api();
    bool ok = make(flat_, width, height, gl::kR11G11B10F, gl::kRgb);
    g.genFramebuffers(1, &stage_.id);
    g.bindFramebuffer(gl::kFramebuffer, stage_.id);
    g.genRenderbuffers(1, &colours_);
    g.bindRenderbuffer(gl::kRenderbuffer, colours_);
    g.renderbufferStorageMultisample(gl::kRenderbuffer, kSamples, gl::kR11G11B10F, width, height);
    g.bindRenderbuffer(gl::kRenderbuffer, 0);
    g.framebufferRenderbuffer(gl::kFramebuffer, gl::kColour0, gl::kRenderbuffer, colours_);
    g.genTextures(1, &depths_);  // a texture, so that shade() can read it: copying it instead took 8 ms on a small chip
    g.bindTexture(gl::kMany, depths_);
    g.manySamples(gl::kMany, kSamples, gl::kDepth24, width, height, 1);
    g.bindTexture(gl::kMany, 0);
    g.framebufferTexture2D(gl::kFramebuffer, gl::kDepthPoint, gl::kMany, depths_, 0);
    ok = ok && g.checkFramebufferStatus(gl::kFramebuffer) == gl::kComplete;
    stage_.texture = {flat_.texture, width, height, 1, 0};

    ok = ok && make(distance_, width / 2, height / 2, gl::kR32F, gl::kRed);
    for (unsigned k : {gl::kMinFilter, gl::kMagFilter}) { g.bindTexture(gl::kTexture2D, distance_.texture); g.texParameteri(gl::kTexture2D, k, static_cast<int>(gl::kNearest)); }
    ok = ok && make(corner_, width / 2, height / 2, gl::kR8, gl::kRed) && make(corner2_, width / 2, height / 2, gl::kR8, gl::kRed);
    for (size_t i = 0; i < glow_.size(); ++i) ok = ok && make(glow_[i], width >> (i + 1), height >> (i + 1), gl::kR11G11B10F, gl::kRgb);
    g.bindFramebuffer(gl::kFramebuffer, 0);
    return ok;
}

bool Picture::begin(int width, int height) {
    if ((width != stage_.texture.width || height != stage_.texture.height) && !size(width, height)) { unsize(); return false; }
    BeginTextureMode(stage_);
    ClearBackground({1, 1, 2, 255});
    return true;
}

void Picture::pass(const Shader& s, const Target& to, std::initializer_list<unsigned> from, bool add) {
    gl::api().bindFramebuffer(gl::kFramebuffer, to.buffer);
    rlViewport(0, 0, to.width, to.height);
    if (add) rlEnableColorBlend(); else rlDisableColorBlend();
    rlEnableShader(s.id);
    int slot = 0;
    for (unsigned t : from) { rlActiveTextureSlot(slot++); rlEnableTexture(t); }
    rlLoadDrawQuad();
    while (slot) { rlActiveTextureSlot(--slot); rlDisableTexture(); }
    rlDisableShader();
}

void Picture::shade(float nearPlane, float farPlane, float fovy, float distance) {
    const gl::Api& g = gl::api();
    const int w = stage_.texture.width, h = stage_.texture.height;
    const float up = std::tan(fovy * DEG2RAD / 2);
    lens_ = {nearPlane, farPlane, up * static_cast<float>(w) / static_cast<float>(h), up};
    rlDrawRenderBatchActive();
    rlDisableDepthTest();
    g.activeTexture(gl::kUnit0);
    g.bindTexture(gl::kMany, depths_);
    set(far_, "lens", lens_);
    pass(far_, distance_, {});
    g.activeTexture(gl::kUnit0);
    g.bindTexture(gl::kMany, 0);
    if (distance < 120) {
        for (const Shader& s : {corners_, soften_}) set(s, "size", {1 / static_cast<float>(corner_.width), 1 / static_cast<float>(corner_.height), 0.42f + distance * 0.004f, 0});
        set(corners_, "lens", lens_);
        pass(corners_, corner_, {distance_.texture});
        pass(soften_, corner2_, {corner_.texture, distance_.texture});
        rlSetBlendMode(RL_BLEND_MULTIPLIED);
        pass(darken_, {stage_.id, 0, w, h}, {corner2_.texture}, true);
        rlSetBlendMode(RL_BLEND_ALPHA);
    }
    rlEnableDepthTest();
    g.bindFramebuffer(gl::kFramebuffer, stage_.id);
    rlViewport(0, 0, w, h);
    rlEnableColorBlend();
    g.activeTexture(gl::kUnit0 + kFarUnit);
    g.bindTexture(gl::kTexture2D, distance_.texture);
    g.activeTexture(gl::kUnit0);
}

void Picture::end(const RenderTexture2D* onto) {
    const gl::Api& g = gl::api();
    const int w = stage_.texture.width, h = stage_.texture.height;
    EndTextureMode();
    g.bindFramebuffer(gl::kRead, stage_.id);
    g.bindFramebuffer(gl::kDraw, flat_.buffer);
    g.blitFramebuffer(0, 0, w, h, 0, 0, w, h, gl::kColourBit, gl::kNearest);
    // The brightest parts, smaller and smaller, then added up again from the smallest: a glow without an edge.
    const Target* from = &flat_;
    for (Target& t : glow_) {
        set(shrink_, "size", {1 / static_cast<float>(from->width), 1 / static_cast<float>(from->height), from == &flat_ ? 1.0f : 0.0f, 0});
        pass(shrink_, t, {from->texture});
        from = &t;
    }
    rlSetBlendMode(RL_BLEND_ADD_COLORS);
    for (size_t i = glow_.size() - 1; i > 0; --i) {
        set(grow_, "size", {1 / static_cast<float>(glow_[i].width), 1 / static_cast<float>(glow_[i].height), 0, 0});
        pass(grow_, glow_[i - 1], {glow_[i].texture}, true);
    }
    rlSetBlendMode(RL_BLEND_ALPHA);
    set(film_, "size", {1 / static_cast<float>(w), 1 / static_cast<float>(h), static_cast<float>(w) / static_cast<float>(h), 0});
    pass(film_, onto ? Target{onto->id, 0, onto->texture.width, onto->texture.height} : Target{0, 0, GetRenderWidth(), GetRenderHeight()}, {flat_.texture, glow_[0].texture});
    rlEnableColorBlend();
}
