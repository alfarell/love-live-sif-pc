#pragma once
// Shared math for the costume collision meshes (the back 0x301, the legs 0x500): the eboot's row matrices in the
// game's space (Y up), and the face push of the mesh base class (FUN_000389B0 / FUN_000380C0).

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <span>
#include <vector>

#include "engine/core/math.h"

namespace sif::shape {

constexpr float kPi = 3.14159265f;

inline Vec3 Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 Scale(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

// the game's space (Y up) from the model's (Z up, before bml_axisNode's turn), and back
inline Vec3 ToGame(Vec3 p) { return {p.x, p.z, -p.y}; }
inline Vec3 ToModel(Vec3 g) { return {g.x, -g.z, g.y}; }

// an eboot matrix: rows are the axes and the origin, p' = x r0 + y r1 + z r2 + r3
struct Rows {
    Vec3 r[4];
};
inline Rows Game(const Mat4& m) {
    Rows g;
    for (int c = 0; c < 4; ++c) g.r[c] = ToGame({m(0, c), m(1, c), m(2, c)});
    return g;
}
inline Vec3 Dir(const Rows& m, Vec3 v) { return Add(Add(Scale(m.r[0], v.x), Scale(m.r[1], v.y)), Scale(m.r[2], v.z)); }
inline Vec3 Point(const Rows& m, Vec3 v) { return Add(Dir(m, v), m.r[3]); }
inline Rows Mul(const Rows& a, const Rows& b) {  // a, then b
    return {{Dir(b, a.r[0]), Dir(b, a.r[1]), Dir(b, a.r[2]), Point(b, a.r[3])}};
}
inline Rows Inverse(const Rows& m) {
    const Vec3 bc = Cross(m.r[1], m.r[2]), ca = Cross(m.r[2], m.r[0]), ab = Cross(m.r[0], m.r[1]);
    const float det = Dot(m.r[0], bc), k = std::abs(det) > 1e-12f ? 1 / det : 0;
    Rows n{{{bc.x * k, ca.x * k, ab.x * k}, {bc.y * k, ca.y * k, ab.y * k}, {bc.z * k, ca.z * k, ab.z * k}, {}}};
    n.r[3] = Scale(Dir(n, m.r[3]), -1);
    return n;
}
inline Rows RotX(float a) {  // FUN_0049B890
    const float c = std::cos(a), s = std::sin(a);
    return {{{1, 0, 0}, {0, c, s}, {0, -s, c}, {}}};
}
inline Rows RotY(float a) {  // FUN_0049BA00
    const float c = std::cos(a), s = std::sin(a);
    return {{{c, 0, -s}, {0, 1, 0}, {s, 0, c}, {}}};
}
inline Rows RotZ(float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {{{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {}}};
}
inline Vec3 Translation(const Mat4& m) { return {m(0, 3), m(1, 3), m(2, 3)}; }
inline Mat4 Rotation(const Mat4& m) {  // the 3x3 with unit columns, no translation
    Mat4 r;
    for (int c = 0; c < 3; ++c) {
        const Vec3 axis = Normalize({m(0, c), m(1, c), m(2, c)});
        r(0, c) = axis.x, r(1, c) = axis.y, r(2, c) = axis.z;
    }
    return r;
}
inline Mat4 Transpose(const Mat4& m) {
    Mat4 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r(i, j) = m(j, i);
    }
    return r;
}
// an arm shape's turn (FUN_00048050): X points from `from` to `to`; Y and Z come from Bip001_Spine1's axes (its Z,
// Y, -X) turned by two angles of the direction in Spine1's frame
// shortcut: FUN_00048460's roll fix when the arm points along the spine is skipped
inline Mat4 ArmFrame(const Mat4& spine, Vec3 from, Vec3 to) {
    const Vec3 d = TransformDir(Transpose(spine), to - from);
    const float a2 = std::atan2(d.y, d.z), a1 = std::atan2(d.x, std::sqrt(d.y * d.y + d.z * d.z));
    const float c2 = std::cos(a2), s2 = std::sin(a2), c1 = std::cos(a1), s1 = std::sin(a1);
    const Vec3 sx{spine(0, 0), spine(1, 0), spine(2, 0)}, sy{spine(0, 1), spine(1, 1), spine(2, 1)},
        sz{spine(0, 2), spine(1, 2), spine(2, 2)};
    const Vec3 x1 = Add(Scale(sz, c2), Scale(sy, s2)), y1 = Add(Scale(sz, -s2), Scale(sy, c2)), z1 = Scale(sx, -1);
    const Vec3 x2 = Add(Scale(x1, c1), Scale(z1, -s1)), z2 = Add(Scale(x1, s1), Scale(z1, c1));
    Mat4 r;
    r(0, 0) = x2.x, r(1, 0) = x2.y, r(2, 0) = x2.z;
    r(0, 1) = y1.x, r(1, 1) = y1.y, r(2, 1) = y1.z;
    r(0, 2) = z2.x, r(1, 2) = z2.y, r(2, 2) = z2.z;
    return r;
}
inline float Wrap(float a) {  // into [-pi, pi]
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

using Face = std::array<int, 3>;

// a mesh's box grown by the joint's radius (FUN_00039560); with no radius every point is in
inline bool InBox(const std::vector<Vec3>& points, Vec3 p, float radius) {
    if (radius <= 0 || points.empty()) return true;
    Vec3 lo = points[0], hi = lo;
    for (const Vec3 v : points) {
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
    }
    return p.x >= lo.x - radius && p.y >= lo.y - radius && p.z >= lo.z - radius && p.x <= hi.x + radius &&
           p.y <= hi.y + radius && p.z <= hi.z + radius;
}

// The face push of the mesh base (model space): of the faces p lies over, the one nearest its plane (and nearer than
// `limit`); behind it, p goes onto the plane (FUN_000380C0), but only by at most min(radius, 5 cm) and to within
// `reach` of the parent. With a radius, each face is first tested against its box grown by it. A face needs an edge
// A-B and C's distance from it of at least 1 cm (FUN_000379D0), and its normal is (C - B) x (B - A).
// shortcut: every face is tested instead of the walk from the last hit (FUN_000389B0); the snap onto a crease's edge
// and the neighbour checks are skipped
inline void FacePush(const std::vector<Vec3>& points, std::span<const Face> faces, Vec3& p, float radius, Vec3 parent,
                     float reach, float limit = std::numeric_limits<float>::max()) {
    bool found = false;
    float best = 0;
    Vec3 normal;
    for (const Face& t : faces) {
        const Vec3 a = points[size_t(t[0])], b = points[size_t(t[1])], c = points[size_t(t[2])];
        if (radius > 0) {
            const Vec3 lo{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})};
            const Vec3 hi{std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})};
            if (p.x < lo.x - radius || p.y < lo.y - radius || p.z < lo.z - radius || p.x > hi.x + radius ||
                p.y > hi.y + radius || p.z > hi.z + radius) {
                continue;
            }
        }
        const Vec3 ab = b - a;
        const float len = std::sqrt(Dot(ab, ab));
        if (len < 0.01f) continue;
        const Vec3 m = Cross(ab, c - b);  // the winding's side
        const float area = std::sqrt(Dot(m, m));
        if (area / len < 0.01f) continue;
        const Vec3 nn = Scale(m, -1 / area);
        const float d = Dot(p - a, nn);
        if (std::abs(d) >= (found ? std::abs(best) : limit)) continue;
        const Vec3 q = p - Scale(nn, d);  // inside all three edges
        if (Dot(Cross(b - a, q - a), m) < 0 || Dot(Cross(c - b, q - b), m) < 0 || Dot(Cross(a - c, q - c), m) < 0) {
            continue;
        }
        found = true, best = d, normal = nn;
    }
    if (!found || best >= 0) return;
    const Vec3 q = p - Scale(normal, best), from_parent = q - parent;
    if (Dot(from_parent, from_parent) <= reach * reach && best * best <= std::min(radius * radius, 0.0025f)) p = q;
}

}
