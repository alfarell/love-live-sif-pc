#pragma once
// Costume dynamics (M32 T3): the `_DM_` chains of a costume model (hair, ribbons, tails, skirts) simulated on top of
// the animated pose, after the game's joint step (analysis/202612120029-m32-verification-and-costumes, 202612120752 …
// 202612121433-analysis.md). Model space (Z up). Per strand: the first joint follows its animated node; each next
// joint keeps P+4 of its velocity, takes the force of its frame (0: world gravity; else its build direction turned by
// the reference bone since the build), moves P+0xC of the way back to its rest pose under its parent (P+0xC >= 1:
// rigid there), stays inside its box around that rest pose, and keeps its length (M33 T7c), then is pushed out of
// the collision shapes its P+0xC0 slots name and kept P+0x38..P+0x3C of its length from its parent; a joint a shape
// pushed rides on with that shape at the next step (M33 T4, T7l:
// analysis/202612130043-m33-costume-physics-collision). The joints' node matrices are then rebuilt so the skin follows.

#include <cstdint>
#include <vector>

#include "engine/core/math.h"
#include "engine/formats/bmar.h"
#include "engine/formats/dyns.h"
#include "engine/render/back_mesh.h"
#include "engine/render/leg_mesh.h"
#include "engine/render/tie_mesh.h"

namespace sif {

class Dynamics {
public:
    // Binds the entries' joints to the model's nodes by name, from the posed `world` (the build pose)
    void Build(const bmar::Model& model, const std::vector<dyns::Entry>& entries, const std::vector<Mat4>& world);
    // Adds collision shapes (the member's own pack and the costume's); call after Build
    void AddHits(const bmar::Model& model, const std::vector<dyns::Hit>& hits);
    size_t Shapes() const { return shapes_.size() + surfaces_.size() + backs_.size() + legs_.size() + ties_.size(); }
    // One step on the newly posed `world` (node matrices); writes the chain nodes back into it
    void Step(std::vector<Mat4>& world);
    bool Empty() const { return strands_.empty(); }

private:
    struct Joint {
        uint32_t node = 0;
        dyns::Params p{};
        float length = 0;
        Vec3 rest;        // position in the parent joint's frame at build (joint 0: unused)
        Vec3 build_dir;   // unit parent -> joint at build, model space
        Mat4 local;       // rotation of the node relative to its parent joint's node at build
        Vec3 in_dir;      // the incoming segment (parent -> joint) in the node's own frame at build
        Vec3 pos, prev;   // prev: the position at the start of the last step (after the carry)
        Vec3 vel;         // +0x170: P+4 x (velocity + last move), or the carry's split after a contact
        // +0x1AC: the shape that pushed the joint in its last step (-1: none), the point in that shape's frame and
        // the contact normal (world)
        int contact = -1;
        // +0x238 / +0x240: after the push the joint may sit min_len..max_len from its parent (FUN_0004F0D0)
        float min_len = 0, max_len = 0;
        Vec3 contact_local, contact_normal;
        Mat4 rot;        // current rotation (3x3 in a Mat4), aimed at the child (written back to the node)
        Mat4 frame;       // this step's frame aimed along the incoming segment (FUN_0004DAC0): the child's rest hangs off it
        Vec3 rel_prev, rel;  // the position in the root's frame at the last two steps, and the rotation at the last
        Mat4 rot_rel;
    };
    struct Strand {
        std::vector<Joint> joints;
        bool shared_root = false;  // another strand starts at the same node
        bool hangs = false;        // its root is a joint of another strand
        int left = -1, right = -1;  // 0x101 side links: the neighbouring strands of the same entry (FUN_00052200)
        std::vector<float> rest_left, rest_right;  // per joint, the distance to the neighbour's joint at build
    };
    std::vector<Strand> strands_;
    // a tapered capsule along its frame's X (FUN_00033A30), an ellipsoid (FUN_00033790) or the hip (type 6)
    struct Shape {
        // kGround (type 0, FUN_00033010 / FUN_00033090): a floor at height `r` (game Y = model Z); every body has
        // `default_ground` at slot 31 (0.05) unless a pack fills that slot
        // kWaist (0xA, FUN_000361B0 / FUN_00036040): the capsule on Bip001_Hips whose frame, per tested point, blends
        // towards copies turned with each thigh's swing (FUN_000363C0, FUN_00036AC0)
        enum Kind { kCapsule, kEllipsoid, kHip, kGround, kWaist } kind = kCapsule;
        int slot = 0;
        int a = -1, b = -1;   // nodes: the frame's bone and the one it aims at
        int spine = -1, fore = -1;  // the arms (0x15 / 0x16): Bip001_Spine1 and the forearm; `a` is the upper arm
        Vec3 offset, aim_point, axis{1, 0, 0}, radii;
        Mat4 local;           // the record's three angles
        float r = 0, p0 = 0, p1 = 0, sc = 0, slope = 0;
        bool inside = false, offset_first = true;
        float sections[4][5] = {};  // the hip: per section the height, the centre (y, z) and the z and y radii
        Mat4 frame;           // this step's (rotation and translation)
        int thigh[2] = {-1, -1};  // the waist: Bip001_LeftUpLeg, Bip001_RightUpLeg
        // the waist (record +0x30 ...): the distance (in radii) out to which the thigh frames hold, the two turns'
        // shares, the angles (radians) round the axis where the thigh frame starts and stops giving way, and the
        // swing below which the turn is eased (FUN_00036040's +0x280)
        float reach = 0, turn_z = 0, turn_y = 0, from = 0, to = 0, ease = 0;
        Mat4 thighs[2];           // the waist: this step's frames turned with the left and right thigh
    };
    std::vector<Shape> shapes_;
    // type 7 (FUN_0005DBB0): triangles over a grid of chain nodes; the joints that test it stay on the side they
    // were on in the build pose (a skirt under its coat, a ribbon over a coat tail)
    struct Surface {
        int slot = 0;
        std::vector<std::vector<int>> nodes;  // rows x columns
        float side = 1;
    };
    std::vector<Surface> surfaces_;
    std::vector<BackMesh> backs_;  // type 0x301
    std::vector<LegMesh> legs_;    // type 0x500
    std::vector<TieMesh> ties_;    // type 0x400
    // the signed distance from p to the nearest triangle of `sf` it projects into (within 0.15), with its normal
    static bool Nearest(const Surface& sf, Vec3 p, const std::vector<Mat4>& world, float& dist, Vec3& normal);
    void Frames(const std::vector<Mat4>& world);
    static void Write(const Strand& s, std::vector<Mat4>& world);  // the strand's nodes from its joints
    // the strand's nodes as drawn: `alpha` of the way from its second-last step to its last, on the root's pose
    static void Show(const Strand& s, float alpha, const std::vector<Mat4>& pose, std::vector<Mat4>& world);
    // `parent`, `length`: the joint's parent position and segment length (the back's push limits); `contact`, if
    // given, records the shape that pushed p
    void Collide(Vec3& p, const dyns::Params& params, const std::vector<Mat4>& world, Vec3 parent, float length,
                 Joint* contact = nullptr) const;
    void SideLinks(size_t strand, size_t k, Vec3& p) const;
    static Mat4 WaistFrame(const Shape& s, Vec3 p);
    std::vector<int> ref_nodes_;      // the 15 reference bones (FUN_000544E0), -1 if missing
    std::vector<Mat4> ref_build_;     // their rotations at build
    bool warm_ = false;
    double last_ = 0, accumulated_ = 0;
    double frame_ = 1.0 / 60;  // the display's frame time, smoothed
    // how far between the last two steps a frame is drawn: on a display above 60 Hz (frames under 0.9 of a step) the
    // time since the last step; at 60 Hz or below the last step itself, so the shape does not lag the body
    float DrawAt() const { return frame_ < 0.9 / 60 ? float(accumulated_ * 60) : 1.0f; }
    std::vector<Mat4> last_pose_;  // the animated pose at the last step, for the passes between it and this call  // seconds, for the fixed 60 Hz step
};

}
