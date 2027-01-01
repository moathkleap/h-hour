#include "Builder.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <string>
#include <tuple>
#include <unordered_map>

namespace {
Vector3 add(Vector3 a, Vector3 b) { return Vector3Add(a, b); }
Vector3 sub(Vector3 a, Vector3 b) { return Vector3Subtract(a, b); }
Vector3 mul(Vector3 a, float s) { return Vector3Scale(a, s); }
Vector3 mid(Vector3 a, Vector3 b) { return mul(add(a, b), 0.5f); }
}  // namespace

// ---------------------------------------------------------------- basic faces

void Builder::tri(Vector3 a, Vector3 b, Vector3 d, Vector3 na, Vector3 nb, Vector3 nd, Vector2 ta, Vector2 tb, Vector2 td, Paint c) {
    v.push_back({place(a), turn(na), ta, c, motion_, 1});
    v.push_back({place(b), turn(nb), tb, c, motion_, 1});
    v.push_back({place(d), turn(nd), td, c, motion_, 1});
}

void Builder::face(const std::vector<Vector3>& p, Vector3 inside, Paint c, const Vector2* uv) {
    Vector3 n{0, 0, 0}, centre{0, 0, 0};
    for (size_t i = 0; i < p.size(); ++i) {  // Newell's method copes with repeated points
        const Vector3 a = p[i], b = p[(i + 1) % p.size()];
        n = add(n, {(a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)});
        centre = add(centre, mul(a, 1.0f / static_cast<float>(p.size())));
    }
    if (Vector3Length(n) < 1e-9f) return;
    n = Vector3Normalize(n);
    const bool flip = Vector3DotProduct(n, sub(centre, inside)) < 0;
    if (flip) n = Vector3Negate(n);
    const float t = 1 / kTile[c.m];
    const Vector3 across = std::fabs(n.y) > 0.72f ? Vector3{1, 0, 0} : Vector3Normalize({n.z, 0, -n.x});
    const auto map = [&](size_t i) -> Vector2 {
        if (uv) return uv[i];
        if (std::fabs(n.y) > 0.72f) return {p[i].x * t, p[i].z * t};
        return {Vector3DotProduct(p[i], across) * t, -p[i].y * t};
    };
    for (size_t i = 1; i + 1 < p.size(); ++i) {
        const size_t j = flip ? i + 1 : i, k = flip ? i : i + 1;
        tri(p[0], p[j], p[k], n, n, n, map(0), map(j), map(k), c);
    }
}

void Builder::sheet(Vector3 a, Vector3 b, Vector3 d, Vector3 e, Paint c) {
    const Vector3 n = Vector3Normalize(Vector3CrossProduct(sub(b, a), sub(d, a))), o = mul(add(a, d), 0.5f);
    face({a, b, d, e}, sub(o, n), c);
    face({a, b, d, e}, add(o, n), c);
}

void Builder::box(Vector3 base, Vector3 size, Paint c, float bevel) { slab(base, size, c, c, bevel); }

void Builder::slab(Vector3 base, Vector3 size, Paint side, Paint top, float bevel) {
    const Vector3 h = mul(size, 0.5f), o{base.x, base.y + h.y, base.z};
    if (std::max({size.x, size.y, size.z}) < coarse) return;
    const float c = coarse > 0 ? 0 : std::min(bevel, 0.3f * std::min({size.x, size.y, size.z}));
    // The point of corner (sx, sy, sz) that lies on the face across the given axis.
    const auto at = [&](float sx, float sy, float sz, int axis) {
        return Vector3{o.x + sx * (h.x - (axis == 0 ? 0 : c)), o.y + sy * (h.y - (axis == 1 ? 0 : c)), o.z + sz * (h.z - (axis == 2 ? 0 : c))};
    };
    const bool buried = base.y < 0.06f;
    for (float s : {-1.0f, 1.0f}) {
        face({at(s, -1, -1, 0), at(s, 1, -1, 0), at(s, 1, 1, 0), at(s, -1, 1, 0)}, o, side);
        face({at(-1, -1, s, 2), at(1, -1, s, 2), at(1, 1, s, 2), at(-1, 1, s, 2)}, o, side);
        if (s > 0 || !buried) face({at(-1, s, -1, 1), at(1, s, -1, 1), at(1, s, 1, 1), at(-1, s, 1, 1)}, o, s > 0 ? top : side);
    }
    if (c <= 0) return;
    for (float a : {-1.0f, 1.0f})
        for (float b : {-1.0f, 1.0f}) {
            face({at(a, -1, b, 0), at(a, 1, b, 0), at(a, 1, b, 2), at(a, -1, b, 2)}, o, side);                       // upright edges
            if (a > 0 || !buried) {
                face({at(-1, a, b, 1), at(1, a, b, 1), at(1, a, b, 2), at(-1, a, b, 2)}, o, a > 0 ? top : side);      // edges along x
                face({at(b, a, -1, 1), at(b, a, 1, 1), at(b, a, 1, 0), at(b, a, -1, 0)}, o, a > 0 ? top : side);      // edges along z
                for (float d : {-1.0f, 1.0f}) face({at(d, a, b, 0), at(d, a, b, 1), at(d, a, b, 2)}, o, a > 0 ? top : side);
            }
        }
}

void Builder::loft(const std::vector<Vector2>& low, const std::vector<Vector2>& high, float y0, float y1, Paint side, Paint top) {
    const size_t n = low.size();
    std::vector<Vector3> a(n), b(n);
    Vector3 o{0, (y0 + y1) / 2, 0};
    for (size_t i = 0; i < n; ++i) {
        a[i] = {low[i].x, y0, low[i].y};
        b[i] = {high[i].x, y1, high[i].y};
        o.x += (low[i].x + high[i].x) / static_cast<float>(2 * n);
        o.z += (low[i].y + high[i].y) / static_cast<float>(2 * n);
    }
    for (size_t i = 0; i < n; ++i) face({a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]}, o, side);
    face(b, o, top);
    if (y0 > 0.06f) face(a, o, side);
}

void Builder::hull(const std::vector<Vector2>& s, float half, Paint c, float from, float lean) {
    const size_t n = s.size();
    std::vector<Vector3> l(n), r(n);
    Vector3 o{0, 0, 0};
    for (size_t i = 0; i < n; ++i) {
        const float w = s[i].y > from ? half - lean : half;
        l[i] = {s[i].x, s[i].y, -w};
        r[i] = {s[i].x, s[i].y, w};
        o = add(o, {s[i].x / static_cast<float>(n), s[i].y / static_cast<float>(n), 0});
    }
    for (size_t i = 0; i < n; ++i) face({l[i], l[(i + 1) % n], r[(i + 1) % n], r[i]}, o, c);
    // Sides may be bent where the lean starts, so they are fanned from their middle.
    for (const auto& e : {l, r}) {
        Vector3 m{0, 0, 0};
        for (const Vector3& p : e) m = add(m, mul(p, 1.0f / static_cast<float>(n)));
        for (size_t i = 0; i < n; ++i) face({m, e[i], e[(i + 1) % n]}, o, c);
    }
}

void Builder::tube(Vector3 a, Vector3 b, float r0, float r1, Paint c, int seg, bool caps) {
    if (coarse > 0) {
        const float r = std::max(r0, r1);
        if (r < coarse * 0.12f || (r < coarse * 0.27f && Vector3Distance(a, b) < coarse * 1.4f)) return;
        seg = std::min(seg, r > coarse * 1.4f ? 14 : 7);
    }
    const Vector3 axis = Vector3Normalize(sub(b, a));
    const Vector3 u = Vector3Normalize(Vector3CrossProduct(axis, std::fabs(axis.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0})), w = Vector3CrossProduct(u, axis);
    const float len = Vector3Distance(a, b), t = 1 / kTile[c.m], slope = (r0 - r1) / std::max(len, 1e-5f);
    const float round = std::max(1.0f, std::round(2 * PI * std::max(r0, r1) * t));  // whole repeats, so the seam does not show
    const auto dir = [&](int i) { const float k = 2 * PI * static_cast<float>(i) / static_cast<float>(seg); return add(mul(u, std::cos(k)), mul(w, std::sin(k))); };
    const auto spin = [&](int i) { return static_cast<float>(i) / static_cast<float>(seg) * (seg <= 4 ? 0.3f : round); };
    for (int i = 0; i < seg; ++i) {
        const Vector3 d = dir(i), e = dir(i + 1);
        const Vector3 p0 = add(a, mul(d, r0)), p1 = add(a, mul(e, r0)), q0 = add(b, mul(d, r1)), q1 = add(b, mul(e, r1));
        Vector3 n0 = Vector3Normalize(add(d, mul(axis, slope))), n1 = Vector3Normalize(add(e, mul(axis, slope)));
        if (seg <= 5) n0 = n1 = Vector3Normalize(add(n0, n1));
        const Vector2 t0{spin(i), 0}, t1{spin(i + 1), 0}, s0{spin(i), -len * t}, s1{spin(i + 1), -len * t};
        if (r0 > 0) tri(p1, p0, q0, n1, n0, n0, t1, t0, s0, c);
        if (r1 > 0) tri(p1, q0, q1, n1, n0, n1, t1, s0, s1, c);
        else if (r0 > 0) continue;
    }
    if (!caps) return;
    const float edge = std::min(0.12f, 0.3f);
    for (const auto& [o, r, n] : {std::tuple{a, r0, Vector3Negate(axis)}, std::tuple{b, r1, axis}}) {
        if (r <= 0) continue;
        std::vector<Vector3> p;
        for (int i = 0; i < seg; ++i) p.push_back(add(o, mul(dir(i), r)));
        face(p, sub(o, n), c);
        if (r < 0.05f || seg < 10) continue;
        std::vector<Vector3> in;  // a slightly raised lid gives large drums a visible rim
        for (int i = 0; i < seg; ++i) in.push_back(add(add(o, mul(n, r * 0.03f)), mul(dir(i), r * (1 - edge))));
        for (size_t i = 0; i < p.size(); ++i) face({p[i], p[(i + 1) % p.size()], in[(i + 1) % p.size()], in[i]}, sub(o, n), c);
        face(in, sub(o, n), c);
    }
}

void Builder::ball(Vector3 o, float r, Paint c, int seg, float squash, bool half) {
    if (coarse > 0) { if (r < coarse * 0.36f) return; seg = std::min(seg, 8); }
    const int rings = std::max(3, seg / (half ? 4 : 2));
    const float t = 1 / kTile[c.m], low = half ? 0 : -PI / 2;
    const auto n = [&](int i, int j) {
        const float a = 2 * PI * static_cast<float>(i) / static_cast<float>(seg), b = low + (PI / 2 - low) * static_cast<float>(j) / static_cast<float>(rings);
        return Vector3{std::cos(b) * std::cos(a), std::sin(b), std::cos(b) * std::sin(a)};
    };
    const auto p = [&](Vector3 d) { return Vector3{o.x + d.x * r, o.y + d.y * r * squash, o.z + d.z * r}; };
    const float round = std::max(1.0f, std::round(2 * PI * r * t));
    const auto uv = [&](int i, int j) { return Vector2{static_cast<float>(i) / static_cast<float>(seg) * round, -static_cast<float>(j) / static_cast<float>(rings) * r * 1.6f * t}; };
    const auto up = [&](Vector3 d) { return Vector3Normalize({d.x, d.y / squash, d.z}); };
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            const Vector3 a = n(i, j), b = n(i + 1, j), d = n(i + 1, j + 1), e = n(i, j + 1);
            if (j + 1 < rings) tri(p(a), p(e), p(d), up(a), up(e), up(d), uv(i, j), uv(i, j + 1), uv(i + 1, j + 1), c);
            if (j > 0 || half) tri(p(a), p(d), p(b), up(a), up(d), up(b), uv(i, j), uv(i + 1, j + 1), uv(i + 1, j), c);
            else tri(p(a), p(e), p(d), up(a), up(e), up(d), uv(i, j), uv(i, j + 1), uv(i + 1, j + 1), c);
        }
}

void Builder::beam(Vector3 a, Vector3 b, float w, Paint c) { tube(a, b, w * 0.707f, w * 0.707f, c, 4, false); }

void Builder::pipe(std::initializer_list<Vector3> path, float r, Paint c, int seg) {
    const std::vector<Vector3> p(path);
    for (size_t i = 0; i + 1 < p.size(); ++i) tube(p[i], p[i + 1], r, r, c, seg, i == 0 || i + 2 == p.size());
    for (size_t i = 1; i + 1 < p.size(); ++i) ball(p[i], r * 1.02f, c, seg);
}

void Builder::body(const std::vector<Rib>& s, Paint c, int seg) {
    if (coarse > 0) seg = std::min(seg, 10);
    const size_t rows = s.size();
    const float t = 1 / kTile[c.m];
    const auto at = [&](size_t j, int i) {
        const float a = 2 * PI * static_cast<float>(i) / static_cast<float>(seg), co = std::cos(a), si = std::sin(a), e = 2 / s[j].square;
        return Vector3{s[j].x, s[j].y + s[j].h * std::copysign(std::pow(std::fabs(si), e), si), s[j].z + s[j].w * std::copysign(std::pow(std::fabs(co), e), co)};
    };
    const auto normal = [&](size_t j, int i) {
        const size_t j0 = j ? j - 1 : 0, j1 = std::min(rows - 1, j + 1);
        const Vector3 centre{s[j].x, s[j].y, s[j].z}, along = sub(at(j1, i), at(j0, i));
        const size_t r = s[j].w + s[j].h > 0.004f ? j : j == 0 ? 1 : j - 1;  // a tip has no circumference of its own
        Vector3 n = Vector3CrossProduct(sub(at(r, i + 1), at(r, i - 1)), along);
        if (Vector3Length(n) < 1e-9f) return Vector3{0, 1, 0};
        n = Vector3Normalize(n);
        const Vector3 out = sub(at(r, i), {s[r].x, s[r].y, s[r].z});
        (void)centre;
        return Vector3DotProduct(n, out) < 0 ? Vector3Negate(n) : n;
    };
    for (size_t j = 0; j + 1 < rows; ++j)
        for (int i = 0; i < seg; ++i) {
            const Vector3 a = at(j, i), b = at(j, i + 1), d = at(j + 1, i + 1), e = at(j + 1, i);
            const Vector3 na = normal(j, i), nb = normal(j, i + 1), nd = normal(j + 1, i + 1), ne = normal(j + 1, i);
            const float girth = std::max(s[j].w + s[j].h, s[j + 1].w + s[j + 1].h) * 3.1f * t / static_cast<float>(seg);
            const Vector2 ta{a.x * t, girth * static_cast<float>(i)}, tb{b.x * t, girth * static_cast<float>(i + 1)}, td{d.x * t, tb.y}, te{e.x * t, ta.y};
            // Same winding whichever way the ribs run.
            const Vector3 face = Vector3CrossProduct(sub(b, a), sub(e, a));
            const bool flip = Vector3DotProduct(Vector3Length(face) > 1e-10f ? face : Vector3CrossProduct(sub(d, b), sub(e, b)), add(na, nd)) < 0;
            if (flip) { tri(a, e, b, na, ne, nb, ta, te, tb, c); tri(b, e, d, nb, ne, nd, tb, te, td, c); }
            else { tri(a, b, e, na, nb, ne, ta, tb, te, c); tri(b, d, e, nb, nd, ne, tb, td, te, c); }
        }
    for (const size_t j : {size_t{0}, rows - 1})
        if (s[j].w > 0.004f) {
            std::vector<Vector3> p;
            for (int i = 0; i < seg; ++i) p.push_back(at(j, i));
            const size_t in = j ? j - 1 : 1;
            face(p, {s[in].x, s[in].y, s[in].z}, c);
        }
}

void Builder::wing(const Chord& r, const Chord& q, Paint c, Vector3 up) {
    const auto rim = [&](const Chord& k) {
        const float x = k.at.x, m = k.front + (k.back - k.front) * 0.35f;
        return std::array<Vector3, 4>{Vector3{x + k.front, k.at.y, k.at.z}, add({x + m, k.at.y, k.at.z}, mul(up, k.thick / 2)), Vector3{x + k.back, k.at.y, k.at.z}, sub({x + m, k.at.y, k.at.z}, mul(up, k.thick / 2))};
    };
    const auto a = rim(r), b = rim(q);
    const Vector3 o = mul(add(mid(a[0], a[2]), mid(b[0], b[2])), 0.5f);
    for (size_t i = 0; i < 4; ++i) face({a[i], a[(i + 1) % 4], b[(i + 1) % 4], b[i]}, o, c);
    face({b[0], b[1], b[2], b[3]}, o, c);
}

void Builder::crate(Vector3 a, Vector3 b, float width, float height, Paint c) {
    const Vector3 f = Vector3Normalize(sub(b, a)), side = Vector3Normalize(Vector3CrossProduct(f, {0, 1, 0})), up = Vector3CrossProduct(side, f), o = mid(a, b);
    if (std::max({Vector3Distance(a, b), width, height}) < coarse) return;
    const auto p = [&](Vector3 e, float s, float u) { return add(e, add(mul(side, s * width / 2), mul(up, u * height / 2))); };
    for (float s : {-1.0f, 1.0f}) {
        face({p(a, s, -1), p(b, s, -1), p(b, s, 1), p(a, s, 1)}, o, c);
        face({p(a, -1, s), p(b, -1, s), p(b, 1, s), p(a, 1, s)}, o, c);
    }
    for (const Vector3& e : {a, b}) face({p(e, -1, -1), p(e, 1, -1), p(e, 1, 1), p(e, -1, 1)}, o, c);
}

// ---------------------------------------------------------------- compound parts

// A block of building: windows fit the walls exactly, and the roof sits behind a parapet.
void Builder::walls(Vector3 b, Vector3 s, Mat m, Paint tint, int floors, float cell, Paint roof, float parapet) {
    tint.m = m;
    const float hx = s.x / 2, hz = s.z / 2, y0 = b.y, y1 = b.y + s.y;
    const Vector3 o{b.x, b.y + s.y / 2, b.z}, c[4] = {{b.x - hx, 0, b.z - hz}, {b.x + hx, 0, b.z - hz}, {b.x + hx, 0, b.z + hz}, {b.x - hx, 0, b.z + hz}};
    for (int i = 0; i < 4; ++i) {
        const Vector3 p = c[i], q = c[(i + 1) % 4];
        const float n = std::max(1.0f, std::round(Vector3Distance(p, q) / cell)) / 4, f = static_cast<float>(floors) / 4, k = static_cast<float>(i) * 0.25f;
        const Vector2 uv[4] = {{k, f}, {k + n, f}, {k + n, 0}, {k, 0}};
        face({{p.x, y0, p.z}, {q.x, y0, q.z}, {q.x, y1, q.z}, {p.x, y1, p.z}}, o, tint, uv);
    }
    face({{c[0].x, y1, c[0].z}, {c[1].x, y1, c[1].z}, {c[2].x, y1, c[2].z}, {c[3].x, y1, c[3].z}}, o, roof);
    if (parapet <= 0) return;
    const Paint cap{tint.r, tint.g, tint.b, m == Glass ? Steel : Plaster, tint.mask};
    const float t = 0.035f;
    for (float k : {-1.0f, 1.0f}) {
        box({b.x, y1 - 0.02f, b.z + k * hz}, {s.x + t, parapet + 0.02f, t}, cap, 0.006f);
        box({b.x + k * hx, y1 - 0.02f, b.z}, {t, parapet + 0.02f, s.z + t}, cap, 0.006f);
    }
}

void Builder::lattice(Vector3 b, float h, float w0, float w1, int bays, float t, Paint c) {
    const auto at = [&](int corner, float k) {
        const float w = (w0 + (w1 - w0) * k) / 2;
        return Vector3{b.x + (corner == 0 || corner == 3 ? -w : w), b.y + h * k, b.z + (corner < 2 ? -w : w)};
    };
    for (int i = 0; i < 4; ++i) {
        beam(at(i, 0), at(i, 1), t, c);
        for (int j = 0; j < bays; ++j) {
            const float k0 = static_cast<float>(j) / static_cast<float>(bays), k1 = static_cast<float>(j + 1) / static_cast<float>(bays);
            const int n = (i + 1) % 4;
            beam(at(j % 2 ? i : n, k0), at(j % 2 ? n : i, k1), t * 0.6f, c);
            beam(at(i, k1), at(n, k1), t * 0.6f, c);
        }
    }
}

void Builder::truss(Vector3 a, Vector3 b, float depth, int bays, float t, Paint c) {
    const Vector3 down{0, -depth, 0};
    beam(a, b, t, c);
    beam(add(a, down), add(b, down), t, c);
    for (int i = 0; i < bays; ++i) {
        const Vector3 p = Vector3Lerp(a, b, static_cast<float>(i) / static_cast<float>(bays)), q = Vector3Lerp(a, b, static_cast<float>(i + 1) / static_cast<float>(bays));
        beam(i % 2 ? add(p, down) : p, i % 2 ? q : add(q, down), t * 0.7f, c);
    }
}

void Builder::railing(std::initializer_list<Vector3> path, float h, Paint c) {
    const std::vector<Vector3> p(path);
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        const int n = std::max(1, static_cast<int>(Vector3Distance(p[i], p[i + 1]) / 0.16f));
        for (float k : {0.55f, 1.0f}) beam(add(p[i], {0, h * k, 0}), add(p[i + 1], {0, h * k, 0}), 0.008f, c);
        for (int j = 0; j <= n; ++j) { const Vector3 q = Vector3Lerp(p[i], p[i + 1], static_cast<float>(j) / static_cast<float>(n)); beam(q, add(q, {0, h, 0}), 0.008f, c); }
    }
}

void Builder::ladder(Vector3 foot, float h, float facing, Paint c) {
    enter(foot, facing);
    for (float s : {-0.025f, 0.025f}) beam({0, 0, s}, {0, h, s}, 0.007f, c);
    for (float y = 0.04f; y < h; y += 0.05f) beam({0, y, -0.025f}, {0, y, 0.025f}, 0.005f, c);
    leave();
}

void Builder::wheel(float x, float z, float r, float width, float side, bool heavy) {
    if (stack_.empty()) motion(x, r, 1 / r);
    const float in = z - side * width / 2, out = z + side * width / 2;
    tube({x, r, in}, {x, r, out - side * width * 0.12f}, r, r, kRubber, 18);
    tube({x, r, out - side * width * 0.14f}, {x, r, out}, r, r * 0.86f, kRubber, 18);
    tube({x, r, out - side * width * 0.2f}, {x, r, out + side * 0.002f}, r * 0.58f, r * 0.5f, heavy ? kTanDark : kSteelDark, 14);
    tube({x, r, out}, {x, r, out + side * 0.012f}, r * 0.2f, r * 0.16f, kTanDark, 8);
    for (int i = 0; i < 6; ++i) {
        const float a = PI / 3 * static_cast<float>(i);
        box({x + std::cos(a) * r * 0.36f, r + std::sin(a) * r * 0.36f - r * 0.05f, out + side * 0.002f}, {r * 0.1f, r * 0.1f, 0.008f}, kBlack, 0);
    }
    still();
}

// Endless track: straight below, round at both ends, slightly raised in front.
void Builder::track(float half, float r, float z, float width) {
    std::vector<Vector2> p;
    const int arc = 7;
    for (int i = 0; i <= arc; ++i) { const float a = -PI / 2 + PI * static_cast<float>(i) / arc; p.push_back({half - r + std::cos(a) * r, r + std::sin(a) * r}); }
    for (int i = 0; i <= arc; ++i) { const float a = PI / 2 + PI * static_cast<float>(i) / arc; p.push_back({-half + r + std::cos(a) * r, r + std::sin(a) * r}); }
    const Paint c{120, 116, 110, Track};
    const float t = 0.022f, w = width / 2, k = 1 / kTile[Track];
    float along = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        const Vector2 a = p[i], b = p[(i + 1) % p.size()];
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        const auto inner = [&](Vector2 q) { const float cx = std::clamp(q.x, -half + r, half - r); const float s = (r - t) / r; return Vector2{cx + (q.x - cx) * s, r + (q.y - r) * s}; };
        const Vector2 ia = inner(a), ib = inner(b);
        const Vector2 uv[4] = {{along * k, 0}, {(along + len) * k, 0}, {(along + len) * k, 1}, {along * k, 1}};
        const Vector3 o{(ia.x + ib.x) / 2, (ia.y + ib.y) / 2, z};
        motion(0, 0, k, -1);
        face({{a.x, a.y, z - w}, {b.x, b.y, z - w}, {b.x, b.y, z + w}, {a.x, a.y, z + w}}, o, c, uv);
        still();
        for (float s : {-1.0f, 1.0f}) face({{a.x, a.y, z + s * w}, {b.x, b.y, z + s * w}, {ib.x, ib.y, z + s * w}, {ia.x, ia.y, z + s * w}}, o, {92, 90, 86, Steel});
        along += len;
    }
}

void Builder::cooler(Vector3 o, float s) {
    enter(o);
    box({0, 0, 0}, {0.2f * s, 0.12f * s, 0.14f * s}, {204, 204, 196, Louver}, 0.008f);
    tube({0, 0.12f * s, 0}, {0, 0.135f * s, 0}, 0.052f * s, 0.052f * s, kSteelDark, 12);
    leave();
}

void Builder::lamp(Vector3 o, float h) {
    enter(o);
    tube({0, 0, 0}, {0, h, 0}, 0.012f, 0.008f, kSteel, 6);
    for (float s : {-1.0f, 1.0f}) { beam({0, h, 0}, {0, h + 0.02f, s * 0.08f}, 0.008f, kSteel); box({0, h + 0.005f, s * 0.09f}, {0.045f, 0.016f, 0.055f}, kLamp, 0.003f); }
    leave();
}

void Builder::sandbags(Vector3 a, Vector3 b, int layers) {
    const float len = Vector3Distance(a, b), yaw = std::atan2(b.z - a.z, b.x - a.x);
    const int n = std::max(1, static_cast<int>(len / 0.115f));
    enter(a, yaw);
    for (int j = 0; j < layers; ++j)
        for (int i = 0; i < n - (j % 2); ++i) {
            const float x = (static_cast<float>(i) + 0.5f + 0.5f * static_cast<float>(j % 2)) * len / static_cast<float>(n);
            box({x, 0.044f * static_cast<float>(j), 0}, {0.118f, 0.05f, 0.075f}, dye(kCanvas, 186 - 9 * ((i * 7 + j * 3) % 4), 168 - 9 * ((i * 7 + j * 3) % 4), 126), 0.018f);
        }
    leave();
}

void Builder::container(Vector3 o, float yaw, Paint c) {
    enter(o, yaw);
    c.m = Corrugated;
    const Paint edge{static_cast<unsigned char>(c.r * 3 / 4), static_cast<unsigned char>(c.g * 3 / 4), static_cast<unsigned char>(c.b * 3 / 4), Painted, c.mask};
    box({0, 0.008f, 0}, {0.6f, 0.2f, 0.215f}, c, 0);
    for (float x : {-0.3f, 0.3f}) for (float z : {-0.108f, 0.108f}) box({x, 0, z}, {0.022f, 0.216f, 0.022f}, edge, 0.003f);
    for (float y : {0.0f, 0.2f}) for (float z : {-0.108f, 0.108f}) box({0, y, z}, {0.6f, 0.018f, 0.018f}, edge, 0.003f);
    for (float z : {-0.07f, -0.03f, 0.03f, 0.07f}) beam({0.306f, 0.02f, z}, {0.306f, 0.2f, z}, 0.006f, kSteel);
    leave();
}

void Builder::barrel(Vector3 o, Paint c) {
    tube(o, add(o, {0, 0.11f, 0}), 0.037f, 0.037f, c, 12);
    for (float y : {0.037f, 0.073f}) tube(add(o, {0, y - 0.003f, 0}), add(o, {0, y + 0.003f, 0}), 0.039f, 0.039f, c, 12, false);
}

void Builder::fence(std::initializer_list<Vector3> path, float h) {
    const std::vector<Vector3> p(path);
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        const int n = std::max(1, static_cast<int>(Vector3Distance(p[i], p[i + 1]) / 0.3f));
        for (int j = 0; j <= n; ++j) {
            const Vector3 q = Vector3Lerp(p[i], p[i + 1], static_cast<float>(j) / static_cast<float>(n));
            beam(q, add(q, {0, h, 0}), 0.011f, kSteel);
        }
        for (float k : {0.3f, 0.65f, 0.98f}) beam(add(p[i], {0, h * k, 0}), add(p[i + 1], {0, h * k, 0}), 0.005f, kSteelDark);
    }
}

void Builder::storageTank(Vector3 o, float r, float h, Paint c, Paint band) {
    enter(o);
    tube({0, 0, 0}, {0, 0.03f, 0}, r * 1.1f, r * 1.1f, kConcreteDark, 24);
    tube({0, 0.02f, 0}, {0, h, 0}, r, r, c, 28, false);
    tube({0, h, 0}, {0, h + r * 0.16f, 0}, r, r * 0.06f, c, 28);
    tube({0, h * 0.72f, 0}, {0, h * 0.86f, 0}, r * 1.006f, r * 1.006f, band, 28, false);
    for (float k : {0.25f, 0.5f, 0.995f}) tube({0, h * k - 0.006f, 0}, {0, h * k + 0.006f, 0}, r * 1.015f, r * 1.015f, kSteel, 28, false);
    // The stair winds a third of the way round.
    const int n = 14;
    Vector3 last{};
    for (int i = 0; i <= n; ++i) {
        const float k = static_cast<float>(i) / n, a = 0.6f + 2.1f * k;
        const Vector3 q{std::cos(a) * (r + 0.025f), 0.02f + (h - 0.02f) * k, std::sin(a) * (r + 0.025f)};
        enter(q, a);
        box({0, 0, 0}, {0.05f, 0.008f, 0.05f}, kSteelDark, 0);
        leave();
        const Vector3 rail{std::cos(a) * (r + 0.048f), q.y + 0.055f, std::sin(a) * (r + 0.048f)};
        if (i) beam(last, rail, 0.006f, kYellow);
        last = rail;
    }
    for (int i = 0; i < 20; ++i) {
        const float a = 2 * PI * static_cast<float>(i) / 20, b = 2 * PI * static_cast<float>(i + 1) / 20;
        const Vector3 p{std::cos(a) * r * 0.97f, h, std::sin(a) * r * 0.97f}, q{std::cos(b) * r * 0.97f, h, std::sin(b) * r * 0.97f};
        beam(p, add(p, {0, 0.05f, 0}), 0.005f, kYellow);
        beam(add(p, {0, 0.05f, 0}), add(q, {0, 0.05f, 0}), 0.005f, kYellow);
    }
    leave();
}

void Builder::dish(Vector3 o, float r, float yaw, float pitch) {
    enter(o, yaw);
    tube({0, 0, 0}, {0, r * 0.7f, 0}, r * 0.14f, r * 0.1f, kSteel, 10);
    const Vector3 c{0, r * 0.95f, 0}, d{std::cos(pitch), std::sin(pitch), 0}, u{-std::sin(pitch), std::cos(pitch), 0}, w{0, 0, 1};
    const auto at = [&](int i, int j) {
        const float a = 2 * PI * static_cast<float>(i) / 18, k = static_cast<float>(j) / 4;
        return add(add(c, mul(d, r * 0.42f * k * k - r * 0.1f)), add(mul(u, std::cos(a) * r * k), mul(w, std::sin(a) * r * k)));
    };
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 18; ++i) sheet(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1), kWhite);
    const Vector3 f = add(c, mul(d, r * 0.75f));
    for (int i : {0, 6, 12}) beam(at(i, 4), f, r * 0.03f, kSteel);
    ball(f, r * 0.09f, kSteelDark, 8);
    leave();
}

// ---------------------------------------------------------------- finishing

void Builder::bake(float edge, float voxel, float reach, bool ground) {
    // 1. Split long triangles at the middle of their longest side.
    std::vector<Vert> out;
    out.reserve(v.size() * 2);
    std::vector<Vert> work(v.rbegin(), v.rend());
    while (!work.empty()) {
        Vert t[3];
        for (Vert& x : t) { x = work.back(); work.pop_back(); }
        float best = edge;
        int k = -1;
        for (int i = 0; i < 3; ++i) if (const float l = Vector3Distance(t[i].p, t[(i + 1) % 3].p); l > best) { best = l; k = i; }
        if (k < 0) { out.insert(out.end(), t, t + 3); continue; }
        const Vert a = t[k], b = t[(k + 1) % 3], d = t[(k + 2) % 3];
        Vert m = a;
        m.p = mid(a.p, b.p);
        m.n = Vector3Normalize(add(a.n, b.n));
        m.uv = {(a.uv.x + b.uv.x) / 2, (a.uv.y + b.uv.y) / 2};
        for (const Vert& x : {d, b, m, d, m, a}) work.push_back(x);  // popped in reverse: a m d, m b d
    }
    v.swap(out);

    // 2. Mark the space filled by the model.
    Vector3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
    for (const Vert& x : v) { lo = Vector3Min(lo, x.p); hi = Vector3Max(hi, x.p); }
    const int nx = static_cast<int>((hi.x - lo.x) / voxel) + 1, ny = static_cast<int>((hi.y - lo.y) / voxel) + 1, nz = static_cast<int>((hi.z - lo.z) / voxel) + 1;
    std::vector<bool> full(static_cast<size_t>(nx) * static_cast<size_t>(ny) * static_cast<size_t>(nz), false);
    const auto cell = [&](Vector3 p) -> long long {
        const int x = static_cast<int>(std::floor((p.x - lo.x) / voxel)), y = static_cast<int>(std::floor((p.y - lo.y) / voxel)), z = static_cast<int>(std::floor((p.z - lo.z) / voxel));
        return x < 0 || y < 0 || z < 0 || x >= nx || y >= ny || z >= nz ? -1 : (static_cast<long long>(y) * nz + z) * nx + x;
    };
    for (size_t i = 0; i < v.size(); i += 3) {
        const Vector3 a = v[i].p, b = v[i + 1].p, d = v[i + 2].p;
        const int n = static_cast<int>(std::max({Vector3Distance(a, b), Vector3Distance(b, d), Vector3Distance(d, a)}) / (voxel * 0.6f)) + 1;
        for (int j = 0; j <= n; ++j)
            for (int k = 0; j + k <= n; ++k) {
                const float s = static_cast<float>(j) / static_cast<float>(n), t = static_cast<float>(k) / static_cast<float>(n);
                const long long c = cell(sub(add(a, add(mul(sub(b, a), s), mul(sub(d, a), t))), mul(v[i].n, voxel * 0.3f)));
                if (c >= 0) full[static_cast<size_t>(c)] = true;
            }
    }

    // 3. Send rays out from every vertex; what they hit nearby takes light away.
    constexpr int kRays = 26;
    Vector3 rays[kRays];
    for (int i = 0; i < kRays; ++i) {
        const float y = 1 - (static_cast<float>(i) + 0.5f) / kRays * 2, r = std::sqrt(1 - y * y), a = 2.399963f * static_cast<float>(i);
        rays[i] = {std::cos(a) * r, y, std::sin(a) * r};
    }
    std::unordered_map<unsigned long long, float> known;
    for (Vert& x : v) {
        const auto q = [](float f, float s) { return static_cast<unsigned long long>(static_cast<long long>(std::lround(f * s)) & 0xFFF); };
        const unsigned long long key = q(x.p.x, 400) | q(x.p.y, 400) << 12 | q(x.p.z, 400) << 24 | q(x.n.x, 7) << 36 | (q(x.n.y, 7) & 0xF) << 48 | (q(x.n.z, 7) & 0xF) << 52;
        if (const auto it = known.find(key); it != known.end()) { x.ao = it->second; continue; }
        float open = 0, total = 0;
        for (const Vector3& d : rays) {
            const float w = Vector3DotProduct(d, x.n);
            if (w <= 0.08f) continue;
            total += w;
            float blocked = 0;
            for (float s = voxel * 1.9f; s < reach; s += voxel) {
                const Vector3 p = add(add(x.p, mul(x.n, voxel * 0.7f)), mul(d, s));
                const long long c = cell(p);
                if ((ground && p.y < 0) || (c >= 0 && full[static_cast<size_t>(c)])) { blocked = 1 - 0.75f * s / reach; break; }
            }
            open += w * (1 - blocked);
        }
        known[key] = x.ao = total > 0 ? open / total : 1;
    }
}

void onCard(Mesh& m) {
    static unsigned short some = 0;  // raylib only asks whether there are indices; none of these meshes is ever unloaded
    UploadMesh(&m, false);
    for (float** p : {&m.vertices, &m.normals, &m.texcoords, &m.texcoords2, &m.tangents}) { MemFree(*p); *p = nullptr; }
    MemFree(m.colors);
    m.colors = nullptr;
    if (!m.indices) return;
    MemFree(m.indices);
    m.indices = &some;
}

Mesh Builder::upload() const {
    std::vector<Vert> unique;
    std::vector<unsigned> index;
    std::unordered_map<std::string, unsigned> seen;
    bool moving = false;
    for (const Vert& x : v) {
        const float raw[15] = {x.p.x, x.p.y, x.p.z, x.n.x, x.n.y, x.n.z, x.uv.x, x.uv.y, x.ao, x.motion.x, x.motion.y, x.motion.z, x.motion.w,
                               static_cast<float>(x.c.r * 65536 + x.c.g * 256 + x.c.b), static_cast<float>(x.c.m * 256 + x.c.mask)};
        moving = moving || x.motion.z != 0;
        const auto [it, fresh] = seen.try_emplace(std::string(reinterpret_cast<const char*>(raw), sizeof raw), static_cast<unsigned>(unique.size()));
        if (fresh) unique.push_back(x);
        index.push_back(it->second);
    }
    const bool indexed = unique.size() < 65536;
    const std::vector<Vert>& src = indexed ? unique : v;
    Mesh m{};
    m.vertexCount = static_cast<int>(src.size());
    m.triangleCount = static_cast<int>(v.size() / 3);
    const auto room = [&](size_t bytes) { return MemAlloc(static_cast<unsigned>(src.size() * bytes)); };
    m.vertices = static_cast<float*>(room(12));
    m.normals = static_cast<float*>(room(12));
    m.texcoords = static_cast<float*>(room(8));
    m.texcoords2 = static_cast<float*>(room(8));
    m.colors = static_cast<unsigned char*>(room(4));
    if (moving) m.tangents = static_cast<float*>(room(16));
    for (size_t i = 0; i < src.size(); ++i) {
        const Vert& x = src[i];
        std::memcpy(m.vertices + i * 3, &x.p, 12);
        std::memcpy(m.normals + i * 3, &x.n, 12);
        std::memcpy(m.texcoords + i * 2, &x.uv, 8);
        m.texcoords2[i * 2] = x.c.m == MatCount ? -1.f : static_cast<float>(x.c.m);
        m.texcoords2[i * 2 + 1] = x.ao;
        const unsigned char c[4] = {x.c.r, x.c.g, x.c.b, x.c.mask};
        std::memcpy(m.colors + i * 4, c, 4);
        if (moving) std::memcpy(m.tangents + i * 4, &x.motion, 16);
    }
    if (indexed) {
        m.indices = static_cast<unsigned short*>(MemAlloc(static_cast<unsigned>(index.size() * 2)));
        for (size_t i = 0; i < index.size(); ++i) m.indices[i] = static_cast<unsigned short>(index[i]);
    }
    onCard(m);
    return m;
}
