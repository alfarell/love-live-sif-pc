#include "engine/render/tie_mesh.h"

#include <string>
#include <unordered_map>

#include "engine/render/shape_math.h"

namespace sif {
namespace {

using namespace shape;

// the faces (FUN_0003E360's static tables at 0xE043C0, 0xE043E0, 0xE04410), by the point count
constexpr Face kFaces3[2] = {{0, 2, 1}, {3, 1, 2}};
constexpr Face kFaces4[4] = {{0, 3, 1}, {0, 2, 3}, {4, 1, 3}, {4, 3, 2}};
constexpr Face kFaces5[6] = {{0, 3, 1}, {0, 4, 3}, {0, 2, 4}, {5, 1, 3}, {5, 3, 4}, {5, 4, 2}};

}  // namespace

bool TieMesh::Build(const bmar::Model& model, const dyns::Hit& hit) {
    const std::vector<float>& f = hit.f;  // f[k] = record +4k; the bone names take +0 .. +0x17
    if (f.size() < 21) return false;
    std::unordered_map<std::string, int> by_name;
    for (uint32_t i = 0; i < model.nodes.size(); ++i) by_name.emplace(model.nodes[i].name, int(i));
    const auto node = [&](const std::string& name) {
        const auto it = by_name.find(name);
        return it == by_name.end() ? -1 : it->second;
    };
    const int b0 = node(hit.bone), b1 = node(hit.bone_b);
    if (b0 < 0 || b1 < 0) return false;
    slot_ = hit.slot;
    // the layout (FUN_0003E360): +0x30 > 0 adds two points, == 0 one; any of +0x48 .. +0x50 set adds one on the third
    // bone (FUN_0003E620)
    bone_ = {b0, b1, b1};
    offset_ = {{f[7], f[8], f[6]}, {f[16], f[17], f[15]}, {f[10], f[11], f[9]}};
    const float side = f[12];
    if (side > 0) {
        bone_.insert(bone_.end(), {b1, b1});
        offset_.insert(offset_.end(), {{f[13], f[14], -side}, {f[13], f[14], side}});
    } else if (side == 0) {
        bone_.push_back(b1);
        offset_.push_back({f[13], f[14], 0});
    }
    const size_t base = bone_.size();  // 3, 4 or 5
    if (f[18] != 0 || f[19] != 0 || f[20] != 0) {
        const int b2 = node(hit.bone_c);
        if (b2 < 0) return false;
        bone_.push_back(b2);
        offset_.push_back({f[19], f[20], f[18]});
    }
    const bool extra = bone_.size() > base;
    const std::span<const Face> faces = base == 3 ? std::span<const Face>(kFaces3) : base == 4 ? std::span<const Face>(kFaces4)
                                                                                               : std::span<const Face>(kFaces5);
    faces_.assign(faces.begin(), faces.begin() + (extra ? faces.size() : faces.size() / 2));
    arm_ = hit.type == 0x401 ? 1 : hit.type == 0x402 ? 2 : 0;
    if (arm_ != 0) {  // FUN_00055F90's arm table
        spine_ = node("Bip001_Spine1");
        upper_ = node(arm_ == 1 ? "Bip001_LeftArm" : "Bip001_RightArm");
        fore_ = node(arm_ == 1 ? "Bip001_LeftForeArm" : "Bip001_RightForeArm");
        if (spine_ < 0 || upper_ < 0 || fore_ < 0) return false;
    }
    return true;
}

void TieMesh::Update(const std::vector<Mat4>& world) {
    points_.resize(bone_.size());
    for (size_t i = 0; i < bone_.size(); ++i) points_[i] = TransformPoint(world[size_t(bone_[i])], offset_[i]);
    if (arm_ == 0) return;
    // FUN_0003E800. The arm's lift: the table's angle +0x4C, atan2 of the upper arm's direction along Spine1's X over
    // the rest (FUN_00048050); 0 with the arm level, 60 degrees and more count as raised
    const bool left = arm_ == 1;
    const Mat4 spine = Rotation(world[size_t(spine_)]);
    const Vec3 upper = Translation(world[size_t(upper_)]), fore = Translation(world[size_t(fore_)]);
    const Vec3 d = TransformDir(Transpose(spine), fore - upper);
    const float lift = std::atan2(d.x, std::sqrt(d.y * d.y + d.z * d.z));
    constexpr float k15 = kPi / 12, k60 = kPi / 3;
    // points 1 / 2: with the arm up, this side's lower corner slides across (its z) to the other's
    const int side = left ? 2 : 1, corner = left ? 1 : 2;  // the top point on the sheet's centre line, the lower one
    if (lift > 0) {
        const float t = lift < k60 ? lift / k60 : 1;
        Vec3 o = offset_[size_t(corner)];
        o.z = (1 - t) * o.z + t * offset_[size_t(side)].z;
        points_[size_t(corner)] = TransformPoint(world[size_t(bone_[size_t(corner)])], o);
    }
    if (points_.size() < 4) return;
    // point 3: the bone's position moved by its y / z along the arm frame's Y / Z, then by its x across the line from
    // the centre point, in the sheet's plane; on the wrong side of the sheet, or with the arm up (blended 15-60
    // degrees), point 0 mirrored in z
    const Mat4 frame = ArmFrame(spine, upper, fore);
    const Vec3 o = offset_[3];
    Vec3 q = Add(Translation(world[size_t(bone_[3])]),
                 Add(Scale({frame(0, 1), frame(1, 1), frame(2, 1)}, o.y), Scale({frame(0, 2), frame(1, 2), frame(2, 2)}, o.z)));
    const Vec3 s = points_[size_t(side)];
    const Vec3 d1 = Normalize(s - q), d2 = Normalize(points_[size_t(corner)] - s);
    q = Add(q, Scale(Cross(Cross(d2, d1), d1), o.x));
    const Vec3 c = Cross(d2, Normalize(s - points_[0]));
    const bool wrong = (Dot(c, q) - Dot(c, s) >= 0) != left;
    if (wrong || lift > k15) {
        const Vec3 r = TransformPoint(world[size_t(bone_[0])], {offset_[0].x, offset_[0].y, -offset_[0].z});
        const float w = !wrong && lift <= k60 ? (lift - k15) / (k60 - k15) : 1;
        q = Add(Scale(r, w), Scale(q, 1 - w));
    }
    points_[3] = q;
}

void TieMesh::Collide(Vec3& p, float radius, Vec3 parent, float reach) const {
    if (points_.empty() || !InBox(points_, p, radius)) return;
    FacePush(points_, faces_, p, radius, parent, reach);
}

}
