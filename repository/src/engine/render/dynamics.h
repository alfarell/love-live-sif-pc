#pragma once
// Costume dynamics (M32 T3): the `_DM_` chains of a costume model (hair, ribbons, tails, skirts) simulated on top of
// the animated pose, after the game's joint step (analysis/202612120029-m32-verification-and-costumes, 202612120752 …
// 202612121433-analysis.md). Model space (Z up). Per strand: the first joint follows its animated node; each next
// joint keeps P+4 of its velocity, takes the force of its frame (0: world gravity; else its build direction turned by
// the reference bone since the build), stays inside its angle box around the rest pose under its parent, and keeps
// its length. The joints' node matrices are then rebuilt so the skin follows.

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
    std::vector<int> ref_nodes_;      // the 15 reference bones (FUN_000544E0), -1 if missing
    std::vector<Mat4> ref_build_;     // their rotations at build
    bool warm_ = false;
};

}
