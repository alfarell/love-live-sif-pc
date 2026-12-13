#include "engine/render/back_mesh.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <string>
#include <unordered_map>

namespace sif {
namespace {

constexpr float kPi = 3.14159265f;

// the faces (FUN_0003ACB0's static tables at 0xE04150 / 0xE041E0): 14 shared, then 2 or 8 more
constexpr int kShared[14][3] = {{7, 3, 0}, {8, 0, 1}, {9, 4, 3}, {7, 0, 8},  {7, 9, 3},  {6, 0, 3},  {6, 10, 0},
                                {6, 3, 11}, {0, 10, 1}, {3, 4, 11}, {10, 2, 1}, {11, 4, 5}, {1, 2, 8}, {4, 9, 5}};
constexpr int kSmall[2][3] = {{8, 2, 10}, {9, 11, 5}};
constexpr int kLarge[8][3] = {{6, 11, 10}, {10, 11, 14}, {10, 12, 2}, {11, 5, 13},
                              {10, 14, 12}, {11, 13, 14}, {8, 2, 12},  {9, 13, 5}};

Vec3 Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Scale(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }

// the game's space (Y up) from the model's (Z up, before bml_axisNode's turn), and back
Vec3 ToGame(Vec3 p) { return {p.x, p.z, -p.y}; }
Vec3 ToModel(Vec3 g) { return {g.x, -g.z, g.y}; }

// an eboot matrix: rows are the axes and the origin, p' = x r0 + y r1 + z r2 + r3
struct Rows {
    Vec3 r[4];
};
Rows Game(const Mat4& m) {
    Rows g;
    for (int c = 0; c < 4; ++c) g.r[c] = ToGame({m(0, c), m(1, c), m(2, c)});
    return g;
}
Vec3 Dir(const Rows& m, Vec3 v) { return Add(Add(Scale(m.r[0], v.x), Scale(m.r[1], v.y)), Scale(m.r[2], v.z)); }
Vec3 Point(const Rows& m, Vec3 v) { return Add(Dir(m, v), m.r[3]); }
Rows Mul(const Rows& a, const Rows& b) {  // a, then b
    return {{Dir(b, a.r[0]), Dir(b, a.r[1]), Dir(b, a.r[2]), Point(b, a.r[3])}};
}
Rows Inverse(const Rows& m) {
    const Vec3 bc = Cross(m.r[1], m.r[2]), ca = Cross(m.r[2], m.r[0]), ab = Cross(m.r[0], m.r[1]);
    const float det = Dot(m.r[0], bc), k = std::abs(det) > 1e-12f ? 1 / det : 0;
    Rows n{{{bc.x * k, ca.x * k, ab.x * k}, {bc.y * k, ca.y * k, ab.y * k}, {bc.z * k, ca.z * k, ab.z * k}, {}}};
    n.r[3] = Scale(Dir(n, m.r[3]), -1);
    return n;
}
Rows RotX(float a) {  // FUN_0049B890
    const float c = std::cos(a), s = std::sin(a);
    return {{{1, 0, 0}, {0, c, s}, {0, -s, c}, {}}};
}
Rows RotY(float a) {  // FUN_0049BA00
    const float c = std::cos(a), s = std::sin(a);
    return {{{c, 0, -s}, {0, 1, 0}, {s, 0, c}, {}}};
}
Rows RotZ(float a) {
    const float c = std::cos(a), s = std::sin(a);
    return {{{c, s, 0}, {-s, c, 0}, {0, 0, 1}, {}}};
}
float Wrap(float a) {  // into [-pi, pi]
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

// a shoulder model (FUN_00048810), in the game's space
struct Shoulder {
    Rows f40, f80, fc0;
    Vec3 fore;  // the forearm in the +0x00 frame (+0x118)
    Vec3 hand;  // the hand in the +0xC0 frame (+0x130)
};

// the roll fix (FUN_00048460): near +-90 degrees of b, a turns toward the side's roll (0 left, pi right)
void RollFix(float side, float b, float& a) {
    if (b >= -kPi / 4 && b <= kPi / 4) return;
    const float f = std::sin(b > 0 ? (kPi / 2 - b) * -2 : (b + kPi / 2) * -2);
    a = Wrap(a + (f + 1) * Wrap(side - a));
}

Shoulder MakeShoulder(int side, const Rows& spine1, Vec3 head, Vec3 neck, Vec3 arm, Vec3 fore, Vec3 hand) {
    const Rows wi = Inverse(spine1);
    const Vec3 h = Point(wi, head), n = Point(wi, neck), a = Point(wi, arm), f = Point(wi, fore);
    const auto frame = [&](Vec3 from) {  // X from `from` to the arm; Z = X x (toward Spine1's origin), Y = X x Z
        const Vec3 x = Normalize(a - from), z = Cross(x, Normalize(Scale(a, -1)));
        return Mul(Rows{{x, Cross(x, z), z, a}}, spine1);
    };
    Shoulder s;
    const Rows f00 = frame(n);
    s.f40 = frame(h);
    const Vec3 d = f - n;
    float ra = std::atan2(-d.y, d.z);
    const float rb = std::atan2(d.x, std::sqrt(d.y * d.y + d.z * d.z));
    RollFix(side ? kPi : 0, rb, ra);
    Rows c = Mul(RotY(rb), RotX(ra));
    c.r[3] = f;
    s.fc0 = Mul(c, spine1);
    s.hand = Point(Inverse(s.fc0), hand);
    s.fore = Point(Inverse(f00), fore);
    const float half = std::atan2(-s.fore.z, s.fore.x) * 0.5f;
    const float up = std::atan2(s.fore.y, std::sqrt(s.fore.x * s.fore.x + s.fore.z * s.fore.z));
    const Rows t = Mul(RotZ(up), RotY(half));
    s.f80 = {{Dir(f00, t.r[0]), Dir(f00, t.r[1]), Dir(f00, Scale(t.r[2], -1)), arm}};
    return s;
}

// a body frame of kind 4 (FUN_00049F50): the bone's Z axis gives a heading h (about Y) and a tilt r; its Y axis
// unturned by h gives a pitch p. +0x80 = the heading, +0xC0 = pitched (p > 0), +0x100 / +0x140 = tilted by r when r
// is above / below 0
struct Body {
    Rows f80, f100, f140;
    Vec3 pos;
    float heading = 0;
};
Body MakeBody(const Rows& bone) {
    const Vec3 v = bone.r[2], y = bone.r[1];
    Body b;
    b.heading = std::atan2(-v.z, v.x);
    const float tilt = std::asin(std::clamp(v.y, -1.0f, 1.0f)), c = std::cos(b.heading), s = std::sin(b.heading);
    const Vec3 yq{y.x * c - y.z * s, y.y, y.x * s + y.z * c};
    const float pitch = std::atan2(-yq.y, yq.z);
    b.f80 = RotY(b.heading);
    const Rows fc0 = pitch > 0 ? Mul(RotX(pitch), b.f80) : b.f80;
    b.f100 = tilt > 0 ? Mul(RotZ(tilt), fc0) : fc0;
    b.f140 = tilt < 0 ? Mul(RotZ(tilt), fc0) : fc0;
    b.pos = bone.r[3];
    return b;
}

}  // namespace

bool BackMesh::Build(const bmar::Model& model, const std::vector<float>& record, int slot) {
    if (record.size() < r_.size()) return false;
    std::unordered_map<std::string, int> by_name;
    for (uint32_t i = 0; i < model.nodes.size(); ++i) by_name.emplace(model.nodes[i].name, int(i));
    const auto node = [&](const char* name) {
        const auto it = by_name.find(name);
        return it == by_name.end() ? -1 : it->second;
    };
    std::copy_n(record.begin(), r_.size(), r_.begin());
    slot_ = slot;
    small_ = r_[19] <= 0 && r_[20] <= 0;
    // the shape's bones (PTR_s_Bip001_Spine_00e00070) and the shoulder models' (FUN_000560D0)
    spine_ = node("Bip001_Spine"), spine1_ = node("Bip001_Spine1"), head_ = node("Bip001_Head");
    hips_ = node("Bip001_Hips"), neck_ = node("Bip001_Neck");
    arm_[0] = node("Bip001_LeftArm"), fore_[0] = node("Bip001_LeftForeArm"), hand_[0] = node("Bip001_LeftHand");
    arm_[1] = node("Bip001_RightArm"), fore_[1] = node("Bip001_RightForeArm"), hand_[1] = node("Bip001_RightHand");
    for (const int n : {spine_, spine1_, head_, hips_, neck_, arm_[0], fore_[0], hand_[0], arm_[1], fore_[1], hand_[1]}) {
        if (n < 0) return false;
    }
    return true;
}

void BackMesh::Update(const std::vector<Mat4>& world) {
    const auto rows = [&](int n) { return Game(world[size_t(n)]); };
    const auto at = [&](int n) { return ToGame({world[size_t(n)](0, 3), world[size_t(n)](1, 3), world[size_t(n)](2, 3)}); };
    const Rows spine = rows(spine_), spine1 = rows(spine1_), head = rows(head_), hips = rows(hips_);
    Shoulder sh[2];
    for (int s = 0; s < 2; ++s) {
        if (upper_[s] <= 0) {
            const Vec3 d = at(fore_[s]) - at(arm_[s]);
            upper_[s] = std::sqrt(Dot(d, d));
        }
        sh[s] = MakeShoulder(s, spine1, at(head_), at(neck_), at(arm_[s]), at(fore_[s]), at(hand_[s]));
    }
    const Body head_body = MakeBody(head), spine1_body = MakeBody(spine1), hips_body = MakeBody(hips);
    const std::array<float, 23>& r = r_;
    const float r3 = r[3] * kPi / 180, r6 = r[6] * kPi / 180;
    std::vector<Vec3> g(small_ ? 12 : 15);
    float blend[2] = {0, 0};  // +0xEC / +0xF0: how far the arm is from the back (1: clear), set by `lower`

    // points 10 / 11 (FUN_0003B1B0): the lower-back corner of a side (x, y, z in Spine's frame) gives way to the
    // shoulder point (2 / 5) and the hand when the arm is down by the back
    const Rows spine_inv = Inverse(spine);
    const auto lower = [&](int s, Vec3& q) {
        float& w = blend[s];
        const float len = upper_[s] > 0 ? upper_[s] : 1;
        const float fz = sh[s].fore.z;
        if (s == 0 ? fz < 0 : fz > 0) q.z *= std::abs(fz) / len * 0.5f + 1;
        const Vec3 e = Point(spine_inv, g[s == 0 ? 2 : 5]);
        if (e.x < 0.3f) {
            const float z0 = q.z, y0 = q.y;
            float zz = e.z * 0.75f, yy = e.y;
            if (s == 0 ? zz < z0 : z0 < zz) {
                float t = 0.5f;
                w = 1;
                if (s == 0 ? zz > 0 : zz < 0) {
                    const float ratio = std::abs(zz) / std::abs(z0);
                    w = 1 - ratio, t = ratio * 0.5f + 0.5f;
                }
                zz = zz * t + (1 - t) * z0, yy = e.y * t + (1 - t) * y0;
            }
            if (e.y < y0 + 0.1f) {
                float u = 1;
                if (y0 < e.y) u = (e.y - y0) * -10 + 1;
                if (e.x > 0.2f) u = (0.3f - e.x) * 10 * u;
                q.z = zz * u + z0 * (1 - u), q.y = yy * u + (1 - u) * y0;
                w *= u;
            }
        }
        const Vec3 h = Point(spine_inv, Add(at(hand_[s]), Scale(spine.r[1], -r[13])));
        if (h.x >= 0.2f || q.y + 0.1f <= h.y) return;
        if (s == 0 ? q.z + 0.1f <= h.z : h.z <= q.z - 0.1f) return;
        float k = 0, yt = h.y;
        if (h.y > q.y) {
            k = (h.y - q.y) * 10, yt = q.y;
            if (h.x > 0.1f) {
                const float m = (0.2f - h.x) * 10;
                k = (1 - m) + m * k;
            }
        }
        if (s == 0 ? q.z < h.z : h.z < q.z) {
            const float v = std::max(std::abs(h.z - q.z) * 10, k), a = 1 - v;
            w = std::max(w, a);
            q.y = a * yt + v * q.y, q.x = h.x * a + v * q.x;
        } else if (k <= 0) {
            w = 1, q = {h.x, yt, h.z};
        } else {
            w = std::max(w, k);
            const float a = 1 - k;
            q = {h.x * a + k * q.x, a * yt + k * q.y, h.z * a + k * q.z};
        }
    };
    // point 2 / 5 (FUN_0003B700 cases 2 / 5): the shoulder blade, eased toward the hand while the arm is raised
    const auto blade = [&](int s) {
        float x = r[14], y = r[15], z = r[13];
        const float w = blend[s], len = upper_[s] > 0 ? upper_[s] : 1, fz = sh[s].fore.z;
        if (s == 0 ? fz > 0 : fz < 0) z *= 1 - std::abs(fz) / len;
        if (w < 1 && sh[s].hand.z > 0) {
            const float k = (sh[s].hand.z + len) / len;
            x = x * w + (1 - w) * (x + sh[s].hand.z), y = y * w + y * (1 - w) * k, z = w * z + (1 - w) * z * k;
        }
        return Point(sh[s].fc0, {y, s == 0 ? -z : z, x});
    };
    // points 8 / 9 (FUN_0003A430): beside the head on the Head body frame, out and up while the forearm is raised;
    // the frame turns by the head's heading against Spine1's when it turns toward that side
    const float turn = Wrap(head_body.heading - spine1_body.heading);
    const auto side = [&](int s) {
        float a = r[1], b = r[2], ang = r3;
        if (sh[s].fore.y > 0) {
            const float t = std::min(1.0f, sh[s].fore.y * 5);
            a = 0.8f * t + (1 - t) * a, b = 1.2f * t + (1 - t) * b, ang = kPi / 3 * t + (1 - t) * ang;
        }
        const float x = a * std::cos(ang);
        const Vec3 local{s == 0 ? x : -x, b, a * std::sin(ang) - r[0]};
        Rows f = s == 0 ? head_body.f100 : head_body.f140;
        if (s == 0 ? turn > 0 : turn < 0) f = Mul(f, RotY(-turn));
        f.r[3] = head_body.pos;
        return Point(f, local);
    };

    // the points in FUN_0003B700's order (each case may use the ones before it)
    g[2] = Point(sh[0].fc0, {r[15], -r[13], r[14]});
    g[5] = Point(sh[1].fc0, {r[15], r[13], r[14]});
    Vec3 l{r[18], -r[16], r[17]}, rt{r[18], -r[16], -r[17]};
    lower(0, l);
    lower(1, rt);
    if (l.z < rt.z) std::swap(l, rt);
    g[10] = Point(spine, l), g[11] = Point(spine, rt);
    g[0] = Point(sh[0].f40, {r[8], r[9], r[7]});
    g[1] = Point(sh[0].f80, {r[11], r[12], -r[10]});
    g[2] = blade(0);
    g[3] = Point(sh[1].f40, {r[8], r[9], -r[7]});
    g[4] = Point(sh[1].f80, {r[11], r[12], r[10]});
    g[5] = blade(1);
    // point 6: the middle of the shoulders and the lower corners, kept at least r0 behind Spine1
    const Vec3 mid = Scale(Add(Scale(Add(g[0], g[3]), 0.5f), Add(g[10], g[11])), 1.0f / 3);
    Vec3 m = Point(Inverse(spine1), mid);
    g[6] = m.y >= -r[0] ? Point(spine1, {m.x, -r[0], m.z}) : mid;
    g[7] = Point(head, {r[22], -r[21], 0});
    g[8] = side(0), g[9] = side(1);
    if (!small_) {  // points 12 / 13 on the Hips body heading, 14 on Hips
        const float c = std::cos(r6), s = std::sin(r6);
        Rows f = hips_body.f80;
        f.r[3] = hips_body.pos;
        g[12] = Point(f, {r[4] * c + r[17], r[5], r[4] * s - r[16]});
        g[13] = Point(f, {-r[17] - r[4] * c, r[5], r[4] * s - r[16]});
        g[14] = Point(hips, {r[20], -r[19], 0});
    }
    points_.resize(g.size());
    for (size_t i = 0; i < g.size(); ++i) points_[i] = ToModel(g[i]);
}

void BackMesh::Collide(Vec3& p, float radius, Vec3 parent, float reach) const {
    // the face p lies over with the least distance to its plane (FUN_000389B0); behind it, p goes onto the plane
    // (FUN_000380C0), but only by at most min(radius, 5 cm) and to within `reach` of the parent. With a radius, p is
    // first tested against the sheet's box and each face's, grown by it (FUN_00039560). Faces need an edge A-B and
    // C's distance from it of at least 1 cm (FUN_000379D0).
    // shortcut: every face is tested instead of the walk from the last hit; the snap onto a crease's edge and the
    // neighbour checks are skipped
    if (points_.empty()) return;
    const auto outside = [&](std::initializer_list<Vec3> pts) {
        Vec3 lo = *pts.begin(), hi = lo;
        for (const Vec3 v : pts) {
            lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
            hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
        }
        return radius > 0 && (p.x < lo.x - radius || p.y < lo.y - radius || p.z < lo.z - radius ||
                              p.x > hi.x + radius || p.y > hi.y + radius || p.z > hi.z + radius);
    };
    {
        Vec3 lo = points_[0], hi = lo;
        for (const Vec3 v : points_) {
            lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
            hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
        }
        if (outside({lo, hi})) return;
    }
    bool found = false;
    float best = 0;
    Vec3 normal;
    const auto face = [&](const int (&t)[3]) {
        const Vec3 a = points_[size_t(t[0])], b = points_[size_t(t[1])], c = points_[size_t(t[2])];
        if (outside({a, b, c})) return;
        const Vec3 ab = b - a;
        const float len = std::sqrt(Dot(ab, ab));
        if (len < 0.01f) return;
        const Vec3 m = Cross(ab, c - b);  // the winding's side; the face's normal is the other (C - B) x (B - A)
        const float area = std::sqrt(Dot(m, m));
        if (area / len < 0.01f) return;
        const Vec3 nn = Scale(m, -1 / area);
        const float d = Dot(p - a, nn);
        if (found && std::abs(d) >= std::abs(best)) return;
        const Vec3 q = p - Scale(nn, d);  // inside all three edges
        if (Dot(Cross(b - a, q - a), m) < 0 || Dot(Cross(c - b, q - b), m) < 0 || Dot(Cross(a - c, q - c), m) < 0) return;
        found = true, best = d, normal = nn;
    };
    for (const auto& t : kShared) face(t);
    if (small_) {
        for (const auto& t : kSmall) face(t);
    } else {
        for (const auto& t : kLarge) face(t);
    }
    if (!found || best >= 0) return;
    const Vec3 q = p - Scale(normal, best), from_parent = q - parent;
    if (Dot(from_parent, from_parent) <= reach * reach && best * best <= std::min(radius * radius, 0.0025f)) p = q;
}

}
