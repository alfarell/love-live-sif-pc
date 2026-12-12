#include "engine/render/dynamics.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

namespace sif {
namespace {

// the reference bones a strand's P+1 picks (FUN_000544E0, in this order)
constexpr const char* kReference[] = {"Bip001_Head", "Bip001_kataL_02", "Bip001_armL_05", "Bip001_kataR_02",
                                      "Bip001_armR_05", "Bip001_Spine1", "Bip001_Spine", "Bip001_Hips",
                                      "Bip001_LeftUpLeg", "Bip001_LeftLeg", "Bip001_RightUpLeg", "Bip001_RightLeg",
                                      "Bip001_LeftFoot", "Bip001_RightFoot", "Bip001_Spine1"};
constexpr float kDegree = 3.14159265f / 180.0f;

Vec3 Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Scale(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
Vec3 Translation(const Mat4& m) { return {m(0, 3), m(1, 3), m(2, 3)}; }

Mat4 Rotation(const Mat4& m) {  // the 3x3 with unit columns, no translation
    Mat4 r;
    for (int c = 0; c < 3; ++c) {
        const Vec3 axis = Normalize({m(0, c), m(1, c), m(2, c)});
        r(0, c) = axis.x, r(1, c) = axis.y, r(2, c) = axis.z;
    }
    return r;
}
Mat4 Transpose(const Mat4& m) {
    Mat4 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) r(i, j) = m(j, i);
    }
    return r;
}
Mat4 Between(Vec3 u, Vec3 v) {  // the rotation turning unit u onto unit v
    const Vec3 k = Cross(u, v);
    const float s = Length(k), c = Dot(u, v);
    Mat4 r;
    if (s < 1e-7f) return r;
    const Vec3 a = Scale(k, 1 / s);
    const float t = 1 - c;
    r(0, 0) = c + a.x * a.x * t, r(0, 1) = a.x * a.y * t - a.z * s, r(0, 2) = a.x * a.z * t + a.y * s;
    r(1, 0) = a.y * a.x * t + a.z * s, r(1, 1) = c + a.y * a.y * t, r(1, 2) = a.y * a.z * t - a.x * s;
    r(2, 0) = a.z * a.x * t - a.y * s, r(2, 1) = a.z * a.y * t + a.x * s, r(2, 2) = c + a.z * a.z * t;
    return r;
}

}

void Dynamics::Build(const bmar::Model& model, const std::vector<dyns::Entry>& entries, const std::vector<Mat4>& world) {
    strands_.clear(), ref_nodes_.clear(), ref_build_.clear();
    warm_ = false;
    std::unordered_map<std::string, uint32_t> by_name;
    for (uint32_t i = 0; i < model.nodes.size(); ++i) by_name.emplace(model.nodes[i].name, i);
    for (const char* name : kReference) {
        const auto it = by_name.find(name);
        ref_nodes_.push_back(it == by_name.end() ? -1 : int(it->second));
        ref_build_.push_back(it == by_name.end() ? Mat4{} : Rotation(world[it->second]));
    }
    for (const dyns::Entry& e : entries) {
        for (const std::vector<dyns::Joint>& joints : e.strands) {
            Strand s;
            for (const dyns::Joint& j : joints) {
                const auto it = by_name.find(j.node);
                if (it == by_name.end() || it->second >= world.size()) break;
                Joint out;
                out.node = it->second, out.p = j.p;
                out.pos = out.prev = Translation(world[out.node]);
                out.rot = Rotation(world[out.node]);
                if (!s.joints.empty()) {
                    const Joint& parent = s.joints.back();
                    const Vec3 d = out.pos - parent.pos;
                    out.length = Length(d);
                    out.build_dir = Normalize(d);
                    out.rest = TransformDir(Transpose(parent.rot), d);
                    out.local = Transpose(parent.rot) * out.rot;
                }
                s.joints.push_back(out);
            }
            if (s.joints.size() >= 2 && s.joints.size() == joints.size()) strands_.push_back(std::move(s));
        }
    }
    for (Strand& s : strands_) {
        s.shared_root = std::count_if(strands_.begin(), strands_.end(),
                                      [&](const Strand& o) { return o.joints[0].node == s.joints[0].node; }) > 1;
    }
}

void Dynamics::Step(std::vector<Mat4>& world) {
    // shortcut: one step per Pose call (the menus run at the display rate); a first call settles 90 steps
    for (int pass = 0, passes = warm_ ? 1 : 90; pass < passes; ++pass) {
        for (Strand& s : strands_) {
            Joint& root = s.joints[0];
            root.pos = root.prev = Translation(world[root.node]);
            root.rot = Rotation(world[root.node]);
            for (size_t k = 1; k < s.joints.size(); ++k) {
                Joint& j = s.joints[k];
                const Joint& parent = s.joints[k - 1];
                const dyns::Params& p = j.p;
                Vec3 next = Add(j.pos, Scale(j.pos - j.prev, std::clamp(dyns::F(p, 4), 0.0f, 1.0f)));
                const float force = std::max(0.0f, dyns::Force(p));
                if (dyns::Frame(p) == 0) {
                    next.z -= force;  // world gravity (the game's -Y; this space is Z up)
                } else {
                    const int ref = dyns::ReferenceBone(p);
                    Mat4 turn;  // the reference bone's rotation since the build
                    if (ref >= 0 && size_t(ref) < ref_nodes_.size() && ref_nodes_[size_t(ref)] >= 0) {
                        turn = Rotation(world[size_t(ref_nodes_[size_t(ref)])]) * Transpose(ref_build_[size_t(ref)]);
                        if (dyns::Frame(p) >= 2) {  // frames 2-8 keep only the turn about the vertical
                            // shortcut: frames 3-8 add part of the bone's lean (202612121433-analysis.md); skipped
                            const Vec3 f = TransformDir(turn, {1, 0, 0});
                            const float yaw = std::atan2(f.y, f.x), c = std::cos(yaw), sn = std::sin(yaw);
                            turn = Mat4{};
                            turn(0, 0) = c, turn(0, 1) = -sn, turn(1, 0) = sn, turn(1, 1) = c;
                        }
                    }
                    next = Add(next, Scale(TransformDir(turn, j.build_dir), force));
                }
                // the angle box around the rest position under the parent (P+0x44/0x50 and P+0x48/0x54, degrees)
                // shortcut: the box along the bone (P+0x40/0x4C) and the eboot's tighter boxes near the root are skipped
                const Vec3 rest = Add(parent.pos, TransformDir(parent.rot, j.rest));
                Vec3 q = TransformDir(Transpose(parent.rot), next - rest);
                const float lo_y = dyns::F(p, 0x44), hi_y = dyns::F(p, 0x50), lo_z = dyns::F(p, 0x48), hi_z = dyns::F(p, 0x54);
                if (lo_y > -90) q.y = std::max(q.y, j.length * std::sin(lo_y * kDegree));
                if (hi_y < 90) q.y = std::min(q.y, j.length * std::sin(hi_y * kDegree));
                if (lo_z > -90) q.z = std::max(q.z, j.length * std::sin(lo_z * kDegree));
                if (hi_z < 90) q.z = std::min(q.z, j.length * std::sin(hi_z * kDegree));
                next = Add(rest, TransformDir(parent.rot, q));
                const Vec3 d = next - parent.pos;  // the length
                next = Length(d) > 1e-6f ? Add(parent.pos, Scale(Normalize(d), j.length)) : rest;
                j.prev = warm_ ? j.pos : next;  // no velocity while settling
                j.pos = next;
            }
            // each joint turns so its child sits where it was moved. A root shared by several strands (Umi d010's
            // btm_ribbonL) keeps its node's rotation; shortcut: how the eboot turns a strand root is not traced
            for (size_t k = 0; k < s.joints.size(); ++k) {
                Joint& j = s.joints[k];
                const Mat4 base = k == 0 ? Rotation(world[j.node]) : s.joints[k - 1].rot * j.local;
                j.rot = base;
                if (k + 1 < s.joints.size() && (k > 0 || !s.shared_root)) {
                    const Joint& child = s.joints[k + 1];
                    j.rot = Between(Normalize(TransformDir(base, child.rest)), Normalize(child.pos - j.pos)) * base;
                }
            }
            // written back at once: a later strand may hang off this one (btm_ribbonL off btm_ribbonL_bind's tip)
            for (const Joint& j : s.joints) {
                Mat4& m = world[j.node];
                for (int c = 0; c < 3; ++c) {
                    const float scale = Length({m(0, c), m(1, c), m(2, c)});
                    for (int r = 0; r < 3; ++r) m(r, c) = j.rot(r, c) * scale;
                }
                m(0, 3) = j.pos.x, m(1, 3) = j.pos.y, m(2, 3) = j.pos.z;
            }
        }
        warm_ = warm_ || pass + 1 == passes;
    }
}

}
