// GLSL 3.30 sources. Lighting is computed in linear colour and written back as sRGB.
#pragma once

inline const char* kGlslCommon = R"(
uniform sampler2D texture2;   // fog of war: 0 unknown, 0.5 explored, 1 visible
uniform sampler2D shadowMap;
uniform mat4 lightVP;
uniform vec3 viewPos;
uniform vec2 mapSize;
uniform vec4 misc;            // time, camera distance, shadows on, fog on
const vec3 SUN = vec3(-0.5145, 0.7409, -0.4322);

float hash(vec2 p) { p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float shadowAt(vec3 p, float facing) {
    if (misc.z < 0.5) return 1.0;
    vec4 c = lightVP * vec4(p, 1.0);
    vec3 q = c.xyz / c.w * 0.5 + 0.5;
    vec2 e = abs(q.xy - 0.5);
    float edge = 1.0 - smoothstep(0.42, 0.5, max(e.x, e.y));
    if (edge <= 0.0) return 1.0;
    float bias = 0.0006 + 0.0014 * (1.0 - facing), s = 0.0;
#ifdef PHONE  // a quarter of the work: the four nearest points
    vec2 at = q.xy * SHADOW - 0.5, base = floor(at), f = at - base;
    vec4 d = vec4(texelFetch(shadowMap, ivec2(base), 0).r, texelFetch(shadowMap, ivec2(base) + ivec2(1, 0), 0).r, texelFetch(shadowMap, ivec2(base) + ivec2(0, 1), 0).r, texelFetch(shadowMap, ivec2(base) + ivec2(1, 1), 0).r);
    vec4 open = step(vec4(q.z - bias * 1.6), d);
    return mix(1.0, mix(mix(open.x, open.y, f.x), mix(open.z, open.w, f.x), f.y), edge);
#else
    vec2 at = q.xy * SHADOW - 0.5, base = floor(at), f = at - base;
    for (int x = -1; x <= 2; ++x) for (int y = -1; y <= 2; ++y) {  // outer rows fade with the position: no steps
        float w = (x < 0 ? 1.0 - f.x : x > 1 ? f.x : 1.0) * (y < 0 ? 1.0 - f.y : y > 1 ? f.y : 1.0);
        s += q.z - bias > texelFetch(shadowMap, ivec2(base) + ivec2(x, y), 0).r ? 0.0 : w;
    }
    return mix(1.0, s / 9.0, edge);
#endif
}
vec3 lit(vec3 albedo, vec3 n, vec3 p) {
    float d = max(dot(n, SUN), 0.0);
    vec3 ambient = mix(vec3(0.20, 0.17, 0.14), vec3(0.30, 0.36, 0.46), n.y * 0.5 + 0.5);
    return albedo * (ambient + d * shadowAt(p, d) * vec3(1.42, 1.26, 1.02));
}
vec3 finish(vec3 c, vec3 p) {
    if (misc.w > 0.5) {
        vec2 uv = p.xz / mapSize, o = vec2(1.5, 0.0) / mapSize.x;
        float v = (texture(texture2, uv + o.xy).r + texture(texture2, uv - o.xy).r + texture(texture2, uv + o.yx).r + texture(texture2, uv - o.yx).r) * 0.25;
        float g = dot(c, vec3(0.30, 0.59, 0.11));
        vec3 known = mix(vec3(g), c, 0.6) * vec3(0.30, 0.33, 0.40), dark = vec3(g) * vec3(0.055, 0.075, 0.115);
        c = v < 0.5 ? mix(dark, known, v * 2.0) : mix(known, c, v * 2.0 - 1.0);
    }
    vec3 over = max(c - 0.6, 0.0);  // bright parts roll off instead of clipping
    return pow(min(c, 0.6) + 0.4 * (1.0 - exp(-over / 0.4)), vec3(1.0 / 2.2));
}
)";

inline const char* kTerrainVs = R"(
in vec3 vertexPosition;
uniform mat4 mvp;
out vec3 wpos;
void main() { wpos = vertexPosition; gl_Position = mvp * vec4(vertexPosition, 1.0); }
)";

inline const char* kTerrainFs = R"(
in vec3 wpos;
out vec4 finalColor;
uniform sampler2D texture0;   // ground colour
uniform sampler2D texture1;   // surface normals
uniform sampler2DArray matColour, matDetail;
void main() {
    vec2 uv = wpos.xz / mapSize, q = wpos.xz;
    vec3 raw = texture(texture0, uv).rgb, nt = texture(texture1, uv).rgb * 2.0 - 1.0;
    vec3 a = pow(raw, vec3(2.2)), n = normalize(vec3(nt.x, nt.z, nt.y));
    float far = distance(viewPos, wpos), close = 1.0 - smoothstep(45.0, 130.0, far);
    float sea = smoothstep(-0.015, 0.05, raw.b - raw.r);
    vec3 c;
    if (sea < 0.999) {
        float sand = smoothstep(0.37, 0.50, (raw.r - raw.b) / max(raw.r, 0.01));
        float broad = noise(q * 0.45) * 0.6 + noise(q * 1.3) * 0.4;
        vec3 land = a * (0.86 + 0.28 * broad);
        vec3 m = n;
        if (close > 0.0) {
            float e = 0.03, h = noise(q * 7.0), hx = noise((q + vec2(e, 0)) * 7.0), hz = noise((q + vec2(0, e)) * 7.0);
            land *= 1.0 + close * (h - 0.5) * 0.20;
            m.xz -= vec2(hx - h, hz - h) * close * (0.9 - 0.4 * sand);
            // Pebbles, grit and small ripples, laid twice at different sizes so that no repeat shows.
            vec2 g1 = q * 0.62, g2 = vec2(q.y, -q.x) * 0.23 + 0.37;
            float near = 1.0 - smoothstep(14.0, 60.0, far), which = smoothstep(0.35, 0.65, noise(q * 0.7 + 11.0));
            vec4 s1 = mix(texture(matColour, vec3(g1, 17)), texture(matColour, vec3(g2, 17)), which);
            vec2 r1 = mix(texture(matDetail, vec3(g1, 17)).xy, texture(matDetail, vec3(g2, 17)).yx, which) * 2.0 - 1.0;
            land *= mix(1.0, 0.25 + 0.88 * s1.g, close);
            m.xz += r1 * near * (0.85 - 0.35 * sand);
            // Wind ripples on the sand seas.
            float phase = (q.x * 0.83 + q.y * 0.42 + broad * 1.7) * 11.0;
            m.xz += vec2(0.83, 0.42) * cos(phase) * 0.13 * sand * close;
            land *= 1.0 + sin(phase) * 0.05 * sand * close;
        }
        float rock = smoothstep(0.05, 0.24, 1.0 - n.y);
        vec3 stone = vec3(0.17, 0.125, 0.09) * (0.65 + 0.8 * noise(vec2(wpos.y * 9.0 + broad * 3.0, q.x * 0.7)));
        land = mix(land, stone, rock * 0.55);
        c = lit(land, normalize(m), wpos);
    }
    if (sea > 0.001) {
        float t = misc.x;
        vec2 w = vec2(noise(q * 2.3 + t * 0.35) - noise(q * 2.3 + 7.7 - t * 0.30), noise(q * 2.1 - t * 0.33 + 3.1) - noise(q * 2.6 + t * 0.28 + 9.2)) * 0.10;
        vec2 turn1 = mat2(0.80, 0.60, -0.60, 0.80) * q, turn2 = mat2(0.45, -0.89, 0.89, 0.45) * q;  // so that no lattice shows
        float chop = 1.0 - smoothstep(12.0, 60.0, far);
        w += vec2(noise(turn1 * 11.0 + t * 0.9) - noise(turn2 * 12.0 - t * 0.8), noise(turn1 * 13.0 - t * 0.7) - noise(turn2 * 10.0 + t * 0.85)) * 0.16 * chop;
        float fine = 1.0 - smoothstep(5.0, 26.0, far);  // ripples on the waves, close up
        if (fine > 0.0) w = w * (1.0 - 0.3 * fine) + vec2(noise(turn1 * 37.0 + t * 1.7) - noise(turn2 * 41.0 - t * 1.5), noise(turn1 * 43.0 - t * 1.6) - noise(turn2 * 34.0 + t * 1.8)) * 0.20 * fine;
        vec3 wn = normalize(vec3(w.x, 1.0, w.y));
        vec3 v = normalize(viewPos - wpos);
        float fres = 0.03 + 0.5 * pow(1.0 - max(dot(v, wn), 0.0), 4.0);
        float spec = pow(max(dot(reflect(-SUN, wn), v), 0.0), 160.0) * close * mix(0.55, 0.30, fine);
        vec3 water = mix(lit(a * 1.15, wn, wpos), vec3(0.34, 0.45, 0.56), fres) + spec * vec3(1.0, 0.9, 0.7);
        float foam = (1.0 - abs(sea * 2.0 - 1.0)) * (0.45 + 0.55 * noise(q * 6.0 + t * 0.5)) * close;
        water = mix(water, vec3(0.75, 0.80, 0.80), foam * 0.55);
        c = sea > 0.999 ? water : mix(c, water, sea);
    }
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
void cityGround(float far) {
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
    float dash = out2.x > 0.0 ? step(0.5, fract(k.y * 5.0)) * (1.0 - smoothstep(0.012, 0.012 + px, mid.x)) : step(0.5, fract(k.x * 5.0)) * (1.0 - smoothstep(0.012, 0.012 + px, mid.y));
    tar = mix(tar, vec3(0.36, 0.34, 0.29), dash * (1.0 - cross2) * close * min(1.0, 0.03 / px));
    vec3 c = mix(mix(lot, vec3(0.46, 0.43, 0.37), walk), tar, street);
    float alpha = smoothstep(0.02, 0.30, town + (noise(wpos.xz * 2.1) - 0.5) * 0.35) * smoothstep(0.02, 0.10, town);
    finalColor = vec4(finish(lit(c, vec3(0, 1, 0), wpos), wpos), alpha * mix(0.96, 0.72, smoothstep(60.0, 260.0, far)));
}
void main() {
    float far = distance(viewPos, wpos), side = abs(k.y);
    if (k.z > 2.5) { cityGround(far); return; }
    if (k.z < 0.5) {
        float glow = 1.0 - side;
        float dash = far < 160.0 ? step(0.35, fract(k.x * 1.2)) : 1.0;
        finalColor = vec4(vec3(0.93, 0.72, 0.30), glow * dash * 0.85);
        return;
    }
    vec3 c = vec3(0.055, 0.053, 0.050) * (0.85 + 0.3 * noise(wpos.xz * 14.0));
    float close = 1.0 - smoothstep(30.0, 70.0, far);
    float px = max(fwidth(k.y), 0.001);  // one pixel, measured across the road
    if (k.z < 1.5) c = mix(c, vec3(0.62, 0.55, 0.36), close * (1.0 - smoothstep(0.05 - px, 0.05 + px, side)) * min(1.0, 0.1 / px) * step(0.45, fract(k.x * 2.6)));
    c = mix(c, vec3(0.42, 0.40, 0.36), close * smoothstep(0.80 - px, 0.80, side) * (1.0 - smoothstep(0.86, 0.86 + px, side)) * min(1.0, 0.06 / px));
    float alpha = (1.0 - smoothstep(min(0.86, 1.0 - 2.0 * px), 1.0, side)) * (k.z < 1.5 ? 0.95 : 0.80) * mix(1.0, 0.62, smoothstep(120.0, 380.0, far));
    finalColor = vec4(finish(lit(c, vec3(0, 1, 0), wpos), wpos), alpha);
}
)";

inline const char* kObjectVs = R"(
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
void main() {
    extra = vec3(instanceTransform[0].w, instanceTransform[1].w, instanceTransform[2].w);
    mat4 m = instanceTransform;
    float phase = m[3].w;  // distance driven or time run
    m[0].w = 0.0; m[1].w = 0.0; m[2].w = 0.0; m[3].w = 1.0;
    vec3 p = vertexPosition, n = vertexNormal;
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
out vec4 finalColor;
uniform vec4 colDiffuse;           // team colour
uniform sampler2DArray matColour;  // colour, gloss
uniform sampler2DArray matDetail;  // normal, shade, metal
vec3 sky(vec3 d) {
    vec3 up = mix(vec3(0.62, 0.60, 0.55), vec3(0.17, 0.30, 0.52), smoothstep(0.0, 0.55, d.y));
    return mix(vec3(0.30, 0.235, 0.165), up, smoothstep(-0.06, 0.05, d.y)) + vec3(1.0, 0.85, 0.6) * pow(max(dot(d, SUN), 0.0), 24.0) * 0.5;
}
void main() {
    if (missing(lpos, extra.y)) discard;
    vec4 skin = texture(matColour, vec3(uv, layer)), fine = texture(matDetail, vec3(uv, layer));
    vec3 n = normalize(nrm), c = pow(tint.rgb * skin.rgb, vec3(2.2)), glow = vec3(0);
    float gloss = skin.a, metal = fine.a, ao = open * mix(1.0, fine.b, 0.8);

    // Surface relief: the texture's own directions are found from how it runs across the screen.
    vec3 px = dFdx(wpos), py = dFdy(wpos);
    vec2 tx = dFdx(uv), ty = dFdy(uv);
    vec3 a = cross(py, n), b = cross(n, px), T = a * tx.x + b * ty.x, B = a * tx.y + b * ty.y;
    float size = max(dot(T, T), dot(B, B));
    if (size > 0.0) { vec2 r = fine.xy * 2.0 - 1.0; n = normalize(n + (T * r.x + B * r.y) * inversesqrt(size)); }

    if (tint.a > 0.75) c = pow(colDiffuse.rgb, vec3(2.2)) * pow(skin.rgb, vec3(2.2)) * 1.05;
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
    float sun = shadowAt(wpos, max(dot(normalize(nrm), SUN), 0.0)) * smoothstep(-0.02, 0.10, dot(normalize(nrm), SUN));
    vec3 day = vec3(1.62, 1.42, 1.13) * sun * nl * mix(1.0, ao, 0.35);
    vec3 ambient = mix(vec3(0.27, 0.215, 0.155), vec3(0.32, 0.39, 0.50), n.y * 0.5 + 0.5) * ao;
    vec3 body = c * (1.0 - metal) * (day + ambient);
    float a2 = rough * rough * rough * rough, q = nh * nh * (a2 - 1.0) + 1.0;
    float lobe = a2 / (q * q) * 0.25 / mix(nl * nv, 1.0, rough * 0.5 + 0.25);
    vec3 fr = f0 + (max(vec3(gloss), f0) - f0) * pow(1.0 - nv, 5.0);
    vec3 r = reflect(-v, n);
    vec3 mirror = mix(sky(r), ambient * 1.25, rough * rough) * mix(ao, 1.0, 0.25);
    vec3 result = body + min(lobe, 6.0) * f0 * day + mirror * fr * mix(1.0, 0.55, rough) + glow;
    if (extra.z > 0.5) {
        vec3 g = extra.z < 1.5 ? vec3(0.25, 0.85, 0.42) : vec3(0.95, 0.22, 0.16);
        finalColor = vec4(mix(pow(min(result, 1.0), vec3(1.0 / 2.2)), g, 0.5), 0.74);
        return;
    }
    finalColor = vec4(finish(result, wpos), 1.0);
}
)";

inline const char* kDepthFs = GC_FRAME R"(
in vec3 lpos;
flat in vec3 extra;
void main() { if (missing(lpos, extra.y)) discard; }
)";
