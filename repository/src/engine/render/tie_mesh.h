#pragma once
// The costume `tie` collision shapes (hit types 0x400-0x402, M33 T7k / T7m: analysis/202612130043-m33-costume-physics-
// collision/202612141353 and 202612141745-analysis.md): a small sheet of 3 to 6 points on up to three bones (the
// record's +0, +8, +0x10), usually in front of the chest, keeping ties, necklaces and ribbons off it (FUN_0003E2D0 ->
// FUN_0003E360, FUN_0003E620; points FUN_00039660; collide FUN_00039560 as the back's). 0x401 (left) and 0x402 (right)
// are the same sheet whose side corner and fourth point follow that arm (FUN_0003E750, points FUN_0003E800).

#include <array>
#include <vector>

#include "engine/core/math.h"
#include "engine/formats/bmar.h"
#include "engine/formats/dyns.h"

namespace sif {

class TieMesh {
public:
    bool Build(const bmar::Model& model, const dyns::Hit& hit);  // false without its bones
    void Update(const std::vector<Mat4>& world);
    void Collide(Vec3& p, float radius, Vec3 parent, float reach) const;  // the push limits as the back's
    int Slot() const { return slot_; }
    const std::vector<Vec3>& Points() const { return points_; }

private:
    int slot_ = 0;
    int arm_ = 0;                          // 0 for 0x400, 1 the left arm (0x401), 2 the right (0x402)
    int spine_ = -1, upper_ = -1, fore_ = -1;  // Bip001_Spine1 and the arm's two bones (FUN_00055F90's table)
    std::vector<int> bone_;      // per point
    std::vector<Vec3> offset_;   // per point, in its bone's frame
    std::vector<std::array<int, 3>> faces_;
    std::vector<Vec3> points_;   // this step's, model space
};

}
