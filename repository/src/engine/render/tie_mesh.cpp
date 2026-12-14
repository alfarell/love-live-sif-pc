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
    return true;
}

void TieMesh::Update(const std::vector<Mat4>& world) {
    points_.resize(bone_.size());
    for (size_t i = 0; i < bone_.size(); ++i) points_[i] = TransformPoint(world[size_t(bone_[i])], offset_[i]);
}

void TieMesh::Collide(Vec3& p, float radius, Vec3 parent, float reach) const {
    if (points_.empty() || !InBox(points_, p, radius)) return;
    FacePush(points_, faces_, p, radius, parent, reach);
}

}
