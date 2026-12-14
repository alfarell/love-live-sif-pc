#pragma once
// SIF costume dynamics data (`dynamics.dyns/dynamics_data_cNN_*_dNNN.bin` in a costume pack, M32 T3): a BLBN table
// whose `s_dynamics_data` is {u64 entries*, u32 count}; each entry pointer leads to
//   +0 u32 type (low 24 bits) | flags (high 8), +8 name*, +0x10 strands*, +0x18 u32 count, +0x1C P (0x100 bytes).
// A strand is {u64 joints*, u32 count, P} (type 0: the entry itself from +0x10; types 4 and 0x101: 0x110-byte records),
// a joint {u64 node name*, P} (0x108 bytes). A joint's parameters are its P over its strand's over its entry's, by the
// eboot's merge (FUN_0004AB00). Offsets in P: analysis/202612120029-m32-verification-and-costumes/202612120758,
// 202612121329 and 202612121423-analysis.md.

#include <array>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace sif::dyns {

using Params = std::array<uint8_t, 0x100>;

// `over` (a joint's or strand's own block) on `base` (its strand's or entry's merged block)
Params Merge(const Params& over, const Params& base);

inline float F(const Params& p, size_t offset) {
    float v;
    std::memcpy(&v, p.data() + offset, 4);
    return v;
}
inline int Frame(const Params& p) { return int8_t(p[0]); }  // 0 world gravity, 1-8 a reference bone's frame
inline int ReferenceBone(const Params& p) { return int8_t(p[1]); }
inline float Force(const Params& p) { return F(p, 0x14); }

struct Joint {
    std::string node;
    Params p{};  // merged
};

struct Entry {
    std::string name;
    uint32_t type = 0, flags = 0;
    std::vector<std::vector<Joint>> strands;
    // type 7 (M33 T3): a hit surface over a grid of chain nodes (rows of node names), registered at `slot`; `offset`
    // holds the two vectors at +0x3C and +0x48 (likely the surface's offset at its two ends)
    int slot = -1;
    std::vector<std::vector<std::string>> grid;
    float offset[6] = {};
};

// Types 0, 1, 4, 9 and 0x101 (the chains); other types are kept with no strands
bool Parse(std::span<const uint8_t> file, std::vector<Entry>& out, std::string* error = nullptr);

// A collision shape (`collision_data_*.bin`, s_hit_data, M33 T2: analysis/202612130043-m33-costume-physics-collision/
// 202612130120 and 202612131020-analysis.md): entries of 0x20 bytes {name*, i32 slot, type, record*}. A joint tests
// the slots its P+0xC0 bytes name. `f` holds the record as floats; `bone` / `bone_b` the node names it points to
// (0x200/0x280/0x202: +0 and +0x38; 0x100: +0; the 48-byte family and 0x15/0x16: +0x28 when set).
struct Hit {
    std::string name, bone, bone_b, bone_c;  // 0x400-0x402: the three bones at +0, +8 and +0x10
    int slot = 0;
    uint32_t type = 0;
    std::vector<float> f;
};
bool ParseHits(std::span<const uint8_t> file, std::vector<Hit>& out, std::string* error = nullptr);

}
