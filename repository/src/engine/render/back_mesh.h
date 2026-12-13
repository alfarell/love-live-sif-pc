#pragma once
// The costume `back` collision shape (hit type 0x301, M33 T7e: analysis/202612130043-m33-costume-physics-collision/
// 202612132249 and 202612140045-analysis.md): a sheet of 12 or 15 points over the shoulders, back and hips, hung on
// Spine, Spine1, Head and Hips, on the two shoulder models (FUN_00048810) and on the Head and Hips body frames
// (FUN_00049F50), rebuilt each step (FUN_0003B700). A joint behind the face it lies over is moved onto that face
// (FUN_000389B0 / FUN_000380C0). The eboot's math is done in the game's space (Y up) and the points are kept in the
// model's (Z up).

#include <array>
#include <vector>

#include "engine/core/math.h"
#include "engine/formats/bmar.h"

namespace sif {

class BackMesh {
public:
    // `record`: the hit record's floats (r0 .. r22); false when the model lacks a bone the shape needs
    bool Build(const bmar::Model& model, const std::vector<float>& record, int slot);
    void Update(const std::vector<Mat4>& world);  // this step's points, from the posed node matrices
    // `radius`: the joint's collision radius; `parent`, `reach`: how far from its parent a push may put it
    void Collide(Vec3& p, float radius, Vec3 parent, float reach) const;
    int Slot() const { return slot_; }
    const std::vector<Vec3>& Points() const { return points_; }

private:
    int slot_ = 0;
    bool small_ = false;  // records 19 and 20 both <= 0: 12 points, 16 faces
    std::array<float, 23> r_{};
    int spine_ = -1, spine1_ = -1, head_ = -1, hips_ = -1, neck_ = -1;
    int arm_[2] = {-1, -1}, fore_[2] = {-1, -1}, hand_[2] = {-1, -1};
    float upper_[2] = {0, 0};  // the upper arm's length at the first step (shoulder +0x16C)
    std::vector<Vec3> points_;
};

}
