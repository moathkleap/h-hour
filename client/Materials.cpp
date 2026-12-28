// Surface textures, computed at start-up: colour + gloss in one array, relief + shade + reflection in another.
// Nothing is loaded from outside, so there is no licence to track.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <thread>
#include <vector>
#include "Builder.h"
#include "Materials.h"

#ifdef __ANDROID__
#include <EGL/egl.h>
#define GC_CALL
#else
extern "C" void* glfwGetProcAddress(const char* name);  // GLFW is part of raylib
#define GC_CALL __stdcall
#endif

namespace {

constexpr int N = 512;

struct Texel { float r, g, b, gloss, metal, height, shade; };

unsigned hash(int x, int y, unsigned seed) {
    unsigned h = static_cast<unsigned>(x) * 374761393u + static_cast<unsigned>(y) * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float rnd(int x, int y, unsigned seed) { return static_cast<float>(hash(x, y, seed) & 0xFFFFFF) / 16777215.0f; }
float smooth(float a, float b, float x) { const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
float mix(float a, float b, float t) { return a + (b - a) * t; }
float part(float x) { return x - std::floor(x); }

// Noise that repeats after `period` steps, so the texture tiles.
float noise(float u, float v, int period, unsigned seed) {
    const float x = u * static_cast<float>(period), y = v * static_cast<float>(period);
    const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y));
    float fx = x - static_cast<float>(ix), fy = y - static_cast<float>(iy);
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    const auto at = [&](int a, int b) { return rnd(((ix + a) % period + period) % period, ((iy + b) % period + period) % period, seed); };
    return mix(mix(at(0, 0), at(1, 0), fx), mix(at(0, 1), at(1, 1), fx), fy);
}
float fbm(float u, float v, int period, unsigned seed, int octaves = 4) {
    float s = 0, a = 0.5f, total = 0;
    for (int i = 0; i < octaves; ++i, a *= 0.5f, period *= 2) { s += a * noise(u, v, period, seed + static_cast<unsigned>(i)); total += a; }
    return s / total;
}
// 1 on a line around the edges of a unit square cell, 0 inside.
// Rounded pebbles: height of the nearest one, 0 between them. `share` of the cells hold one.
float pebbles(float u, float v, int cells, float share, unsigned seed) {
    float top = 0;
    const float x = u * static_cast<float>(cells), y = v * static_cast<float>(cells);
    for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i) {
            const int cx = static_cast<int>(std::floor(x)) + i, cy = static_cast<int>(std::floor(y)) + j;
            unsigned h = static_cast<unsigned>((cx + cells) % cells * 7919 + (cy + cells) % cells * 104729) + seed * 911u;
            h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; h *= 0x5bd1e995u; h ^= h >> 13;
            const float a = static_cast<float>(h & 255) / 255, b = static_cast<float>(h >> 8 & 255) / 255, c = static_cast<float>(h >> 16 & 255) / 255, d = static_cast<float>(h >> 24) / 255;
            if (a > share) continue;
            const float dx = x - (static_cast<float>(cx) + 0.25f + 0.5f * b), dy = y - (static_cast<float>(cy) + 0.25f + 0.5f * c), r = 0.16f + 0.26f * d * d;
            top = std::max(top, 1 - (dx * dx * (1 + a) + dy * dy) / (r * r));
        }
    return std::sqrt(std::max(0.0f, top));
}
float rim(float x, float y, float w) { return 1 - smooth(0, w, std::min({x, 1 - x, y, 1 - y})); }
float inside(float x, float y, float x0, float x1, float y0, float y1, float soft = 0.008f) {
    return smooth(x0 - soft, x0 + soft, x) * (1 - smooth(x1 - soft, x1 + soft, x)) * smooth(y0 - soft, y0 + soft, y) * (1 - smooth(y1 - soft, y1 + soft, y));
}
Texel grey(float c, float gloss, float height, float metal = 0, float shade = 1) { return {c, c, c, gloss, metal, height, shade}; }
void tone(Texel& t, float r, float g, float b, float k) { t.r = mix(t.r, r, k); t.g = mix(t.g, g, k); t.b = mix(t.b, b, k); }

// Window glass: dark, reflective, some with curtains drawn.
void window(Texel& t, float k, float x, float y, float id) {
    const float curtain = id > 0.72f ? smooth(0.55f, 0.6f, x) : id > 0.5f ? 1 - smooth(0.4f, 0.42f, y) : 0;
    tone(t, mix(0.13f, 0.42f, curtain), mix(0.18f, 0.40f, curtain), mix(0.23f, 0.36f, curtain), k);
    t.gloss = mix(t.gloss, 0.92f, k);
    t.metal = mix(t.metal, 0.75f - 0.45f * curtain, k);
}

Texel surface(Mat m, float u, float v) {
    const float fine = fbm(u, v, 32, 3), broad = fbm(u, v, 4, 11), grain = noise(u, v, 200, 17);
    switch (m) {
    case Painted: {
        Texel t = grey(0.90f + 0.10f * broad - 0.06f * fine, 0.42f, fine * 0.15f);
        const float chip = smooth(0.71f, 0.77f, fbm(u, v, 46, 29));
        tone(t, 0.42f, 0.38f, 0.33f, chip * 0.55f);
        t.height -= chip * 0.25f;
        return t;
    }
    case Concrete: {
        const float px = part(u * 2), py = part(v * 2), seam = rim(px, py, 0.022f);
        const float streak = smooth(0.52f, 0.85f, noise(u, 0.37f, 26, 5)) * smooth(0.0f, 0.7f, part(v * 2)) * (0.4f + 0.6f * broad);
        Texel t = grey(0.80f + 0.22f * broad - 0.14f * fine + 0.05f * grain - 0.05f * rnd(static_cast<int>(u * 2), static_cast<int>(v * 2), 8), 0.16f, fine * 0.4f + grain * 0.12f - seam * 1.6f, 0, 1 - 0.55f * seam);
        tone(t, 0.40f, 0.35f, 0.29f, streak * 0.45f);
        for (float bx : {0.12f, 0.88f}) for (float by : {0.2f, 0.8f}) if (std::hypot(px - bx, py - by) < 0.022f) { t.height -= 1; t.shade = 0.45f; }  // formwork holes
        return t;
    }
    case Corrugated: {
        const float w = part(u * 16), rib = smooth(0.08f, 0.26f, w) * (1 - smooth(0.60f, 0.78f, w));
        const float lap = 1 - smooth(0, 0.012f, std::min(part(v * 2), 1 - part(v * 2)));
        const float rust = smooth(0.60f, 0.82f, fbm(u, v, 9, 41)) * smooth(0.25f, 0.9f, 1 - part(v * 2));
        Texel t = grey(0.84f + 0.10f * rib + 0.08f * (broad - 0.5f), 0.5f, rib * 3.4f - lap * 1.6f, 0.22f, mix(0.72f, 1.0f, rib) * (1 - 0.45f * lap));
        tone(t, 0.50f, 0.28f, 0.15f, rust * 0.62f);
        t.gloss -= rust * 0.35f;
        return t;
    }
    case Apron: {
        const float seam = rim(part(u * 2), part(v * 2), 0.014f);
        const float crack = 1 - smooth(0.0f, 0.02f, std::fabs(fbm(u, v, 6, 77) - 0.5f));
        const float oil = smooth(0.62f, 0.78f, fbm(u, v, 5, 91));
        Texel t = grey(0.86f + 0.20f * (broad - 0.5f) - 0.12f * fine + 0.07f * grain, 0.14f, fine * 0.35f + grain * 0.25f - seam * 1.3f - crack * 0.6f, 0, 1 - 0.5f * std::max(seam, crack * 0.45f));
        tone(t, 0.30f, 0.27f, 0.24f, oil * 0.42f);
        t.gloss += oil * 0.18f;
        return t;
    }
    case Roof: {
        const float seam = 1 - smooth(0, 0.01f, std::min(part(v * 4), 1 - part(v * 4)));
        const float patch = smooth(0.58f, 0.62f, fbm(u, v, 3, 19)), pebble = noise(u, v, 130, 23);
        return grey(0.80f + 0.24f * (broad - 0.5f) - 0.12f * patch + 0.20f * (pebble - 0.5f), 0.10f, pebble * 0.8f + seam * 0.8f, 0, 1 - 0.25f * seam);
    }
    case Glass: {
        const float x = u * 6, y = v * 6, px = part(x), py = part(y), bar = std::max(1 - smooth(0.0f, 0.05f, std::min(px, 1 - px)), 1 - smooth(0.0f, 0.075f, std::min(py, 1 - py)));
        const int ix = static_cast<int>(x), iy = static_cast<int>(y);
        const float k = rnd(ix, iy, 5);
        Texel t = grey(0.5f, 0.97f, 0, 1);
        t.r = 0.24f + 0.12f * k; t.g = 0.36f + 0.12f * k; t.b = 0.44f + 0.12f * k;
        t.height = (px - 0.5f) * (rnd(ix, iy, 6) - 0.5f) * 0.9f + (py - 0.5f) * (rnd(ix, iy, 7) - 0.5f) * 0.9f;  // panes never line up exactly
        tone(t, 0.62f, 0.64f, 0.65f, bar);
        t.gloss = mix(t.gloss, 0.5f, bar);
        t.metal = mix(t.metal, 0.3f, bar);
        t.height += bar * 1.3f;
        return t;
    }
    case Facade: {
        const float x = u * 4, y = v * 4, px = part(x), py = part(y);
        const int ix = static_cast<int>(x), iy = static_cast<int>(y);
        const float id = rnd(ix, iy, 31), side = 1 - smooth(0.0f, 0.05f, std::fabs(px - 0.5f) - 0.24f);
        const float streak = side * smooth(0.80f, 0.84f, py) * (1 - smooth(0.84f, 1.0f, py)) * (0.4f + 0.6f * noise(u, 0.1f, 60, 7));
        const float ledge = smooth(0.95f, 0.965f, py) * (1 - smooth(0.985f, 1.0f, py));
        Texel t = grey(0.88f + 0.12f * (broad - 0.5f) - 0.08f * fine, 0.14f, fine * 0.25f + ledge * 1.4f);
        tone(t, 0.45f, 0.40f, 0.33f, streak * 0.5f);
        const float hole = inside(px, py, 0.24f, 0.76f, 0.22f, 0.78f), pane = inside(px, py, 0.28f, 0.72f, 0.26f, 0.74f) * (1 - inside(px, py, 0.488f, 0.512f, 0.2f, 0.8f, 0.006f));
        tone(t, 0.80f, 0.80f, 0.78f, hole);
        t.height -= hole * 2.2f;
        window(t, pane, (px - 0.28f) / 0.44f, (py - 0.26f) / 0.48f, id);
        t.shade = 1 - 0.5f * hole * (1 - smooth(0.22f, 0.36f, py));       // the lintel shades the glass
        if (rnd(ix, iy, 47) > 0.62f) {                                      // wall-mounted air conditioner
            const float ac = inside(px, py, 0.32f, 0.60f, 0.80f, 0.94f);
            tone(t, 0.82f, 0.82f, 0.79f, ac);
            tone(t, 0.35f, 0.35f, 0.35f, ac * (1 - smooth(0.045f, 0.052f, std::hypot(px - 0.41f, py - 0.87f))));
            t.height += ac * 2.4f;
        }
        return t;
    }
    case Office: {
        const float x = u * 8, y = v * 4, px = part(x), py = part(y);
        const int ix = static_cast<int>(x), iy = static_cast<int>(y);
        const float band = inside(px, py, -1, 2, 0.20f, 0.72f), bar = 1 - smooth(0.03f, 0.05f, std::min(px, 1 - px));
        Texel t = grey(0.90f + 0.10f * (broad - 0.5f) - 0.07f * fine - 0.05f * (1 - smooth(0, 0.02f, std::min(part(x / 2), 1 - part(x / 2)))), 0.2f, fine * 0.2f);
        tone(t, 0.48f, 0.43f, 0.36f, (1 - band) * smooth(0.72f, 0.75f, py) * (1 - smooth(0.75f, 0.95f, py)) * 0.35f * noise(u, 0.6f, 40, 3));
        t.height -= band * 2.0f;
        t.shade = 1 - 0.55f * band * (1 - smooth(0.20f, 0.36f, py));
        window(t, band * (1 - bar), px, (py - 0.2f) / 0.52f, rnd(ix, iy, 13));
        tone(t, 0.55f, 0.56f, 0.56f, band * bar);
        return t;
    }
    case Armour: {
        const float px = part(u * 2 + 0.5f * std::floor(part(v) * 2)), py = part(v * 2), seam = rim(px, py, 0.018f);
        const float camo = smooth(0.47f, 0.53f, fbm(u, v, 3, 61)), dust = fbm(u, v, 7, 71), wear = smooth(0.66f, 0.74f, fbm(u, v, 22, 81)) * (0.3f + rim(px, py, 0.12f));
        Texel t = grey(mix(0.94f, 0.80f, camo) + 0.10f * (dust - 0.5f) - 0.05f * fine, 0.30f, fine * 0.2f - seam * 1.8f, 0.05f, 1 - 0.45f * seam);
        for (float bx : {0.06f, 0.35f, 0.65f, 0.94f}) for (float by : {0.07f, 0.93f}) if (const float d = std::hypot(px - bx, py - by); d < 0.022f) { t.height += 1.4f; t.shade = 0.85f; }
        tone(t, 0.42f, 0.40f, 0.38f, wear * 0.55f);
        t.metal += wear * 0.3f;
        return t;
    }
    case Track: {
        const float px = part(u * 3), pad = inside(px, v, 0.10f, 0.90f, 0.08f, 0.46f, 0.02f) + inside(px, v, 0.10f, 0.90f, 0.54f, 0.92f, 0.02f);
        const float bar = inside(px, v, 0.38f, 0.62f, 0.06f, 0.94f, 0.03f);
        return grey(0.45f + 0.30f * pad + 0.22f * bar - 0.2f * fine, 0.35f, pad * 2.2f + bar * 1.6f, 0.35f, mix(0.35f, 1.0f, std::min(1.0f, pad)));
    }
    case Rubber: {
        const float lug = smooth(0.18f, 0.28f, part(u * 9 + 1.4f * std::fabs(part(v) - 0.5f))) * (1 - smooth(0.72f, 0.82f, part(u * 9 + 1.4f * std::fabs(part(v) - 0.5f))));
        return grey(0.62f + 0.22f * lug + 0.15f * (broad - 0.5f), 0.14f, lug * 1.6f, 0, mix(0.55f, 1.0f, lug));
    }
    case Steel: {
        const float brush = noise(u * 0.25f, v, 256, 9);
        const float stain = smooth(0.62f, 0.8f, fbm(u, v, 8, 37));
        Texel t = grey(0.84f + 0.12f * (brush - 0.5f) + 0.10f * (broad - 0.5f), 0.58f, brush * 0.12f, 0.45f);
        tone(t, 0.48f, 0.38f, 0.30f, stain * 0.35f);
        t.gloss -= stain * 0.2f;
        return t;
    }
    case Rust: {
        const float k = fbm(u, v, 10, 43);
        Texel t = grey(0.9f, 0.22f, k * 0.6f, 0.1f);
        tone(t, 0.62f, 0.44f, 0.34f, smooth(0.4f, 0.65f, k));
        tone(t, 0.98f, 0.78f, 0.60f, smooth(0.62f, 0.8f, fbm(u, v, 18, 53)));
        return t;
    }
    case Louver: {
        const float s = part(v * 9), frame = rim(part(u * 2), part(v), 0.03f);
        Texel t = grey(mix(0.95f, 0.38f, smooth(0.45f, 0.95f, s)), 0.4f, (1 - s) * 2.4f, 0.15f, mix(1.0f, 0.5f, smooth(0.5f, 1.0f, s)));
        if (frame > 0.4f) t = grey(0.86f, 0.4f, 2.6f, 0.15f);
        return t;
    }
    case Plaster: {
        const float streak = smooth(0.58f, 0.9f, noise(u, 0.7f, 34, 15)) * (0.3f + 0.7f * broad);
        Texel t = grey(0.92f + 0.12f * (broad - 0.5f) - 0.07f * fine, 0.12f, fine * 0.35f + grain * 0.1f);
        tone(t, 0.55f, 0.48f, 0.38f, streak * 0.22f);
        return t;
    }
    case Cloth: {
        const float weave = 0.5f + 0.25f * std::sin(u * 2 * PI * 60) + 0.25f * std::sin(v * 2 * PI * 60);
        const float spot = smooth(0.5f, 0.56f, fbm(u, v, 5, 63)), dark = smooth(0.6f, 0.64f, fbm(u, v, 7, 65));
        Texel t = grey(0.92f - 0.10f * weave - 0.10f * fine, 0.06f, weave * 0.5f + fbm(u, v, 6, 5) * 1.4f);
        tone(t, 0.62f, 0.54f, 0.40f, spot * 0.5f);
        tone(t, 0.36f, 0.32f, 0.24f, dark * 0.45f);
        return t;
    }
    case Najdi: {  // rows of triangular openings, as on the old mud-brick houses of Najd
        const float x = part(u * 4), y = part(v * 2), tri = smooth(0.0f, 0.03f, 0.34f * (1 - (0.80f - y) / 0.55f) - std::fabs(x - 0.5f)) * inside(x, y, 0, 1, 0.25f, 0.80f, 0.01f);
        Texel t = grey(0.92f + 0.10f * (broad - 0.5f) - 0.06f * fine, 0.1f, fine * 0.3f - tri * 2.4f, 0, 1 - 0.6f * tri);
        tone(t, 0.30f, 0.24f, 0.18f, tri * 0.8f);
        return t;
    }
    case Sand: {
        const float ripple = std::sin((u * 14 + fbm(u, v, 4, 87) * 1.6f) * 2 * PI) * 0.5f + 0.5f, stone = std::max(pebbles(u, v, 26, 0.34f, 95), 0.7f * pebbles(u, v, 61, 0.45f, 12));
        return grey(0.86f + 0.08f * ripple + 0.14f * (grain - 0.5f) + 0.10f * (fbm(u, v, 6, 51) - 0.5f) - 0.16f * smooth(0, 0.3f, stone), 0.08f, ripple * 0.35f + grain * 0.30f + stone * 1.3f);
    }
    default: return grey(1, 0.3f, 0);
    }
}

}  // namespace

bool Materials::create(const std::function<void(float)>& told) {
    using ImageFn = void(GC_CALL*)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*);
    using SubFn = void(GC_CALL*)(unsigned, int, int, int, int, int, int, int, unsigned, unsigned, const void*);
    using GenFn = void(GC_CALL*)(int, unsigned*);
    using TwoFn = void(GC_CALL*)(unsigned, unsigned);
    using OneFn = void(GC_CALL*)(unsigned);
    using ParamFn = void(GC_CALL*)(unsigned, unsigned, float);
#ifdef __ANDROID__
    const auto fn = [](const char* n) { return eglGetProcAddress(n); };
#else
    const auto fn = [](const char* n) { return glfwGetProcAddress(n); };
#endif
    const auto image = reinterpret_cast<ImageFn>(fn("glTexImage3D"));
    const auto part3 = reinterpret_cast<SubFn>(fn("glTexSubImage3D"));
    const auto gen = reinterpret_cast<GenFn>(fn("glGenTextures"));
    const auto bind = reinterpret_cast<TwoFn>(fn("glBindTexture"));
    const auto unit = reinterpret_cast<OneFn>(fn("glActiveTexture"));
    const auto mips = reinterpret_cast<OneFn>(fn("glGenerateMipmap"));
    const auto param = reinterpret_cast<ParamFn>(fn("glTexParameterf"));
    if (!image || !part3 || !gen || !bind || !unit || !mips || !param) return false;

    std::vector<unsigned char> colour(static_cast<size_t>(N * N * 4) * MatCount), detail(colour.size());
    std::vector<std::thread> crew;
    std::atomic<int> done{0};
    for (int worker = 0; worker < 6; ++worker)
        crew.emplace_back([&, worker] {
            std::vector<Texel> t(static_cast<size_t>(N * N));
            for (int l = worker; l < MatCount; l += 6) {
                for (int y = 0; y < N; ++y)
                    for (int x = 0; x < N; ++x) t[static_cast<size_t>(y * N + x)] = surface(static_cast<Mat>(l), (static_cast<float>(x) + 0.5f) / N, (static_cast<float>(y) + 0.5f) / N);
                for (int y = 0; y < N; ++y)
                    for (int x = 0; x < N; ++x) {
                        const auto h = [&](int a, int b) { return t[static_cast<size_t>(((y + b + N) % N) * N + (x + a + N) % N)].height; };
                        const Texel& p = t[static_cast<size_t>(y * N + x)];
                        const float dx = (h(-1, 0) - h(1, 0)) * 0.9f, dy = (h(0, -1) - h(0, 1)) * 0.9f, k = 1 / std::sqrt(dx * dx + dy * dy + 1);
                        const size_t at = (static_cast<size_t>(l) * N * N + static_cast<size_t>(y * N + x)) * 4;
                        const auto byte = [](float f) { return static_cast<unsigned char>(std::clamp(f, 0.0f, 1.0f) * 255 + 0.5f); };
                        const float c[4] = {p.r, p.g, p.b, p.gloss}, d[4] = {dx * k * 0.5f + 0.5f, dy * k * 0.5f + 0.5f, p.shade, p.metal};
                        for (size_t i = 0; i < 4; ++i) { colour[at + i] = byte(c[i]); detail[at + i] = byte(d[i]); }
                    }
                ++done;
            }
        });
    while (done < MatCount) {
        told(static_cast<float>(done) / static_cast<float>(MatCount));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    for (std::thread& w : crew) w.join();

    constexpr unsigned kArray = 0x8C1A, kRgba = 0x1908, kRgba8 = 0x8058, kByte = 0x1401;
    const std::vector<unsigned char>* source[2] = {&colour, &detail};
    for (int i = 0; i < 2; ++i) {
        gen(1, &ids_[i]);
        unit(0x84C0 + static_cast<unsigned>(kFirstUnit + i));
        bind(kArray, ids_[i]);
        image(kArray, 0, static_cast<int>(kRgba8), N, N, MatCount, 0, kRgba, kByte, source[i]->data());
        param(kArray, 0x2801, static_cast<float>(0x2703));  // trilinear
        param(kArray, 0x2800, static_cast<float>(0x2601));
        param(kArray, 0x84FE, 8);                             // anisotropy keeps roofs sharp at a low angle
        mips(kArray);
    }
    unit(0x84C0);
    return true;
}

void Materials::attach(const Shader& s) const {
    const char* names[2] = {"matColour", "matDetail"};
    for (int i = 0; i < 2; ++i) {
        const int slot = kFirstUnit + i;  // raylib itself only uses the units below 12
        SetShaderValue(s, GetShaderLocation(s, names[i]), &slot, SHADER_UNIFORM_INT);
    }
}
