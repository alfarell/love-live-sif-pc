#pragma once
// Costume dynamics (M32 T3): the `_DM_` chains of a costume model (hair, ribbons, tails, skirts) simulated on top of
// the animated pose, after the game's joint step (analysis/202612120029-m32-verification-and-costumes, 202612120752 …
// 202612121433-analysis.md). Model space (Z up). Per strand: the first joint follows its animated node; each next
// joint keeps P+4 of its velocity, takes the force of its frame (0: world gravity; else its build direction turned by
// the reference bone since the build), stays inside its angle box around the rest pose under its parent, and keeps
// its length, then is pushed out of the collision shapes its P+0xC0 slots name, and its length is kept again (M33 T4:
// analysis/202612130043-m33-costume-physics-collision). The joints' node matrices are then rebuilt so the skin follows.

#include <cstdint>
#include <vector>

#include "engine/core/math.h"
#include "engine/formats/bmar.h"
#include "engine/formats/dyns.h"

namespace sif {

class Dynamics {
public:
    // Binds the entries' joints to the model's nodes by name, from the posed `world` (the build pose)
    void Build(const bmar::Model& model, const std::vector<dyns::Entry>& entries, const std::vector<Mat4>& world);
    // Adds collision shapes (the member's own pack and the costume's); call after Build
    void AddHits(const bmar::Model& model, const std::vector<dyns::Hit>& hits);
    size_t Shapes() const { return shapes_.size(); }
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
        Vec3 pos, prev;
        Mat4 rot;         // current rotation (3x3 in a Mat4)
    };
    struct Strand {
        std::vector<Joint> joints;
        bool shared_root = false;  // another strand starts at the same node
    };
    std::vector<Strand> strands_;
    // a tapered capsule along its frame's X (FUN_00033A30), an ellipsoid (FUN_00033790), or a capsule between two
    // nodes (the legs, shortcut)
    struct Shape {
        enum Kind { kCapsule, kEllipsoid, kSegment } kind = kCapsule;
        int slot = 0;
        int a = -1, b = -1;   // nodes: the frame's bone and the one it aims at (kSegment: the two ends)
        Vec3 offset, aim_point, axis{1, 0, 0}, radii;
        Mat4 local;           // the record's three angles
        float r = 0, p0 = 0, p1 = 0, sc = 0, slope = 0;
        bool inside = false, offset_first = true;
        Mat4 frame;           // this step's (rotation and translation)
    };
    std::vector<Shape> shapes_;
    void Frames(const std::vector<Mat4>& world);
    void Collide(Vec3& p, const dyns::Params& params) const;
    std::vector<int> ref_nodes_;      // the 15 reference bones (FUN_000544E0), -1 if missing
    std::vector<Mat4> ref_build_;     // their rotations at build
    bool warm_ = false;
};

}
