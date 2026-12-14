#include "engine/render/leg_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>
#include <string>
#include <unordered_map>

#include "engine/render/shape_math.h"

namespace sif {
namespace {

using namespace shape;

// the faces (FUN_00040E40's static tables at 0xE04450 ...): both sheets (points 0-4 and 5-9), or one sheet of
// points 0-4; the sign bit of the flags picks the mirrored ones
constexpr Face kBoth[6] = {{4, 2, 0}, {4, 1, 3}, {2, 4, 3}, {9, 5, 7}, {9, 8, 6}, {9, 6, 5}};
constexpr Face kBothMirrored[6] = {{4, 2, 0}, {4, 1, 3}, {2, 4, 3}, {9, 5, 7}, {9, 8, 6}, {7, 8, 9}};
constexpr Face kBack[3] = {{4, 0, 2}, {4, 3, 1}, {4, 1, 0}};
constexpr Face kBackMirrored[3] = {{4, 0, 2}, {4, 3, 1}, {2, 3, 4}};

Vec3 Norm(Vec3 v) { return Normalize(v); }

}  // namespace

bool LegMesh::Build(const bmar::Model& model, const std::vector<float>& record, int slot) {
    if (record.size() < 41) return false;
    std::unordered_map<std::string, int> by_name;
    for (uint32_t i = 0; i < model.nodes.size(); ++i) by_name.emplace(model.nodes[i].name, int(i));
    const char* names[6] = {"Bip001_Spine",   "Bip001_Hips",    "Bip001_LeftUpLeg",
                            "Bip001_RightUpLeg", "Bip001_LeftLeg", "Bip001_RightLeg"};
    for (int i = 0; i < 6; ++i) {
        const auto it = by_name.find(names[i]);
        if (it == by_name.end()) return false;
        bones_[i] = it->second;
    }
    slot_ = slot;
    std::memcpy(&flags_, record.data(), 4);
    // the halves (FUN_000411E0): left at +4, right at +0x54 with its side offsets negated
    for (int s = 0; s < 2; ++s) {
        const float* h = record.data() + 1 + 20 * s;
        const float m = s == 0 ? 1.0f : -1.0f;
        Half& half = half_[size_t(s)];
        half.hip = {h[0], h[1], h[2] * m};
        half.knee = {h[5], h[6], h[7] * m};
        half.hip_point = {h[10], h[11], h[12] * m};
        half.top = h[13];
        half.knee_point = {h[14], h[15], h[16] * m};
        half.bottom = h[17];  // shortcut: not scaled by the body's thigh model (FUN_00049A60, body +0xB14 / +0xB28)
        half.swing = h[18], half.twist = h[19];
        half.length = h[5] - h[0] - h[10] - h[14];  // + the thigh's length, at the first step
    }
    const bool front = !(flags_ & 4), back = !(flags_ & 8), mirrored = (flags_ & 0x80000000u) != 0;
    faces_.clear();
    if (front && back) {
        faces_.assign(std::begin(mirrored ? kBothMirrored : kBoth), std::end(mirrored ? kBothMirrored : kBoth));
        sheet4_[0] = 3, sheet4_[1] = 5, sheet8_[0] = 0, sheet8_[1] = 2;
    } else if (front) {
        faces_.assign(std::begin(mirrored ? kBothMirrored : kBoth), std::begin(mirrored ? kBothMirrored : kBoth) + 3);
        sheet8_[0] = 0, sheet8_[1] = 2;
    } else if (back) {
        faces_.assign(std::begin(mirrored ? kBackMirrored : kBack), std::end(mirrored ? kBackMirrored : kBack));
        sheet4_[0] = 0, sheet4_[1] = 2;
    }
    return true;
}

void LegMesh::Update(const std::vector<Mat4>& world) {
    const auto rows = [&](int n) { return Game(world[size_t(bones_[n])]); };
    const Rows hips = rows(1), hips_inv = Inverse(hips);
    side_ = {{hips_inv.r[0].z, hips_inv.r[1].z, hips_inv.r[2].z}, hips_inv.r[3].z};
    if (thigh_ <= 0) {
        const Vec3 d = rows(4).r[3] - rows(2).r[3];
        thigh_ = std::sqrt(Dot(d, d));
    }
    // the hip and the knee of each side (FUN_00042000): the hip on the thigh turned back by part of its swing
    Vec3 hip[2], knee[2];
    for (int s = 0; s < 2; ++s) {
        const Half& h = half_[size_t(s)];
        const Rows up = rows(2 + s);
        const Vec3 d = Dir(hips_inv, Scale(up.r[0], -1));
        const float a = std::clamp(std::atan2(d.y, d.x), -kPi / 2, kPi / 2) * h.swing;
        const float c = std::cos(a), sn = std::sin(a);
        Rows frame{{Add(Scale(up.r[0], c), Scale(up.r[1], sn)), Add(Scale(up.r[0], -sn), Scale(up.r[1], c)), up.r[2], up.r[3]}};
        if (h.twist != 0) {
            const float b = std::atan2(-d.z, 1.0f) * h.twist, c2 = std::cos(b), s2 = std::sin(b);
            const Vec3 r0 = frame.r[0], r2 = frame.r[2];
            frame.r[0] = Add(Scale(r0, c2), Scale(r2, -s2));
            frame.r[2] = Add(Scale(r0, s2), Scale(r2, c2));
        }
        hip[s] = Point(frame, h.hip);
        Rows at_knee = up;
        at_knee.r[3] = rows(4 + s).r[3];
        knee[s] = Point(at_knee, h.knee);
    }
    // the end frames (FUN_0003FDF0): X along the leg, Z across it from the other leg; the capsule from the hip point
    // to the knee point (block +0x80)
    Rows hip_frame[2], knee_frame[2];
    Vec3 hip_point[2], knee_point[2];
    for (int s = 0; s < 2; ++s) {
        const int o = 1 - s;
        const Vec3 x = Norm(knee[s] - hip[s]), z = Norm(Cross(hip[s] - hip[o], x));
        hip_frame[s] = {{x, Cross(x, z), z, hip[s]}};
        const Vec3 xk = Norm(hip[s] - knee[s]), zk = Norm(Cross(knee[s] - knee[o], xk));
        knee_frame[s] = {{xk, Cross(xk, zk), zk, knee[s]}};
        hip_point[s] = Point(hip_frame[s], half_[size_t(s)].hip_point);
        knee_point[s] = Point(knee_frame[s], half_[size_t(s)].knee_point);
    }
    for (int s = 0; s < 2; ++s) {
        const Half& h = half_[size_t(s)];
        Leg& leg = legs_[size_t(s)];
        leg.x = Norm(knee_point[s] - hip_point[s]);
        leg.z = Norm(Cross(hip_point[s] - hip_point[1 - s], leg.x));
        leg.y = Cross(leg.x, leg.z);
        leg.origin = hip_point[s];
        leg.top = h.top, leg.bottom = h.bottom, leg.length = thigh_ + h.length;
    }
    // the sheets (FUN_00042B40): the hips' and knees' surfaces before and behind the legs, and a point between them
    const bool front = !(flags_ & 4), back = !(flags_ & 8), mirrored = (flags_ & 0x80000000u) != 0;
    std::vector<Vec3> g;
    const auto middle = [&](size_t i) {  // FUN_00040430, or FUN_00040200 when mirrored
        const Vec3 a = Point(hips_inv, g[i - 2]), b = Point(hips_inv, g[i - 1]);
        if (!mirrored) {
            const Vec3 local{0.8f * std::min(a.x, b.x) + 0.2f * std::max(a.x, b.x), (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f};
            return Point(hips, local);
        }
        float w0 = 0.5f, w1 = 0.5f;
        const float diff = std::abs(b.x - a.x);
        const float far = diff >= 0.2f ? 1.0f : diff >= 0.1f ? (diff - 0.1f) * 5 + 0.5f : 0.5f;
        if (a.x <= b.x) w1 = far, w0 = 1 - far;
        else w0 = far, w1 = 1 - far;
        return Add(Scale(g[i - 4], w0), Scale(g[i - 3], w1));
    };
    const auto sheet = [&](float sign) {  // sign +1: points 0-4 (bit 8); -1: points 5-9 (bit 4)
        g.push_back(Point(hip_frame[0], {0, 0, sign * legs_[0].top}));
        g.push_back(Point(hip_frame[1], {0, 0, -sign * legs_[1].top}));
        g.push_back(Point(knee_frame[0], {0, 0, -sign * legs_[0].bottom}));
        g.push_back(Point(knee_frame[1], {0, 0, sign * legs_[1].bottom}));
        g.push_back(middle(g.size()));
    };
    // the planes before the sheets (FUN_00041930): per side, through the sheet's hip-side point
    const auto planes = [&](size_t base, bool first, Plane (&out)[2]) {
        for (int s = 0; s < 2; ++s) {
            const Vec3 p1 = g[base + (first ? (s == 0 ? 0 : 3) : (s == 0 ? 2 : 1))];
            const Vec3 p2 = g[base + (first ? (s == 0 ? 2 : 1) : (s == 0 ? 0 : 3))];
            const Vec3 n = Norm(Cross(p2 - p1, p1 - hip[s]));
            out[s] = {n, -Dot(n, p1)};
        }
    };
    if (front) {
        sheet(1);
        planes(0, true, planes8_);
    }
    if (back) {
        const size_t base = g.size();
        sheet(-1);
        planes(base, false, planes4_);
    }
    points_.resize(g.size());
    for (size_t i = 0; i < g.size(); ++i) points_[i] = ToModel(g[i]);
}

bool LegMesh::Inside(const Plane (&planes)[2], Vec3 g) const {
    // shortcut: the eboot skips a side's plane while that sheet's face is switched off (crossed legs, FUN_00041930);
    // faces are never switched off here
    return Dot(planes[0].n, g) + planes[0].d < 0 && Dot(planes[1].n, g) + planes[1].d < 0;
}

void LegMesh::Collide(Vec3& p, uint32_t parts, float radius, Vec3 parent, float reach) const {
    if (points_.empty()) return;
    Vec3 g = ToGame(p);
    const bool right_first = Dot(side_.n, g) + side_.d <= 0;
    // the legs (FUN_00040A00), the nearer first: out of the capsule across the leg, at the radius for the point's place
    // along it (cosine-rounded beyond the hip and the knee)
    for (const int s : {right_first ? 1 : 0, right_first ? 0 : 1}) {
        if (!(parts & (1u << s)) || (flags_ & (1u << s))) continue;
        const Leg& leg = legs_[size_t(s)];
        const Vec3 d = g - leg.origin;
        const float x = Dot(d, leg.x), y = Dot(d, leg.y), z = Dot(d, leg.z);
        if (x < -leg.top || x > leg.length + leg.bottom || leg.length <= 0) continue;
        float r;
        if (x < 0) {
            r = leg.top * std::cos(x / leg.top * -kPi / 2);
        } else if (x <= leg.length) {
            const float t = x / leg.length;
            r = leg.bottom * t + leg.top * (1 - t);
        } else {
            r = leg.bottom * std::cos((x - leg.length) / leg.bottom * kPi / 2);
        }
        const float yz = std::sqrt(y * y + z * z);
        if (yz >= r) continue;
        const float ny = yz > 1e-6f ? y / yz : 0, nz = yz > 1e-6f ? z / yz : 1;
        g = Add(leg.origin, Add(Scale(leg.x, x), Add(Scale(leg.y, ny * r), Scale(leg.z, nz * r))));
    }
    p = ToModel(g);
    // the sheets, for a point behind both of a sheet's planes; the face walk starts from the nearer leg's top radius
    const float limit = legs_[right_first ? 1 : 0].top;
    const std::span<const Face> faces(faces_);
    if ((parts & 4) && sheet4_[0] >= 0 && Inside(planes4_, g)) {
        FacePush(points_, faces.subspan(size_t(sheet4_[0]), size_t(sheet4_[1] - sheet4_[0] + 1)), p, radius, parent, reach, limit);
        g = ToGame(p);
    }
    if ((parts & 8) && sheet8_[0] >= 0 && Inside(planes8_, g)) {
        FacePush(points_, faces.subspan(size_t(sheet8_[0]), size_t(sheet8_[1] - sheet8_[0] + 1)), p, radius, parent, reach, limit);
    }
}

}
