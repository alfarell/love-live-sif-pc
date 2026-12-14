#include "engine/render/dynamics.h"

#include "engine/render/shape_math.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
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
using shape::Translation;

using shape::ArmFrame;
using shape::Rotation;
using shape::Transpose;

constexpr float kPi = 3.14159265f;
Mat4 RotZ(float a) {  // about Z: X turns towards Y
    Mat4 r;
    r(0, 0) = std::cos(a), r(1, 0) = std::sin(a), r(0, 1) = -std::sin(a), r(1, 1) = std::cos(a);
    return r;
}
Mat4 RotY(float a) {  // about Y: Z turns towards X
    Mat4 r;
    r(0, 0) = std::cos(a), r(2, 0) = -std::sin(a), r(0, 2) = std::sin(a), r(2, 2) = std::cos(a);
    return r;
}
Mat4 Inverse(const Mat4& m) {  // of the 3x3 part (the waist's blended frames are not orthonormal)
    const Vec3 a{m(0, 0), m(1, 0), m(2, 0)}, b{m(0, 1), m(1, 1), m(2, 1)}, c{m(0, 2), m(1, 2), m(2, 2)};
    const Vec3 bc = Cross(b, c), ca = Cross(c, a), ab = Cross(a, b);
    const float det = Dot(a, bc), k = std::abs(det) > 1e-12f ? 1 / det : 0;
    Mat4 r;
    r(0, 0) = bc.x * k, r(0, 1) = bc.y * k, r(0, 2) = bc.z * k;
    r(1, 0) = ca.x * k, r(1, 1) = ca.y * k, r(1, 2) = ca.z * k;
    r(2, 0) = ab.x * k, r(2, 1) = ab.y * k, r(2, 2) = ab.z * k;
    return r;
}
Mat4 Blend(const Mat4& a, const Mat4& b, float t) {  // every element, as the eboot does
    Mat4 r;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) r(i, j) = a(i, j) * (1 - t) + b(i, j) * t;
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
    surfaces_.clear(), shapes_.clear();
    Shape ground;  // default_ground (FUN_00054000, record 0xE00330: slot 31, height 0.05)
    ground.kind = Shape::kGround, ground.slot = 31, ground.r = 0.05f;
    shapes_.push_back(ground);
    for (const dyns::Entry& e : entries) {
        if (e.type == 7 && e.slot >= 0 && e.slot < 64) {
            Surface surface;
            surface.slot = e.slot;
            // shortcut: the two offsets (+0x3C, +0x48) are not used; FUN_000380C0's push is not read
            for (const std::vector<std::string>& row : e.grid) {
                std::vector<int> ids;
                for (const std::string& name : row) ids.push_back(by_name.contains(name) ? int(by_name[name]) : -1);
                surface.nodes.push_back(std::move(ids));
            }
            surfaces_.push_back(std::move(surface));
        }
        const size_t first = strands_.size();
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
                    // +0x24C / +0x254 (FUN_0004C080): P+0x38 and P+0x3C x the length, copied to the band at bind
                    // shortcut: the defaults when P+0x38 / P+0x3C are negative are not read (0 and the length here)
                    out.min_len = out.length * std::max(0.0f, dyns::F(out.p, 0x38));
                    out.max_len = dyns::F(out.p, 0x3C) >= 0 ? out.length * dyns::F(out.p, 0x3C) : out.length;
                    out.build_dir = Normalize(d);
                    out.rest = TransformDir(Transpose(parent.rot), d);
                    out.local = Transpose(parent.rot) * out.rot;
                    out.in_dir = TransformDir(Transpose(out.rot), out.build_dir);
                }
                out.frame = out.rot;
                s.joints.push_back(out);
            }
            if (s.joints.size() >= 2 && s.joints.size() == joints.size()) strands_.push_back(std::move(s));
        }
        // 0x101: each strand is linked to the one before it (the builder's ring, FUN_00058870 / FUN_00052200)
        // shortcut: strands that failed to bind leave a gap in the ring
        if (e.type == 0x101 || e.type == 9) {
            for (size_t i = first + 1; i < strands_.size(); ++i) {
                Strand &a = strands_[i - 1], &b = strands_[i];
                b.left = int(i - 1), a.right = int(i);
                const size_t n = std::min(a.joints.size(), b.joints.size());
                for (size_t k = 0; k < n; ++k) {
                    const float d = Length(b.joints[k].pos - a.joints[k].pos);
                    b.rest_left.push_back(d), a.rest_right.push_back(d);
                }
            }
        }
    }
    for (Surface& sf : surfaces_) {  // which side its joints start on
        float sum = 0;
        for (const Strand& s : strands_) {
            for (const Joint& j : s.joints) {
                const uint8_t on = j.p[0xC0 + size_t(sf.slot)];
                float d;
                Vec3 n;
                if (on && on < 0x80 && Nearest(sf, j.pos, world, d, n)) sum += d >= 0 ? 1.0f : -1.0f;
            }
        }
        sf.side = sum < 0 ? -1.0f : 1.0f;
    }
    for (Strand& s : strands_) {
        s.hangs = std::any_of(strands_.begin(), strands_.end(), [&](const Strand& o) {
            return std::any_of(o.joints.begin() + 1, o.joints.end(), [&](const Joint& j) { return j.node == s.joints[0].node; });
        });
        s.shared_root = std::count_if(strands_.begin(), strands_.end(),
                                      [&](const Strand& o) { return o.joints[0].node == s.joints[0].node; }) > 1;
    }
}

void Dynamics::Write(const Strand& s, std::vector<Mat4>& world) {
    for (const Joint& j : s.joints) {
        Mat4& m = world[j.node];
        for (int c = 0; c < 3; ++c) {
            const float scale = Length({m(0, c), m(1, c), m(2, c)});
            for (int r = 0; r < 3; ++r) m(r, c) = j.rot(r, c) * scale;
        }
        m(0, 3) = j.pos.x, m(1, 3) = j.pos.y, m(2, 3) = j.pos.z;
    }
}

void Dynamics::Show(const Strand& s, float alpha, const std::vector<Mat4>& pose, std::vector<Mat4>& world) {
    // the strand's shape blended between its last two steps in its root's frame, put on the root's current frame (the
    // body moves at the display's rate, the shape at 60 Hz), then its lengths kept from the root down (M33 T7h: turning
    // the last step's shape rigidly with the root made skirts and long hair shake at idle on a 144 Hz display). The
    // root's frame is its animated node, or the drawn joint of the strand it hangs off; the node itself already holds
    // the root's rotation aimed at its child
    const Mat4& m = (s.hangs ? world : pose)[s.joints[0].node];
    const Mat4 turn = Rotation(m);
    const Vec3 origin = Translation(m);
    std::vector<Vec3> pos(s.joints.size());
    pos[0] = origin;
    for (size_t k = 1; k < s.joints.size(); ++k) {
        const Joint& j = s.joints[k];
        const Vec3 at = Add(origin, TransformDir(turn, Add(j.rel_prev, Scale(j.rel - j.rel_prev, alpha))));
        const Vec3 d = at - pos[k - 1];
        pos[k] = Length(d) > 1e-6f ? Add(pos[k - 1], Scale(Normalize(d), j.length)) : at;
    }
    for (size_t k = 0; k < s.joints.size(); ++k) {
        const Joint& j = s.joints[k];
        Mat4 rot = turn * j.rot_rel;
        if (k + 1 < s.joints.size() && (k > 0 || !s.shared_root)) {  // still aimed at the child where it is drawn
            const Vec3 from = TransformDir(turn, s.joints[k + 1].rel - j.rel), to = pos[k + 1] - pos[k];
            if (Length(from) > 1e-6f && Length(to) > 1e-6f) rot = Between(Normalize(from), Normalize(to)) * rot;
        }
        Mat4& w = world[j.node];
        for (int c = 0; c < 3; ++c) {
            const float scale = Length({w(0, c), w(1, c), w(2, c)});
            for (int r = 0; r < 3; ++r) w(r, c) = rot(r, c) * scale;
        }
        w(0, 3) = pos[k].x, w(1, 3) = pos[k].y, w(2, 3) = pos[k].z;
    }
}

void Dynamics::Step(std::vector<Mat4>& world_out) {
    std::vector<Mat4>& world = world_out;
    // the eboot steps once per game frame (FUN_00056DC0: dt only gates the step); here a fixed 60 Hz, so the swing does
    // not speed up on a faster display (M33 T6). A first call settles 90 steps.
    // shortcut: the PS4 game's frame rate is taken as 60; up to 4 steps catch up after a slow frame
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    int passes = 90;
    if (warm_) {
        const double dt = std::clamp(now - last_, 0.0, 0.1);
        accumulated_ += dt;
        frame_ = frame_ * 0.95 + dt * 0.05;
        passes = std::min(int(accumulated_ * 60), 4);
        accumulated_ = std::max(0.0, accumulated_ - passes / 60.0);
    }
    last_ = now;
    // the game steps once per frame on that frame's pose. A pass here gets the pose blended from the last step's to
    // this one's at its own time, so a joint does not swing back while its root stands still for a second pass
    // (M33 T7f: two passes on one pose made the first joints of hair reverse on ~40% of steps)
    const std::vector<Mat4> pose = world;
    std::vector<Mat4> blended;
    if (passes == 0) {  // no step due (a display above 60 Hz): drawn between the last two steps
        for (const Strand& s : strands_) Show(s, DrawAt(), pose, world);
        return;
    }
    for (int pass = 0; pass < passes; ++pass) {
        const bool last = pass + 1 == passes || last_pose_.size() != pose.size();
        if (!last) {
            const float t = float(pass + 1) / float(passes);
            blended.resize(pose.size());
            for (size_t i = 0; i < pose.size(); ++i) {
                for (int e = 0; e < 16; ++e) blended[i].m[e] = last_pose_[i].m[e] + (pose[i].m[e] - last_pose_[i].m[e]) * t;
            }
        }
        // each pass starts from the animated pose: a strand writes its root's turned rotation into the nodes, and a
        // later pass that read it back as the root's frame would turn the strand a little further each time
        if (last && pass > 0) world_out = pose;
        std::vector<Mat4>& world = last ? world_out : blended;
        Frames(world);  // the shapes follow this pose (before the chains write their nodes back)
        for (Strand& s : strands_) {
            Joint& root = s.joints[0];
            root.pos = root.prev = Translation(world[root.node]);
            root.rot = root.frame = Rotation(world[root.node]);
            for (size_t k = 1; k < s.joints.size(); ++k) {
                Joint& j = s.joints[k];
                const Joint& parent = s.joints[k - 1];
                const dyns::Params& p = j.p;
                // the limit frame (FUN_0004DFC0): the joint's bind-local rotation on its parent's frame of this step,
                // with its origin at the joint's rest position
                const Mat4 frame = parent.frame * j.local;
                const Vec3 rest = Add(parent.pos, TransformDir(parent.frame, j.rest));
                const float stiff = dyns::F(p, 0xC);
                if (stiff >= 1) {  // P+0xC >= 1: rigid under the parent (FUN_0004D800), then the shapes and the length
                    Vec3 next = rest;
                    if (Shapes() > 0) Collide(next, p, world, parent.pos, j.length);
                    const Vec3 e = next - parent.pos;
                    j.prev = j.pos = Length(e) > 1e-6f ? Add(parent.pos, Scale(Normalize(e), j.length)) : rest;
                    j.frame = Between(Normalize(TransformDir(frame, j.in_dir)), Normalize(j.pos - parent.pos)) * frame;
                    continue;
                }
                // the step's start (FUN_0004FAA0). A joint a shape pushed last step rides on with it: its point is
                // placed by the shape's frame now (FUN_00057770, the shape's +0x28), and its velocity becomes that
                // carry, P+0x30 of it along the contact and P+0x34 across. Otherwise the velocity adds the last move
                const float keep_v = std::clamp(dyns::F(p, 4), 0.0f, 1.0f);
                if (j.contact >= 0) {
                    const Mat4& f = shapes_[size_t(j.contact)].frame;
                    const Vec3 carried = Add(Translation(f), TransformDir(f, j.contact_local));
                    if (keep_v > 0) {
                        const Vec3 d = carried - j.pos, n = j.contact_normal;
                        const Vec3 dn = Scale(n, Dot(d, n));
                        j.vel = Add(Scale(d - dn, dyns::F(p, 0x30)), Scale(dn, dyns::F(p, 0x34)));
                    }
                    j.pos = carried;
                } else if (keep_v > 0) {
                    j.vel = Add(j.vel, j.pos - j.prev);
                }
                if (!warm_) j.vel = {};  // no velocity while settling
                j.prev = j.pos;
                j.vel = Scale(j.vel, keep_v);  // FUN_0004E1E0
                // shortcut: FUN_0004E1E0's P+0x18 push away from the parent's last position is not ported
                Vec3 next = Add(j.pos, j.vel);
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
                // the spring back to rest (FUN_0004E9E0): P+0xC of the way each step; P+0x85/0x86/0x87 lock an axis of
                // the limit frame out of it
                Vec3 q = TransformDir(Transpose(frame), next - rest);
                if (stiff > 0) {
                    const float keep = 1 - stiff;
                    if (!p[0x85]) q.x *= keep;
                    if (!p[0x86]) q.y *= keep;
                    if (!p[0x87]) q.z *= keep;
                }
                // the box around the rest position in the limit frame (FUN_0004C080 -> FUN_0004F270), from degrees:
                // along the bone (x) len (1 - cos a) with a's sign (P+0x40 / 0x4C), across it len sin b and len sin c
                // (P+0x44 / 0x50, P+0x48 / 0x54); +-90 means no limit
                // shortcut: 0x101's root scaling (FUN_0004C080's level, from the entry's per-strand byte), the b / c
                // swap it picks, and the cone of P+0x68 (FUN_0004EBB0, 5 joints in the costumes checked) are skipped
                const auto along = [&](float a) { return std::copysign(j.length * (1 - std::cos(a * kDegree)), a); };
                const float lo_x = dyns::F(p, 0x40), hi_x = dyns::F(p, 0x4C);
                const float lo_y = dyns::F(p, 0x44), hi_y = dyns::F(p, 0x50), lo_z = dyns::F(p, 0x48), hi_z = dyns::F(p, 0x54);
                if (lo_x > -90) q.x = std::max(q.x, along(lo_x));
                if (hi_x < 90) q.x = std::min(q.x, along(hi_x));
                if (lo_y > -90) q.y = std::max(q.y, j.length * std::sin(lo_y * kDegree));
                if (hi_y < 90) q.y = std::min(q.y, j.length * std::sin(hi_y * kDegree));
                if (lo_z > -90) q.z = std::max(q.z, j.length * std::sin(lo_z * kDegree));
                if (hi_z < 90) q.z = std::min(q.z, j.length * std::sin(hi_z * kDegree));
                next = Add(rest, TransformDir(frame, q));
                const Vec3 d = next - parent.pos;  // the length
                next = Length(d) > 1e-6f ? Add(parent.pos, Scale(Normalize(d), j.length)) : rest;
                if (s.left >= 0 || s.right >= 0) {  // P+0x64 bit 0x2000 turns the side links on
                    uint32_t flags = 0;
                    std::memcpy(&flags, p.data() + 0x64, 4);
                    if (flags & 0x2000) {
                        SideLinks(size_t(&s - strands_.data()), k, next);
                        const Vec3 e = next - parent.pos;
                        if (Length(e) > 1e-6f) next = Add(parent.pos, Scale(Normalize(e), j.length));
                    }
                }
                if (Shapes() > 0) {
                    // the push-out, then the length band (FUN_0004F880, FUN_0004F0D0): a joint pushed nearer than
                    // min_len goes out to it and is pushed again; past max_len it comes back to it. min_len eases
                    // 5% a step back to P+0x38 x the length, and drops to the distance a push leaves (FUN_0004FAA0)
                    j.contact = -1;
                    j.min_len = j.min_len * 0.95f + j.length * std::max(0.0f, dyns::F(p, 0x38)) * 0.05f;
                    Collide(next, p, world, parent.pos, j.length, &j);
                    const Vec3 e = next - parent.pos;
                    const float dist = Length(e);
                    if (dist > 1e-6f && dist < j.min_len) {
                        next = Add(parent.pos, Scale(e, j.min_len / dist));
                        Collide(next, p, world, parent.pos, j.length, &j);
                    } else if (dist > j.max_len) {
                        next = Add(parent.pos, Scale(e, j.max_len / dist));
                    }
                    j.min_len = std::min(j.min_len, Length(next - parent.pos));
                }
                j.pos = next;
                j.frame = Between(Normalize(TransformDir(frame, j.in_dir)), Normalize(j.pos - parent.pos)) * frame;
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
            // the shape in the root's frame, for drawing between steps (Show)
            const Mat4 to_root = Transpose(s.joints[0].frame);
            for (Joint& j : s.joints) {
                const Vec3 rel = TransformDir(to_root, j.pos - s.joints[0].pos);
                j.rel_prev = warm_ ? j.rel : rel;
                j.rel = rel;
                j.rot_rel = to_root * j.rot;
            }
            // written back at once: a later strand may hang off this one (btm_ribbonL off btm_ribbonL_bind's tip)
            Write(s, world);
        }
        warm_ = warm_ || pass + 1 == passes;
    }
    last_pose_ = pose;
    // drawn between the last two steps at this frame's time, so a display above 60 Hz does not show a step's jump
    for (const Strand& s : strands_) Show(s, DrawAt(), pose, world_out);
}

void Dynamics::SideLinks(size_t strand, size_t k, Vec3& p) const {
    // the 0x101 side links (FUN_000538F0 / FUN_000529E0): the distance to the neighbouring strand's joint at the same
    // depth stays in a band; with both neighbours the two results are blended (+0x2E8, here 0.5)
    // shortcut: the band is 0.8-1.5 x the distance at build; the eboot's widens with the strands' swing (link blocks
    // +0x14 / +0x1C / +0x20 / +0x24, source not mapped)
    const Strand& s = strands_[strand];
    const auto band = [&](int other, const std::vector<float>& rest, Vec3& q) {
        if (other < 0 || k >= rest.size() || k >= strands_[size_t(other)].joints.size()) return false;
        const Vec3 n = strands_[size_t(other)].joints[k].pos, d = q - n;
        const float len = Length(d), lo = rest[k] * 0.8f, hi = rest[k] * 1.5f;
        if (len < 1e-6f || (len >= lo && len <= hi)) return false;
        q = Add(n, Scale(d, std::clamp(len, lo, hi) / len));
        return true;
    };
    Vec3 l = p, r = p;
    const bool hit_l = band(s.left, s.rest_left, l), hit_r = band(s.right, s.rest_right, r);
    if (hit_l && hit_r) p = Scale(Add(l, r), 0.5f);
    else if (hit_l) p = l;
    else if (hit_r) p = r;
}

bool Dynamics::Nearest(const Surface& sf, Vec3 p, const std::vector<Mat4>& world, float& dist, Vec3& normal) {
    bool found = false;
    for (size_t r = 0; r + 1 < sf.nodes.size(); ++r) {
        for (size_t c = 0; c + 1 < sf.nodes[r].size() && c + 1 < sf.nodes[r + 1].size(); ++c) {
            const int ids[4] = {sf.nodes[r][c], sf.nodes[r][c + 1], sf.nodes[r + 1][c + 1], sf.nodes[r + 1][c]};
            Vec3 v[4];
            for (int i = 0; i < 4; ++i) v[i] = ids[i] >= 0 ? Translation(world[size_t(ids[i])]) : Vec3{};
            for (const auto& t : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) {
                if (ids[t[0]] < 0 || ids[t[1]] < 0 || ids[t[2]] < 0) continue;  // an empty cell
                const Vec3 a = v[t[0]], e1 = v[t[1]] - a, e2 = v[t[2]] - a;
                Vec3 n = Cross(e1, e2);
                if (Length(n) < 1e-9f) continue;
                n = Normalize(n);
                const float d = Dot(p - a, n);
                if (std::abs(d) > 0.15f || (found && std::abs(d) >= std::abs(dist))) continue;
                const Vec3 w = p - Scale(n, d) - a;  // barycentric of the projection
                const float d00 = Dot(e1, e1), d01 = Dot(e1, e2), d11 = Dot(e2, e2), d20 = Dot(w, e1), d21 = Dot(w, e2);
                const float den = d00 * d11 - d01 * d01;
                if (std::abs(den) < 1e-12f) continue;
                const float bv = (d11 * d20 - d01 * d21) / den, bw = (d00 * d21 - d01 * d20) / den;
                if (bv < 0 || bw < 0 || bv + bw > 1) continue;
                found = true, dist = d, normal = n;
            }
        }
    }
    return found;
}

void Dynamics::AddHits(const bmar::Model& model, const std::vector<dyns::Hit>& hits) {
    std::unordered_map<std::string, int> by_name;
    for (uint32_t i = 0; i < model.nodes.size(); ++i) by_name.emplace(model.nodes[i].name, int(i));
    const auto node = [&](const std::string& name) {
        const auto it = by_name.find(name);
        return it == by_name.end() ? -1 : it->second;
    };
    const auto angles = [](float x, float y, float z) {  // degrees; shortcut: the eboot's order (FUN_00034050) is not traced
        Mat4 rx, ry, rz;
        const float a = x * kDegree, b = y * kDegree, c = z * kDegree;
        rx(1, 1) = std::cos(a), rx(1, 2) = -std::sin(a), rx(2, 1) = std::sin(a), rx(2, 2) = std::cos(a);
        ry(0, 0) = std::cos(b), ry(0, 2) = std::sin(b), ry(2, 0) = -std::sin(b), ry(2, 2) = std::cos(b);
        rz(0, 0) = std::cos(c), rz(0, 1) = -std::sin(c), rz(1, 0) = std::sin(c), rz(1, 1) = std::cos(c);
        return rx * ry * rz;
    };
    const auto cone = [](Shape& s, float degrees) {
        const float t = degrees * kDegree;
        s.sc = std::sin(t) * std::cos(t), s.slope = std::tan(t);
    };
    for (const dyns::Hit& h : hits) {
        if (h.slot < 0 || h.slot >= 64) continue;
        Shape s;
        s.slot = h.slot;
        const std::vector<float>& f = h.f;
        // a pack's shape in the ground's slot replaces default_ground (added in FUN_00054000 only to an empty slot 31)
        std::erase_if(shapes_, [&](const Shape& g) { return g.kind == Shape::kGround && g.slot == h.slot; });
        if (h.type == 0) {  // a pack's own ground: record +0 its height
            if (f.empty()) continue;
            s.kind = Shape::kGround, s.r = f[0];
            shapes_.push_back(s);
            continue;
        }
        if ((h.type == 0x200 || h.type == 0x280 || h.type == 0x202) && f.size() >= 22) {
            // record: +0 bone, +8 offset, +0x14 radius, +0x1C/+0x20 the X range, +0x24 cone angle, +0x28 angles,
            // +0x38 bone B, +0x40 the point on B to aim at, +0x4C the local axis that aims there
            // shortcut: 0x202's own update (FUN_00035110) is not read; it is framed as 0x200
            s.a = node(h.bone), s.b = h.bone_b.empty() ? -1 : node(h.bone_b);
            s.offset = {f[2], f[3], f[4]}, s.r = f[5], s.p0 = f[7], s.p1 = f[8];
            cone(s, f[9]);
            s.local = angles(f[10], f[11], f[12]);
            s.aim_point = {f[16], f[17], f[18]}, s.axis = {f[19], f[20], f[21]};
            s.inside = h.type == 0x280;
        } else if (f.size() >= 12 && (h.type == 9 || h.type == 0xA || h.type == 0xB || h.type == 0xE || h.type == 0xF ||
                                      h.type == 0x11 || (h.type >= 0x18 && h.type <= 0x1B) || h.type == 0x15 ||
                                      h.type == 0x16)) {
            // the 48-byte family (FUN_00034370) and the arms: +0 offset, +0xC radius, +0x14/+0x18 the X range,
            // +0x1C cone angle, +0x20/+0x24 two angles, +0x28 the bone the frame aims its X at
            if (h.type == 0x15 || h.type == 0x16) {
                // the arms (FUN_000355D0 / FUN_00035820): the frame runs along the upper arm (FUN_00055F90's table,
                // 0x15 left, 0x16 right), moved by the offset, then re-aimed at the record's bone if it names one
                // shortcut: the two small shifts of record +0x30 / +0x34 while the arm is raised are skipped
                const bool left = h.type == 0x15;
                s.spine = node("Bip001_Spine1");
                s.a = node(left ? "Bip001_LeftArm" : "Bip001_RightArm");
                s.fore = node(left ? "Bip001_LeftForeArm" : "Bip001_RightForeArm");
                s.b = h.bone.empty() ? -1 : node(h.bone);
                if (s.spine < 0 || s.fore < 0) continue;
            } else {
                // the frame's bone comes from the loader by type (FUN_000546C0's table at 0x5E5674); the record's bone
                // only aims it (M33 T7n: read as the frame's bone before, which dropped the records without one)
                const char* base = h.type == 9 || h.type == 0xA ? "Bip001_Hips"
                                   : h.type == 0xB             ? "Bip001_Neck"
                                   : h.type == 0xE             ? "Bip001_LeftHand"
                                   : h.type == 0xF             ? "Bip001_RightHand"
                                   : h.type == 0x11            ? "Bip001_Spine1"
                                   : h.type == 0x18            ? "Bip001_LeftForeArm"
                                   : h.type == 0x19            ? "Bip001_RightForeArm"
                                   : h.type == 0x1A            ? "Bip001_Head"
                                                               : "Bip001_Spine";
                s.a = node(base), s.offset_first = false;  // +0x144 = 0: aim from the bone, then the offset (FUN_00034AE0)
                if (!h.bone.empty() && (s.b = node(h.bone)) < 0) continue;
                if (h.type == 0xA) {
                    if (f.size() < 17) continue;
                    s.kind = Shape::kWaist;
                    s.thigh[0] = node("Bip001_LeftUpLeg"), s.thigh[1] = node("Bip001_RightUpLeg");
                    if (s.thigh[0] < 0 || s.thigh[1] < 0) continue;
                    s.reach = f[12], s.turn_z = f[13], s.turn_y = f[14], s.from = f[15] * kDegree, s.to = f[16] * kDegree;
                    s.ease = (-f[7] - f[12]) * kDegree * 1.67f;  // FUN_00036040, as the eboot has it (degrees less the reach)
                }
            }
            s.offset = {f[0], f[1], f[2]}, s.r = f[3], s.p0 = f[5], s.p1 = f[6];
            cone(s, f[7]);
            s.local = angles(0, f[8], f[9]);
        } else if (h.type == 0x100 && f.size() >= 8) {
            s.kind = Shape::kEllipsoid;
            // FUN_00033130: a sphere of radius +0x14 in the bone's frame scaled by (+0x1C, +0x18, +0x14) / +0x14, so
            // the semi-axes are x = +0x1C, y = +0x18, z = +0x14 (M33 T7g: read the other way round, the face was too
            // wide and held side hair out)
            s.a = node(h.bone), s.offset = {f[2], f[3], f[4]}, s.radii = {f[7], f[6], f[5]};
        } else if (h.type == 6 && f.size() >= 20) {
            // the hip (FUN_0003F1F0): Hips' frame aimed along X at Spine (FUN_0003F5A0, FUN_00047B10), with four
            // sections of 20 bytes each (the height x, the centre's y and z, the radii along z and y), from top to bottom
            s.kind = Shape::kHip;
            s.a = node("Bip001_Hips"), s.b = node("Bip001_Spine");
            if (s.b < 0) continue;
            for (int k = 0; k < 4; ++k) std::copy_n(f.begin() + 5 * k, 5, s.sections[k]);
        } else if (h.type >= 0x400 && h.type <= 0x402) {  // the tie (FUN_0003E2D0) and its arm-following kin (FUN_0003E750)
            TieMesh tie;
            if (tie.Build(model, h)) ties_.push_back(std::move(tie));
            continue;
        } else if (h.type == 0x500) {  // the legs (FUN_00040D50)
            LegMesh legs;
            if (legs.Build(model, f, h.slot)) legs_.push_back(std::move(legs));
            continue;
        } else if (h.type == 0x301) {  // the back (FUN_0003ABE0)
            BackMesh back;
            if (back.Build(model, f, h.slot)) backs_.push_back(std::move(back));
            continue;
        } else {
            // shortcut: 8 (the lower legs, FUN_000463F0) and 0xD / 0x12 / 0x14 / 5 / 0xC are not ported
            continue;
        }
        if (s.a >= 0 && (s.kind != Shape::kCapsule || s.r > 0)) shapes_.push_back(s);
    }
}

void Dynamics::Frames(const std::vector<Mat4>& world) {
    for (BackMesh& b : backs_) b.Update(world);
    for (LegMesh& l : legs_) l.Update(world);
    for (TieMesh& t : ties_) t.Update(world);
    for (Shape& s : shapes_) {
        if (s.kind == Shape::kGround) continue;  // its frame stays the identity
        if (s.fore >= 0) {  // an arm (FUN_00035820)
            const Mat4 spine = Rotation(world[size_t(s.spine)]);
            const Vec3 upper = Translation(world[size_t(s.a)]);
            Mat4 r = ArmFrame(spine, upper, Translation(world[size_t(s.fore)]));
            const Vec3 origin = Add(upper, TransformDir(r, s.offset));
            if (s.b >= 0) r = ArmFrame(spine, origin, Translation(world[size_t(s.b)]));
            s.frame = r * s.local;
            s.frame(0, 3) = origin.x, s.frame(1, 3) = origin.y, s.frame(2, 3) = origin.z;
            continue;
        }
        const Mat4& a = world[size_t(s.a)];
        Mat4 r = Rotation(a);
        const Vec3 t = Translation(a);
        Vec3 origin = Add(t, TransformDir(r, s.offset));
        if (s.b >= 0) {  // turn the frame so `axis` points at the point on B (FUN_00034AE0, FUN_00047B10)
            const Mat4& b = world[size_t(s.b)];
            const Vec3 target = Add(Translation(b), TransformDir(Rotation(b), s.aim_point));
            const Vec3 dir = TransformDir(Transpose(r), target - (s.offset_first ? origin : t));
            if (Length(dir) > 1e-6f && Length(s.axis) > 1e-6f) r = r * Between(Normalize(s.axis), Normalize(dir));
            if (!s.offset_first) origin = Add(t, TransformDir(r, s.offset));
        }
        s.frame = s.kind == Shape::kCapsule || s.kind == Shape::kWaist ? r * s.local : r;
        s.frame(0, 3) = origin.x, s.frame(1, 3) = origin.y, s.frame(2, 3) = origin.z;
        if (s.kind != Shape::kWaist) continue;
        // FUN_000363C0 / FUN_00036810: per thigh, its direction (-X) in the waist's frame gives a swing a = atan2(y, x)
        // (within +-90 degrees, eased as a (|a| / ease)^2 under `ease`) and a lift atan2(-z, 1); the hip bone's frame is
        // turned by turn_z x a about its Z, then turn_y x the lift about its Y, and takes the offset and angles
        const Mat4 to_waist = Transpose(s.frame);
        for (int k = 0; k < 2; ++k) {
            const Mat4 thigh = Rotation(world[size_t(s.thigh[k])]);
            const Vec3 d = TransformDir(to_waist, {-thigh(0, 0), -thigh(1, 0), -thigh(2, 0)});
            float a = std::clamp(std::atan2(d.y, d.x), -kPi / 2, kPi / 2);
            if (s.ease > 0 && std::abs(a) < s.ease) a *= (std::abs(a) / s.ease) * (std::abs(a) / s.ease);
            Mat4 m = r * RotZ(a * s.turn_z);
            if (s.turn_y != 0) m = m * RotY(std::atan2(-d.z, 1.0f) * s.turn_y);
            const Vec3 o = Add(t, TransformDir(m, s.offset));
            s.thighs[k] = m * s.local;
            s.thighs[k](0, 3) = o.x, s.thighs[k](1, 3) = o.y, s.thighs[k](2, 3) = o.z;
        }
    }
}

// FUN_00036AC0: the waist's frame for p. Its angle round the axis (from the frame's Y, on the left thigh's side for
// z > 0) picks the frames: under `from` it is that thigh's, blended half-way to the other thigh's at the front;
// `from` to `to` it gives way to the waist's own; past `to` it is the waist's own. Within `reach` radii of the axis
// (|(x, y / r, z / r)|) it gives way to the waist's own again, fully at one radius
Mat4 Dynamics::WaistFrame(const Shape& s, Vec3 p) {
    const Vec3 q = TransformDir(Transpose(s.frame), p - Translation(s.frame));
    const bool left = q.z > 0;
    const float a = std::atan2(std::abs(q.z), q.y);
    const Mat4& own = s.thighs[left ? 0 : 1];
    if (a >= s.to) return s.frame;
    Mat4 m = a >= s.from ? Blend(own, s.frame, (a - s.from) / (s.to - s.from))
                         : Blend(s.thighs[left ? 1 : 0], own, a / s.from * 0.5f + 0.5f);
    const Vec3 v{q.x, q.y / s.r, q.z / s.r};
    if (Dot(v, v) < s.reach * s.reach) m = Blend(s.frame, m, (Length(v) - 1) / (s.reach - 1));
    return m;
}

void Dynamics::Collide(Vec3& p, const dyns::Params& params, const std::vector<Mat4>& world, Vec3 parent,
                       float length, Joint* contact) const {
    // the contact record (+0x1AC, FUN_0004F880): the point as pushed, in the shape's frame, and the normal. The
    // ellipsoid (FUN_00033790) leaves its normal at a zero global (0xEAE2B8, never written)
    // shortcut: the shape of highest priority (shape +0x40) wins in the eboot; here the last one to push. The meshes
    // (back, tie, legs) do not record one (their carry, FUN_00039AC0 / FUN_00043220, is not ported)
    const auto record = [&](const Shape& s, Vec3 from) {
        if (!contact) return;
        contact->contact = int(&s - shapes_.data());
        contact->contact_local = TransformDir(Transpose(s.frame), p - Translation(s.frame));
        const Vec3 d = p - from;
        contact->contact_normal = s.kind == Shape::kEllipsoid || Length(d) < 1e-6f ? Vec3{} : Normalize(d);
    };
    for (const Shape& s : shapes_) {
        const uint8_t on = params[0xC0 + size_t(s.slot)];
        if (on == 0 || on >= 0x80) continue;
        if (s.kind == Shape::kGround) {
            // FUN_00033090: at or below the floor plus the joint's P byte 2 (cm, joint +0x1DC, FUN_0004C080), lifted
            // onto it; its carry (FUN_00033120) is empty, so a joint resting there keeps its point
            const float top = s.r + float(int8_t(params[2])) * 0.01f;
            if (p.z > top) continue;
            const Vec3 from = p;
            p.z = top;
            record(s, from);
            continue;
        }
        if (s.kind == Shape::kHip) {
            // FUN_0003FA50: between the top and bottom sections' heights, the two sections either side are blended at
            // the point's height (FUN_0003F010); a point inside that ellipse goes out to it, across the X axis
            const Mat4& f = s.frame;
            const Vec3 x{f(0, 0), f(1, 0), f(2, 0)}, y{f(0, 1), f(1, 1), f(2, 1)}, z{f(0, 2), f(1, 2), f(2, 2)};
            const Vec3 d = p - Translation(f);
            const float h = Dot(d, x);
            if (h > s.sections[0][0] || h <= s.sections[3][0]) continue;
            int k = 1;
            while (k < 3 && s.sections[k][0] >= h) ++k;
            const float* a = s.sections[k - 1];
            const float* b = s.sections[k];
            const float t = (h - a[0]) / (b[0] - a[0]);
            const auto mix = [&](int i) { return a[i] + (b[i] - a[i]) * t; };
            const float cy = mix(1), cz = mix(2), rz = mix(3), ry = mix(4);
            const float qy = (Dot(d, y) - cy) / ry, qz = (Dot(d, z) - cz) / rz;
            const float len = std::sqrt(qy * qy + qz * qz);
            if (len >= 1 || ry <= 0 || rz <= 0) continue;
            const float uy = len > 1e-6f ? qy / len : 0, uz = len > 1e-6f ? qz / len : 1;
            const Vec3 from = p;
            p = Add(Translation(f), Add(Scale(x, h), Add(Scale(y, cy + uy * ry), Scale(z, cz + uz * rz))));
            record(s, from);
            continue;
        }
        const Mat4 frame = s.kind == Shape::kWaist ? WaistFrame(s, p) : s.frame;
        const Vec3 o = Translation(frame);
        Vec3 q = TransformDir(s.kind == Shape::kWaist ? Inverse(frame) : Transpose(frame), p - o);
        if (s.kind == Shape::kEllipsoid) {
            const Vec3 n{q.x / s.radii.x, q.y / s.radii.y, q.z / s.radii.z};
            const float len = Length(n);
            if (len >= 1 || len < 1e-6f) continue;
            q = Scale(q, 1 / len);
        } else {
            // the tapered capsule: radius r + x * tan(cone) over x in [p1, p0], spheres at both ends (FUN_00033A30);
            // `inside` keeps the point inside instead
            const float yz = std::sqrt(q.y * q.y + q.z * q.z);
            if (q.x >= s.p1 && q.x <= s.p0) {
                const float r = s.r + q.x * s.slope;
                if (s.inside ? yz <= r : yz >= r) continue;
                const float x = q.x + (yz - r) * s.sc, r2 = s.r + x * s.slope;
                const float cy = yz > 1e-6f ? q.y / yz : 1, cz = yz > 1e-6f ? q.z / yz : 0;
                q = {x, cy * r2, cz * r2};
            } else {
                const float c = q.x > s.p0 ? s.p0 : s.p1, rc = s.r + c * s.slope;
                const Vec3 d{q.x - c, q.y, q.z};
                const float len = Length(d);
                if ((s.inside ? len <= rc : len >= rc) || len < 1e-6f) continue;
                q = Add({c, 0, 0}, Scale(d, rc / len));
            }
        }
        const Vec3 from = p;
        p = Add(o, TransformDir(frame, q));
        record(s, from);
    }
    // the back: the joint's radius is P+0x3C x its segment length (joint +0x254, FUN_0004C080); its push may reach
    // radius + min(length / 2, 5 cm) from the parent (+0x25C)
    const float radius = std::max(0.0f, dyns::F(params, 0x3C)) * length;
    const float reach = radius + std::min(length * 0.5f, 0.05f);
    for (const BackMesh& b : backs_) {
        const uint8_t on = params[0xC0 + size_t(b.Slot())];
        if (on != 0 && on < 0x80) b.Collide(p, radius, parent, reach);
    }
    for (const TieMesh& t : ties_) {
        const uint8_t on = params[0xC0 + size_t(t.Slot())];
        if (on != 0 && on < 0x80) t.Collide(p, radius, parent, reach);
    }
    // the legs: the parts the joint's P+0x64 bits 0-3 name (joint +0x1D8, FUN_0004C080; read by FUN_00042EF0)
    uint32_t parts = 0;
    std::memcpy(&parts, params.data() + 0x64, 4);
    for (const LegMesh& l : legs_) {
        const uint8_t on = params[0xC0 + size_t(l.Slot())];
        if (on != 0 && on < 0x80) l.Collide(p, parts & 0xF, radius, parent, reach);
    }
    // type 7: a joint that crossed to the other side of the surface (or within 1 cm of it) is put back 1 cm on its
    // own side, along the face's normal
    // shortcut: FUN_000389B0 walks faces from the last hit and FUN_000380C0's push is not read; this tests all faces
    for (const Surface& sf : surfaces_) {
        const uint8_t on = params[0xC0 + size_t(sf.slot)];
        if (on == 0 || on >= 0x80) continue;
        float d;
        Vec3 n;
        if (Nearest(sf, p, world, d, n) && d * sf.side < 0.01f) p = Add(p, Scale(n, (0.01f - d * sf.side) * sf.side));
    }
}

}
