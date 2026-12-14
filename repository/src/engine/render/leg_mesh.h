#pragma once
// The costume `legs` collision shape (hit type 0x500, M33 T7i: analysis/202612130043-m33-costume-physics-collision/
// 202612141226-analysis.md): per leg a capsule from the hip to the knee that tapers from a top to a bottom radius,
// with rounded ends, and two sheets of three faces between the legs (in front of and behind them), rebuilt each step
// from Hips and the thigh and shin bones (FUN_00042000, FUN_00042B40, FUN_00041930). A joint tests the parts its
// P+0x64 bits name (1 left leg, 2 right leg, 4 and 8 the two sheets; FUN_00042EF0). The eboot's math is done in the
// game's space (Y up).

#include <array>
#include <cstdint>
#include <vector>

#include "engine/core/math.h"
#include "engine/formats/bmar.h"

namespace sif {

class LegMesh {
public:
    // `record`: the hit record's floats (the flags, then a half of 20 per side); false without the six bones
    bool Build(const bmar::Model& model, const std::vector<float>& record, int slot);
    void Update(const std::vector<Mat4>& world);  // this step's legs and sheets, from the posed node matrices
    // `parts`: the joint's P+0x64 & 0xF; `radius`, `parent`, `reach`: the sheets' push limits (as the back's)
    void Collide(Vec3& p, uint32_t parts, float radius, Vec3 parent, float reach) const;
    int Slot() const { return slot_; }
    const std::vector<Vec3>& Points() const { return points_; }

private:
    struct Half {
        Vec3 hip, knee, hip_point, knee_point;  // offsets (+0x00, +0x0C, +0x124, +0x130)
        float top = 0, bottom = 0, length = 0, swing = 0, twist = 0;
    };
    struct Leg {  // this step's capsule, in the game's space
        Vec3 x, y, z, origin;  // the frame (block +0x80), rows
        float top = 0, bottom = 0, length = 0;
    };
    struct Plane {
        Vec3 n;
        float d = 0;
    };
    int slot_ = 0;
    uint32_t flags_ = 0;
    std::array<Half, 2> half_{};
    int bones_[6] = {-1, -1, -1, -1, -1, -1};  // Spine, Hips, Left/RightUpLeg, Left/RightLeg
    float thigh_ = 0;                          // |LeftLeg - LeftUpLeg| at the first step (+0x2F8)
    std::array<Leg, 2> legs_{};
    std::vector<Vec3> points_;                       // model space
    std::vector<std::array<int, 3>> faces_;
    int sheet4_[2] = {-1, -1}, sheet8_[2] = {-1, -1};  // the faces bits 4 and 8 test (first, last)
    Plane planes4_[2], planes8_[2];                   // game space, per side
    Plane side_;  // the point's z in Hips' frame: the nearer leg is tested first
    bool Inside(const Plane (&planes)[2], Vec3 g) const;
};

}
