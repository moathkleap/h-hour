// The programs that run on the graphics card (GLSL 3.30, on a phone 3.00 ES). Light is computed in linear amounts. At the light
// graphics level each program writes finished colours; at the enhanced one (RICH) amounts of light, which Picture develops.
#pragma once
#include <string>
#include "Device.h"

inline std::string glslStart(bool many = false) {  // many: reads a texture with several samples for each point
    return device::kPhone ? std::string(many ? "#version 310 es\nprecision highp sampler2DMS;" : "#version 300 es") + "\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler2DArray;\n" : "#version 330\n#extension GL_ARB_texture_gather : enable\n";
}

#define GC_CLOUDS R"(
uniform sampler2D noiseMap;   // chance values: of a whole step and of its three neighbours
uniform vec4 misc;            // time, camera distance, shadows on, fog on
float noise(vec2 p) {
    vec2 i = floor(p), f = p - i; f = f * f * (3.0 - 2.0 * f);
    vec4 c = texelFetch(noiseMap, ivec2(i) & 255, 0);
    return mix(mix(c.r, c.g, f.x), mix(c.b, c.a, f.x), f.y);
}
#ifdef RICH
float cloudAt(vec2 p) {       // shadows of clouds that drift with the wind
    vec2 q = p * 0.045 + misc.x * vec2(0.016, -0.005);
    float c = noise(q) * 0.55 + noise(q * 2.3 + 5.1) * 0.28 + noise(q * 5.1 + 9.7) * 0.17;
    return 1.0 - 0.42 * smoothstep(0.52, 0.72, c);
}
#else
float cloudAt(vec2 p) { return 1.0; }
#endif
)"

inline const char* kGlslCommon = GC_CLOUDS R"(
uniform sampler2D texture2;   // fog of war: 0 unknown, 0.5 explored, 1 visible
uniform sampler2D shadowMap;
uniform mat4 lightVP;
uniform vec3 viewPos;
uniform vec2 mapSize;
const vec3 SUN = vec3(-0.5145, 0.7409, -0.4322);

vec3 slope(vec2 p) {          // the same, and how fast it rises along x and y
    vec2 i = floor(p), f = p - i, d = 6.0 * f * (1.0 - f); f = f * f * (3.0 - 2.0 * f);
    vec4 c = texelFetch(noiseMap, ivec2(i) & 255, 0);
    float a = c.r - c.g - c.b + c.a;
    return vec3(mix(mix(c.r, c.g, f.x), mix(c.b, c.a, f.x), f.y), d * vec2(c.g - c.r + a * f.y, c.b - c.r + a * f.x));
}
#ifdef RICH
uniform int lamps;            // explosions, muzzle flashes and fires throw light on what is around them
uniform vec4 lamp[8];         // place, reach
uniform vec3 lampGlow[8];
vec3 lampsAt(vec3 p, vec3 n) {
    vec3 s = vec3(0.0);
    for (int i = 0; i < lamps; ++i) {
        vec3 d = lamp[i].xyz - p;
        float apart = max(dot(d, d), 1e-6), left = max(1.0 - apart / (lamp[i].w * lamp[i].w), 0.0);
        s += lampGlow[i] * left * left * (0.25 + 0.75 * max(dot(n, d) * inversesqrt(apart), 0.0));
    }
    return s;
}
#else
vec3 lampsAt(vec3 p, vec3 n) { return vec3(0.0); }
#endif
#if defined(RICH) && defined(GL_ARB_texture_gather)
float four(vec2 corner, float z, vec2 wx, vec2 wy) {  // the four points that meet at a corner, each with its weight
    return dot(step(vec4(z), textureGather(shadowMap, corner / SHADOW)), vec4(wx.x * wy.y, wx.y * wy.y, wx.y * wy.x, wx.x * wy.x));
}
#endif
float castAt(vec3 p, float facing) {
    if (misc.z < 0.5) return 1.0;
    vec4 c = lightVP * vec4(p, 1.0);
    vec3 q = c.xyz / c.w * 0.5 + 0.5;
    vec2 e = abs(q.xy - 0.5);
    float edge = 1.0 - smoothstep(0.42, 0.5, max(e.x, e.y));
#ifndef RICH
    if (edge <= 0.0) return 1.0;  // not at the enhanced level: see the ground below
#endif
    float bias = 0.0006 + 0.0014 * (1.0 - facing), s = 0.0;
#ifndef RICH  // a quarter of the work: the four nearest points
    vec2 at = q.xy * SHADOW - 0.5, base = floor(at), f = at - base;
    vec4 d = vec4(texelFetch(shadowMap, ivec2(base), 0).r, texelFetch(shadowMap, ivec2(base) + ivec2(1, 0), 0).r, texelFetch(shadowMap, ivec2(base) + ivec2(0, 1), 0).r, texelFetch(shadowMap, ivec2(base) + ivec2(1, 1), 0).r);
    vec4 open = step(vec4(q.z - bias * 1.6), d);
    return mix(1.0, mix(mix(open.x, open.y, f.x), mix(open.z, open.w, f.x), f.y), edge);
#else
    vec2 at = q.xy * SHADOW - 0.5, base = floor(at), f = at - base;
    base = clamp(base, vec2(1.0), vec2(SHADOW - 3.0));
#ifdef GL_ARB_texture_gather  // the same sixteen points, read four at a time
    vec2 wx = vec2(1.0 - f.x, 1.0), wy = vec2(1.0 - f.y, 1.0), vx = vec2(1.0, f.x), vy = vec2(1.0, f.y);
    s = four(base, q.z - bias, wx, wy) + four(base + vec2(2.0, 0.0), q.z - bias, vx, wy) + four(base + vec2(0.0, 2.0), q.z - bias, wx, vy) + four(base + 2.0, q.z - bias, vx, vy);
#else
    for (int x = -1; x <= 2; ++x) for (int y = -1; y <= 2; ++y) {  // outer rows fade with the position: no steps
        float w = (x < 0 ? 1.0 - f.x : x > 1 ? f.x : 1.0) * (y < 0 ? 1.0 - f.y : y > 1 ? f.y : 1.0);
        s += q.z - bias > texelFetch(shadowMap, ivec2(base) + ivec2(x, y), 0).r ? 0.0 : w;
    }
#endif
    return mix(1.0, s / 9.0, edge);
#endif
}
vec3 litBy(vec3 albedo, vec3 n, vec3 p, float cloud) {
    float d = max(dot(n, SUN), 0.0);
    vec3 ambient = mix(vec3(0.20, 0.17, 0.14), vec3(0.30, 0.36, 0.46), n.y * 0.5 + 0.5);
    return albedo * (ambient + d * castAt(p, d) * cloud * vec3(1.42, 1.26, 1.02) + lampsAt(p, n));
}
vec3 lit(vec3 albedo, vec3 n, vec3 p) { return litBy(albedo, n, p, cloudAt(p.xz)); }
vec3 paint(vec3 c) {          // a colour that is meant to be seen just so
#ifdef RICH
    return pow(c, vec3(2.2));
#else
    return c;
#endif
}
vec3 finish(vec3 c, vec3 p) {
#ifdef RICH                   // dust in the air, over what is farther away than the middle of the picture
    c = mix(c, vec3(0.50, 0.45, 0.38), 0.55 * (1.0 - exp(-max(distance(viewPos, p) - misc.y * 1.05, 0.0) * 0.006)));
#endif
    if (misc.w > 0.5) {
        vec2 uv = p.xz / mapSize, o = vec2(1.5, 0.0) / mapSize.x;
        float v = (texture(texture2, uv + o.xy).r + texture(texture2, uv - o.xy).r + texture(texture2, uv + o.yx).r + texture(texture2, uv - o.yx).r) * 0.25;
        float g = dot(c, vec3(0.30, 0.59, 0.11));
        vec3 known = mix(vec3(g), c, 0.6) * vec3(0.30, 0.33, 0.40), dark = vec3(g) * vec3(0.055, 0.075, 0.115);
        c = v < 0.5 ? mix(dark, known, v * 2.0) : mix(known, c, v * 2.0 - 1.0);
    }
#ifdef RICH
    return min(c, vec3(60.0));
#else
    vec3 over = max(c - 0.6, 0.0);  // bright parts roll off instead of clipping
    return pow(min(c, 0.6) + 0.4 * (1.0 - exp(-over / 0.4)), vec3(1.0 / 2.2));
#endif
}
)";

inline const char* kTerrainVs = R"(
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 wpos;
void main() { wpos = vertexPosition; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)";

// The ground, compiled once for each kind of piece: with LAND, with WATER or with both, and CLOSE for pieces near the camera.
// These programs are kept small and choose with mix() instead of conditions. Heavier ones left black dots along the edges of the
// triangles on an Intel UHD chip after the computer had once run out of memory. Measure the picture after adding to them.
inline const char* kTerrainFs = R"(
in vec3 wpos;
out vec4 finalColor;
uniform sampler2D texture0;   // ground colour
uniform sampler2D texture1;   // surface normals
uniform sampler2DArray matColour, matDetail;
void main() {
    vec2 uv = wpos.xz / mapSize, q = wpos.xz;
    vec3 raw = texture(texture0, uv).rgb, a = pow(raw, vec3(2.2)), c;
    float far = distance(viewPos, wpos), close = 1.0 - smoothstep(45.0, 130.0, far);
#ifdef LAND
    vec3 nt = texture(texture1, uv).rgb * 2.0 - 1.0, n = normalize(vec3(nt.x, nt.z, nt.y)), m = n;
    float broad = noise(q * 0.45) * 0.6 + noise(q * 1.3) * 0.4;
    vec3 land = a * (0.86 + 0.28 * broad);
#ifdef CLOSE
    float sand = smoothstep(0.37, 0.50, (raw.r - raw.b) / max(raw.r, 0.01));
    // Uneven ground, laid at an angle to the map so that no lattice shows.
    vec3 h = slope(vec2(0.80, -0.60) * q.x * 6.1 + vec2(0.60, 0.80) * q.y * 6.1);
#ifdef RICH
    vec3 h2 = slope(vec2(0.45, 0.89) * q.x * 14.3 + vec2(-0.89, 0.45) * q.y * 14.3);
    h = vec3(h.x * 0.6 + h2.x * 0.4, mat2(0.80, 0.60, -0.60, 0.80) * h.yz * 0.75 + mat2(0.45, -0.89, 0.89, 0.45) * h2.yz * 0.6);
#else
    h.yz = mat2(0.80, 0.60, -0.60, 0.80) * h.yz;
#endif
    land *= 1.0 + close * (h.x - 0.5) * 0.20;
    m.xz -= h.yz * 0.19 * close * (0.9 - 0.4 * sand);
    // Pebbles, grit and small ripples, laid twice at different sizes so that no repeat shows.
    vec2 g1 = q * 0.62, g2 = vec2(q.y, -q.x) * 0.23 + 0.37;
    float near = 1.0 - smoothstep(14.0, 60.0, far), which = smoothstep(0.35, 0.65, noise(q * 0.7 + 11.0));
#ifdef RICH
    vec4 s1 = mix(texture(matColour, vec3(g1, 17)), texture(matColour, vec3(g2, 17)), which);
    vec2 r1 = mix(texture(matDetail, vec3(g1, 17)).xy, texture(matDetail, vec3(g2, 17)).yx, which) * 2.0 - 1.0;
    m.xz += r1 * near * (1.35 - 0.45 * sand);
#else
    vec4 s1 = texture(matColour, vec3(g1, 17));
    vec2 r1 = texture(matDetail, vec3(g1, 17)).xy * 2.0 - 1.0;
    m.xz += r1 * near * (0.85 - 0.35 * sand);
#endif
    land *= mix(1.0, 0.25 + 0.88 * s1.g, close);
    // What the plains are made of changes from place to place: dark gravel, pale clay, and dry stream beds with darker banks.
    float firm = 1.0 - sand, wide = noise(q * 0.19 + 31.0), kind = wide + (s1.g - 0.85) * 0.5 + (h.x - 0.5) * 0.16;
    float gravel = smoothstep(0.47, 0.60, kind) * (0.45 + 0.55 * firm), clay = (1.0 - smoothstep(0.28, 0.42, kind)) * firm;
    vec3 bed = slope(q * vec2(0.085, 0.11) + (broad - 0.5) * 0.35 + 57.0);
    float off = (bed.x - 0.5) / max(length(bed.yz), 0.35), wadi = (1.0 - smoothstep(0.05, 0.11, abs(off))) * firm, bank = smoothstep(0.05, 0.10, abs(off)) * (1.0 - smoothstep(0.10, 0.19, abs(off))) * firm;
    land *= mix(vec3(1.0), vec3(0.55, 0.535, 0.54) * (0.62 + 0.26 * h.x + 0.42 * s1.g), gravel * 0.85);
    land *= mix(vec3(1.0), vec3(1.30, 1.26, 1.18), max(clay * 0.7, wadi));
    land *= 1.0 - 0.27 * bank * close;
    m.xz += bed.yz * sign(off) * bank * 0.42 * close;
    // Wind ripples on the sand seas, and the long dunes they lie on: a slow rise and a steep far side.
    float crest = fract((q.x * 0.55 - q.y * 0.30 + wide * 2.6) * 0.16), dune = crest < 0.78 ? -0.20 : 0.75;
    dune *= smoothstep(0.0, 0.10, crest) * (1.0 - smoothstep(0.93, 1.0, crest)) * smoothstep(0.0, 0.07, abs(crest - 0.78));
    m.xz -= vec2(0.88, -0.48) * dune * sand * close;
    land *= 1.0 - 0.34 * max(dune, 0.0) * sand * close;
    float phase = (q.x * 0.83 + q.y * 0.42 + broad * 1.7) * 11.0;
    m.xz += vec2(0.83, 0.42) * cos(phase) * 0.13 * sand * close;
    land *= 1.0 + sin(phase) * 0.05 * sand * close;
#endif
    float rock = smoothstep(0.05, 0.24, 1.0 - n.y);
#ifdef CLOSE
    // Bare rock on the slopes: layers, cracks between them, and sand left on the ledges.
    float layer = noise(vec2(wpos.y * 26.0 + h.x * 1.6, broad * 5.0));
    vec3 stone = vec3(0.17, 0.125, 0.09) * (0.65 + 0.8 * broad) * mix(1.0, 0.55 + 0.75 * layer, close);
    m.xz += n.xz * (layer - 0.5) * 1.3 * rock * close;
    land = mix(land, stone, rock * mix(0.55, 0.42 + 0.44 * smoothstep(0.30, 0.55, layer), close));
#else
    vec3 stone = vec3(0.17, 0.125, 0.09) * (0.65 + 0.8 * noise(vec2(wpos.y * 9.0 + broad * 3.0, q.x * 0.7)));
    land = mix(land, stone, rock * 0.55);
#endif
    c = lit(land, normalize(m), wpos);
#endif
#ifdef WATER
    float sea = smoothstep(-0.015, 0.05, raw.b - raw.r), t = misc.x, fine = 0.0;
    vec2 w = vec2(noise(q * 2.3 + t * 0.35) - noise(q * 2.3 + 7.7 - t * 0.30), noise(q * 2.1 - t * 0.33 + 3.1) - noise(q * 2.6 + t * 0.28 + 9.2)) * 0.10;
#ifdef CLOSE
    vec2 turn1 = mat2(0.80, 0.60, -0.60, 0.80) * q, turn2 = mat2(0.45, -0.89, 0.89, 0.45) * q;  // so that no lattice shows
    float chop = 1.0 - smoothstep(12.0, 60.0, far);
    w += vec2(noise(turn1 * 11.0 + t * 0.9) - noise(turn2 * 12.0 - t * 0.8), noise(turn1 * 13.0 - t * 0.7) - noise(turn2 * 10.0 + t * 0.85)) * 0.16 * chop;
    fine = 1.0 - smoothstep(5.0, 26.0, far);  // ripples on the waves, close up
    w = w * (1.0 - 0.3 * fine) + vec2(noise(turn1 * 37.0 + t * 1.7) - noise(turn2 * 41.0 - t * 1.5), noise(turn1 * 43.0 - t * 1.6) - noise(turn2 * 34.0 + t * 1.8)) * 0.20 * fine;
#endif
    vec3 wn = normalize(vec3(w.x, 1.0, w.y));
    vec3 v = normalize(viewPos - wpos);
    float fres = 0.03 + 0.5 * pow(clamp(1.0 - dot(v, wn), 0.0, 1.0), 4.0);
    float spec = pow(max(dot(reflect(-SUN, wn), v), 0.0), 160.0) * close * mix(0.55, 0.30, fine);
    vec3 water = mix(lit(a * 1.15, wn, wpos), vec3(0.34, 0.45, 0.56), fres) + spec * vec3(1.0, 0.9, 0.7);
    float foam = (1.0 - abs(sea * 2.0 - 1.0)) * (0.45 + 0.55 * noise(q * 6.0 + t * 0.5)) * close;
    water = mix(water, vec3(0.75, 0.80, 0.80), foam * 0.55);
#ifdef LAND
    c = mix(c, water, sea);
#else
    c = water;
#endif
#endif
    finalColor = vec4(finish(c, wpos), 1.0);
}
)";

inline const char* kLineVs = R"(
in vec3 vertexPosition;
in vec3 vertexNormal;     // sideways direction in xz; for city ground the place inside the city
in vec2 vertexTexCoord;   // distance along the line (city ground: how built-up), kind
uniform mat4 mvp;
uniform vec3 viewPos;
out vec3 wpos;
out vec3 k;               // along, across (-1..1), kind; for city ground x, z, kind
out float town;
void main() {
    float far = distance(viewPos, vertexPosition), kind = vertexTexCoord.y;
    wpos = vertexPosition;
    town = vertexTexCoord.x;
    if (kind > 2.5) k = vec3(vertexNormal.xz, kind);
    else {
        float width = kind < 0.5 ? max(0.10, far * 0.0016) : kind < 1.5 ? max(0.20, far * 0.0013) : max(0.13, far * 0.0008);
        wpos += vec3(vertexNormal.x, 0.0, vertexNormal.z) * width;
        k = vec3(vertexTexCoord.x, vertexNormal.y, kind);
    }
    gl_Position = mvp * vec4(wpos, 1.0);
    // Pull only the depth toward the eye so the ribbon never sinks into a coarser ground mesh.
    vec4 nearer = mvp * vec4(wpos + normalize(viewPos - wpos) * (0.12 + far * 0.02), 1.0);
    gl_Position.z = nearer.z / nearer.w * gl_Position.w;
}
)";

inline const char* kLineFs = R"(
in vec3 wpos;
in vec3 k;
in float town;
out vec4 finalColor;
// Streets of a city: blocks of 3 by 2 plots. Must match Renderer::buildCities().
const vec2 BLOCK = vec2(2.18, 1.58), PLOTS = vec2(1.80, 1.20);
vec4 cityGround(float far) {
    float close = 1.0 - smoothstep(26.0, 75.0, far);
    vec2 cell = abs(fract(k.xy / BLOCK + 0.5) - 0.5) * BLOCK, out2 = cell - PLOTS * 0.5;  // > 0 on the street
    float d = max(out2.x, out2.y), px = max(fwidth(k.x) + fwidth(k.y), 0.001) * 0.6;
    float street = smoothstep(0.055 - px, 0.055 + px, d), walk = smoothstep(-px, px, d) * (1.0 - street);
    vec2 half2 = (BLOCK - PLOTS) * 0.5;
    vec3 lot = mix(vec3(0.36, 0.28, 0.19), vec3(0.42, 0.36, 0.28), noise(floor(k.xy / BLOCK + 0.5) * 7.3 + floor(k.xy * 1.7)));
    lot *= 0.82 + 0.3 * noise(wpos.xz * 9.0);
    vec3 tar = vec3(0.060, 0.057, 0.054) * (0.8 + 0.4 * noise(wpos.xz * 16.0));
    vec2 mid = half2 - out2;                          // distance from the middle of the street
    float cross2 = step(0.0, out2.x) * step(0.0, out2.y);
    vec2 dashes = step(0.5, fract(k.yx * 5.0)) * (1.0 - smoothstep(vec2(0.012), vec2(0.012 + px), mid));
    float dash = mix(dashes.y, dashes.x, step(0.0, out2.x));
    tar = mix(tar, vec3(0.36, 0.34, 0.29), dash * (1.0 - cross2) * close * min(1.0, 0.03 / px));
    vec3 c = mix(mix(lot, vec3(0.46, 0.43, 0.37), walk), tar, street);
    float alpha = smoothstep(0.02, 0.30, town + (noise(wpos.xz * 2.1) - 0.5) * 0.35) * smoothstep(0.02, 0.10, town);
    return vec4(c, alpha * mix(0.96, 0.72, smoothstep(60.0, 260.0, far)));
}
vec4 road(float far, float side, float small) {  // small: 1 for a lesser road
    vec3 c = vec3(0.055, 0.053, 0.050) * (0.85 + 0.3 * noise(wpos.xz * 14.0));
    float close = 1.0 - smoothstep(30.0, 70.0, far), worn = noise(wpos.xz * 1.9 + 3.0), px = max(fwidth(k.y), 0.001);  // px: one pixel, measured across the road
    c *= 1.0 + close * (0.30 * (worn - 0.5) - 0.16 * (1.0 - smoothstep(0.05, 0.20, abs(side - 0.42))));  // patches, and the two lanes the wheels keep dark
    c = mix(c, vec3(0.62, 0.55, 0.36), (1.0 - small) * close * (1.0 - smoothstep(0.05 - px, 0.05 + px, side)) * min(1.0, 0.1 / px) * step(0.45, fract(k.x * 2.6)));
    c = mix(c, vec3(0.42, 0.40, 0.36), close * smoothstep(0.80 - px, 0.80, side) * (1.0 - smoothstep(0.86, 0.86 + px, side)) * min(1.0, 0.06 / px));
    float alpha = (1.0 - smoothstep(min(0.86, 1.0 - 2.0 * px), 1.0, side)) * mix(0.95, 0.80, small) * mix(1.0, 0.62, smoothstep(120.0, 380.0, far));
    float drift = smoothstep(0.50, 0.95, side + (noise(wpos.xz * 5.3) - 0.5) * 0.55 + (worn - 0.6) * 0.5) * close;  // sand blown over the edges
    return vec4(mix(c, vec3(0.44, 0.34, 0.22), drift * 0.45), alpha * (1.0 - 0.45 * drift));
}
void main() {  // all kinds are worked out and one is kept, as for the ground above
    float far = distance(viewPos, wpos), side = abs(k.y);
    vec4 c = mix(road(far, side, step(1.5, k.z)), cityGround(far), step(2.5, k.z));
    vec4 border = vec4(paint(vec3(0.93, 0.72, 0.30)), (1.0 - side) * max(step(0.35, fract(k.x * 1.2)), step(160.0, far)) * 0.85);
    finalColor = mix(border, vec4(finish(lit(c.rgb, vec3(0, 1, 0), wpos), wpos), c.a), step(0.5, k.z));
}
)";

inline const char* kObjectVs = GC_CLOUDS R"(
#ifdef PREVIEW
uniform float previewFloor;
#endif
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
in vec2 vertexTexCoord2;  // material, openness to the sky
in vec4 vertexTangent;    // moving parts: axis x and y, rate, swing (see Builder::motion)
in vec4 vertexColor;
in mat4 instanceTransform;
uniform mat4 mvp;
out vec3 wpos, nrm, lpos;
out vec2 uv;
out float open;
out vec4 tint;
flat out float layer;
flat out vec3 extra;      // damage, height where an unfinished building stops, ghost kind
out float cloud;          // the shadows of clouds are broad, so the corners are enough
void main() {
    extra = vec3(instanceTransform[0].w, instanceTransform[1].w, instanceTransform[2].w);
    mat4 m = instanceTransform;
    float phase = m[3].w;  // distance driven or time run
    m[0].w = 0.0; m[1].w = 0.0; m[2].w = 0.0; m[3].w = 1.0;
    vec3 p = vertexPosition, n = vertexNormal;
#ifdef PREVIEW
    // The buried portion of the foundation has no terrain in the gallery.
    p.y = max(p.y, previewFloor);
#endif
    uv = vertexTexCoord;
    if (vertexTangent.z != 0.0) {
        float turned = vertexTangent.z * phase;
        if (vertexTangent.w < 0.0) uv.x += fract(turned);
        else {
            float a = vertexTangent.w > 0.0 ? vertexTangent.w * sin(turned) : -turned, c = cos(a), s = sin(a);
            p.xy -= vertexTangent.xy;
            p.xy = vec2(p.x * c - p.y * s, p.x * s + p.y * c) + vertexTangent.xy;
            n.xy = vec2(n.x * c - n.y * s, n.x * s + n.y * c);
        }
    }
    vec3 scale = vec3(length(m[0].xyz), length(m[1].xyz), length(m[2].xyz));
    vec4 w = m * vec4(p, 1.0);
    wpos = w.xyz;
#ifdef DEPTH
    cloud = 1.0;
#else
    cloud = cloudAt(wpos.xz);
#endif
    lpos = p;
    nrm = mat3(m) * (n / (scale * scale));
    tint = vertexColor;
    layer = vertexTexCoord2.x;
    open = vertexTexCoord2.y;
    gl_Position = mvp * w;
}
)";

// Above the finished part of a building only its steel frame stands, a little ahead of the walls.
#define GC_FRAME R"(
bool missing(vec3 p, float top) {
    if (p.y < top || p.y < 0.075) return false;
    if (p.y > top + 0.55) return true;
    vec3 g = abs(fract(p / vec3(0.34, 0.27, 0.34)) - 0.5) * vec3(0.34, 0.27, 0.34);
    return min(g.x, min(g.y, g.z)) > 0.014;
}
)"

inline const char* kObjectFs = GC_FRAME R"(
in vec3 wpos, nrm, lpos;
in vec2 uv;
in float open;
in vec4 tint;
flat in float layer;
flat in vec3 extra;
in float cloud;
out vec4 finalColor;
uniform sampler2D texture0;        // embedded GLB base colour
uniform vec4 colDiffuse;           // team colour
uniform sampler2DArray matColour;  // colour, gloss
uniform sampler2DArray matDetail;  // normal, shade, metal
vec3 sky(vec3 d) {
    vec3 up = mix(vec3(0.62, 0.60, 0.55), vec3(0.17, 0.30, 0.52), smoothstep(0.0, 0.55, d.y));
    return mix(vec3(0.30, 0.235, 0.165), up, smoothstep(-0.06, 0.05, d.y)) + vec3(1.0, 0.85, 0.6) * pow(max(dot(d, SUN), 0.0), 24.0) * 0.5;
}
void main() {
#ifdef UNFINISHED              // only then: a program that may leave points out hides less of what lies behind
    if (missing(lpos, extra.y)) discard;
#endif
    vec4 skin = texture(matColour, vec3(uv, layer)), fine = texture(matDetail, vec3(uv, layer));
    if (layer < 0.0) {
        skin = vec4(texture(texture0, uv).rgb, 0.38);
        fine = vec4(0.5, 0.5, 1.0, 0.36);
    }
    vec3 n = normalize(nrm), c = pow(tint.rgb * skin.rgb, vec3(2.2)), glow = vec3(0);
    float gloss = skin.a, metal = fine.a, ao = open * mix(1.0, fine.b, 0.8);

    // Surface relief: the texture's own directions are found from how it runs across the screen.
    vec3 px = dFdx(wpos), py = dFdy(wpos);
    vec2 tx = dFdx(uv), ty = dFdy(uv);
    vec3 a = cross(py, n), b = cross(n, px), T = a * tx.x + b * ty.x, B = a * tx.y + b * ty.y;
    float size = max(dot(T, T), dot(B, B));
    if (size > 0.0) { vec2 r = fine.xy * 2.0 - 1.0; n = normalize(n + (T * r.x + B * r.y) * inversesqrt(size)); }

    if (tint.a > 0.75) c = pow(colDiffuse.rgb, vec3(2.2)) * pow(skin.rgb, vec3(2.2)) * 1.05;
    else if (tint.a > 0.4) {  // the owner's paint, as light or dark as the part it covers
        float light = dot(pow(tint.rgb, vec3(2.2)), vec3(0.333));
        c = mix(c, (pow(colDiffuse.rgb, vec3(2.2)) + 0.012) * pow(skin.rgb, vec3(2.2)) * min(light * 2.6, 1.25), 0.86);
    }
    else if (tint.a > 0.12) glow = pow(tint.rgb, vec3(2.2)) * 1.3;

    // Desert dust gathers low down and in broad patches.
    float dust = noise(lpos.xz * 6.0 + lpos.y * 5.0) * 0.5 + noise(lpos.xz * 23.0 + lpos.yy * 17.0) * 0.5;
    float dirt = clamp((0.42 - lpos.y) * 0.9 + 0.12, 0.05, 0.42) * smoothstep(0.30, 0.75, dust) * (0.45 + 0.55 * max(n.y, 0.0));
    if (extra.y > 1500.0) dirt = 0.0;  // ships: salt and rust instead
    dirt *= 1.0 - 0.72 * smoothstep(0.85, 0.97, n.y) * (1.0 - smoothstep(0.10, 0.16, lpos.y));  // yards and runways are swept
    c = mix(c, vec3(0.42, 0.31, 0.19), dirt);
    if (extra.y > 1500.0) {
        float run = smoothstep(0.60, 0.82, noise(vec2(lpos.x * 34.0, lpos.y * 5.0 + lpos.z))) * (1.0 - abs(n.y)) * smoothstep(0.26, 0.05, lpos.y);
        c = mix(c, vec3(0.20, 0.085, 0.035), run * 0.38) * mix(0.62, 1.0, smoothstep(-0.01, 0.06, lpos.y));
        c *= 0.90 + 0.20 * dust;
    }
    gloss *= 1.0 - dirt; metal *= 1.0 - dirt;
    if (extra.x > 0.0) {
        float soot = smoothstep(0.80 - extra.x * 0.8, 1.0 - extra.x * 0.5, noise(lpos.xz * 5.0 + lpos.y * 4.0) * 0.75 + dust * 0.25) * min(1.0, extra.x * 1.3);
        c = mix(c, vec3(0.018, 0.016, 0.015), soot * 0.9);
        gloss *= 1.0 - soot; metal *= 1.0 - soot; glow *= 1.0 - extra.x;
    }
    if (extra.y < 100.0) {
        if (lpos.y > extra.y && lpos.y > 0.075) { c = vec3(0.30, 0.12, 0.05); metal = 0.0; gloss = 0.2; }
        else if (extra.y - lpos.y < 0.03) glow += vec3(1.0, 0.62, 0.18) * 0.7;
    }

    vec3 v = normalize(viewPos - wpos), h = normalize(SUN + v), f0 = mix(vec3(0.04), c, metal);
    float nl = max(dot(n, SUN), 0.0), nv = max(dot(n, v), 0.05), nh = max(dot(n, h), 0.0), rough = max(1.0 - gloss, 0.08);
    float sun = castAt(wpos, max(dot(normalize(nrm), SUN), 0.0)) * cloud * smoothstep(-0.02, 0.10, dot(normalize(nrm), SUN));
    vec3 day = vec3(1.62, 1.42, 1.13) * sun * nl * mix(1.0, ao, 0.35);
    vec3 ambient = mix(vec3(0.27, 0.215, 0.155), vec3(0.32, 0.39, 0.50), n.y * 0.5 + 0.5) * ao;
    vec3 fire = lampsAt(wpos, n);
    vec3 body = c * (1.0 - metal) * (day + ambient + fire);
    float a2 = rough * rough * rough * rough, q = nh * nh * (a2 - 1.0) + 1.0;
    float lobe = a2 / (q * q) * 0.25 / mix(nl * nv, 1.0, rough * 0.5 + 0.25);
    vec3 fr = f0 + (max(vec3(gloss), f0) - f0) * pow(1.0 - nv, 5.0);
    vec3 r = reflect(-v, n);
    vec3 mirror = mix(sky(r), ambient * 1.25, rough * rough) * mix(ao, 1.0, 0.25);
    vec3 result = body + min(lobe, 6.0) * f0 * day + (mirror + fire * 0.5) * fr * mix(1.0, 0.55, rough) + glow;
    if (extra.z > 0.5) {
        vec3 g = extra.z < 1.5 ? vec3(0.25, 0.85, 0.42) : vec3(0.95, 0.22, 0.16);
        finalColor = vec4(paint(mix(pow(min(result, 1.0), vec3(1.0 / 2.2)), g, 0.5)), 0.74);
        return;
    }
    finalColor = vec4(finish(result, wpos), 1.0);
}
)";

inline const char* kDepthFs = GC_FRAME R"(
in vec3 lpos;
flat in vec3 extra;
void main() {
#ifdef UNFINISHED
    if (missing(lpos, extra.y)) discard;
#endif
}
)";

// ---------------------------------------------------------------- the enhanced level only (see Picture)

// Smoke, fire, tracers, rings and tracks. How to draw each comes in the place of its normal: x/z how softly it meets solid
// things, y/z 0 for a plain colour, 1 for something lit by the sun, more for something that shines itself.
inline const char* kEffectVs = R"(
in vec3 vertexPosition;
in vec3 vertexNormal;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec3 wpos;
out vec2 uv, way;
out vec4 tint;
void main() {
    wpos = vertexPosition;
    uv = vertexTexCoord;
    tint = vertexColor;
    way = vertexNormal.z > 0.001 ? vertexNormal.xy / vertexNormal.z : vec2(0.0);
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
)";

#define GC_DISTANCE R"(
uniform vec4 lens;            // near, far, seen sideways and upwards at a distance of 1
float away(float depth) { return 2.0 * lens.x * lens.y / (lens.y + lens.x - (depth * 2.0 - 1.0) * (lens.y - lens.x)); }
)"

inline const char* kEffectFs = GC_DISTANCE R"(
in vec3 wpos;
in vec2 uv, way;
in vec4 tint;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform sampler2D farMap;     // half the size
void main() {
    vec4 t = texture(texture0, uv) * colDiffuse * tint;
    vec3 c = pow(t.rgb, vec3(2.2));
    if (way.x > 0.0) t.a *= clamp((texelFetch(farMap, ivec2(gl_FragCoord.xy) / 2, 0).r - away(gl_FragCoord.z)) / way.x, 0.0, 1.0);
    if (way.y > 1.5) c *= way.y;
    else if (way.y > 0.5) c *= vec3(0.36, 0.37, 0.40) + vec3(0.92, 0.84, 0.72) * cloudAt(wpos.xz) + lampsAt(wpos, vec3(0, 1, 0));
    finalColor = vec4(c, t.a);
}
)";

inline const char* kScreenVs = R"(
in vec3 vertexPosition;
in vec2 vertexTexCoord;
out vec2 uv;
void main() { uv = vertexTexCoord; gl_Position = vec4(vertexPosition.xy, 0.0, 1.0); }
)";

// The distance of what is seen, in cells, at half the size.
inline const char* kFarFs = GC_DISTANCE R"(
out vec4 finalColor;
uniform sampler2DMS map0;
void main() { finalColor = vec4(away(texelFetch(map0, ivec2(gl_FragCoord.xy) * 2, 0).r)); }
)";

// How much of the sky is hidden near each point: eight looks around it, turned from pixel to pixel.
inline const char* kCornersFs = R"(
uniform vec4 lens;
in vec2 uv;
out vec4 finalColor;
uniform sampler2D map0;       // distance
uniform vec4 size;            // one pixel, reach in cells
vec3 at(vec2 p) { float z = texture(map0, p).r; return vec3((p * 2.0 - 1.0) * lens.zw * z, z); }
void main() {
    vec3 p = at(uv);
    vec3 l = p - at(uv - vec2(size.x, 0)), r = at(uv + vec2(size.x, 0)) - p, d = p - at(uv - vec2(0, size.y)), u = at(uv + vec2(0, size.y)) - p;
    vec3 n = normalize(cross(abs(u.z) < abs(d.z) ? u : d, abs(l.z) < abs(r.z) ? l : r));
    float reach = min(size.z / (p.z * lens.w * 2.0), 0.09), sum = 0.0;
    ivec2 g = ivec2(gl_FragCoord.xy) & 3;
    float turn = float((g.x * 5 + g.y * 11 + (g.x ^ g.y) * 3) & 15) * 0.3927;
    for (int i = 0; i < 8; ++i) {
        float a = float(i) * 2.4 + turn, k = (float(i) + 0.6) / 8.0;
        vec3 v = at(uv + vec2(cos(a) * lens.w / lens.z, sin(a)) * k * reach) - p;
        float vv = dot(v, v), near = max(1.0 - vv / (size.z * size.z), 0.0);
        sum += near * clamp((dot(v, n) - 0.0015 * p.z) / sqrt(vv + 0.0004), 0.0, 1.0);
    }
    finalColor = vec4(clamp(1.0 - sum / 8.0 * 1.9, 0.0, 1.0));
}
)";

inline const char* kSoftenFs = R"(
in vec2 uv;
out vec4 finalColor;
uniform sampler2D map0, map1; // corners, distance
uniform vec4 size;
void main() {
    float z = texture(map1, uv).r, sum = 0.0, all = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 p = uv + vec2(i % 2 == 0 ? -0.5 : 1.5, i < 2 ? -0.5 : 1.5) * size.xy;  // between points: four looks for sixteen
        float w = 0.02 + max(0.0, 1.0 - abs(texture(map1, p).r - z) * 5.0);
        sum += texture(map0, p).r * w;
        all += w;
    }
    finalColor = vec4(sum / all);
}
)";

inline const char* kDarkenFs = R"(
in vec2 uv;
out vec4 finalColor;
uniform sampler2D map0;
void main() { finalColor = vec4(mix(vec3(0.20, 0.19, 0.20), vec3(1.0), texture(map0, uv).r), 1.0); }
)";

inline const char* kShrinkFs = R"(
in vec2 uv;
out vec4 finalColor;
uniform sampler2D map0;
uniform vec4 size;            // one pixel, first step
void main() {
    vec3 c = vec3(0.0);
    for (int i = 0; i < 4; ++i) {
        vec3 t = min(texture(map0, uv + vec2(i % 2 == 0 ? -1.0 : 1.0, i < 2 ? -1.0 : 1.0) * size.xy).rgb, vec3(12.0));
        if (size.z > 0.5) { float b = max(t.r, max(t.g, t.b)); t *= max(b - 1.05, 0.0) / max(b, 0.001); }
        c += t * 0.25;
    }
    finalColor = vec4(c, 1.0);
}
)";

inline const char* kGrowFs = R"(
in vec2 uv;
out vec4 finalColor;
uniform sampler2D map0;
uniform vec4 size;
void main() {
    vec3 c = vec3(0.0);
    for (int i = 0; i < 4; ++i) c += texture(map0, uv + vec2(i % 2 == 0 ? -0.75 : 0.75, i < 2 ? -0.75 : 0.75) * size.xy).rgb * 0.25;
    finalColor = vec4(c, 1.0);
}
)";

inline const char* kFilmFs = R"(
in vec2 uv;
out vec4 finalColor;
uniform sampler2D map0, map1; // light, glow
uniform vec4 size;            // one pixel, width over height
vec3 film(vec3 x) {          // very bright things turn pale, as they do for an eye or a camera
    x *= vec3(0.665, 0.600, 0.560);
    float top = max(x.r, max(x.g, x.b));
    x = mix(x, vec3(top), 0.55 * smoothstep(0.9, 5.0, top));
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
float chance(vec2 p) { p = fract(p * vec2(0.1031, 0.1030)); p += dot(p, p.yx + 33.33); return fract((p.x + p.y) * p.x * 7.13); }
void main() {
    vec3 c = film(texture(map0, uv).rgb + texture(map1, uv).rgb * 0.22);
    vec3 round = vec3(0.0);   // a little crisper than it was drawn
    round += film(texture(map0, uv + vec2(size.x, 0)).rgb) + film(texture(map0, uv - vec2(size.x, 0)).rgb);
    round += film(texture(map0, uv + vec2(0, size.y)).rgb) + film(texture(map0, uv - vec2(0, size.y)).rgb);
    c = max(c + (c - round * 0.25) * 0.22, 0.0);
    float grey = dot(c, vec3(0.30, 0.59, 0.11));
    c = mix(vec3(grey), c, 1.10);
    vec2 q = (uv - 0.5) * vec2(size.z * 0.62, 1.0);
    c *= 1.0 - 0.20 * smoothstep(0.25, 0.75, length(q));
    finalColor = vec4(pow(max(c, 0.0), vec3(1.0 / 2.2)) + (chance(gl_FragCoord.xy) - 0.5) / 255.0, 1.0);
}
)";
