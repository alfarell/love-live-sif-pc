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
};

// Types 0, 4 and 0x101 (the chains); other types are kept with no strands
bool Parse(std::span<const uint8_t> file, std::vector<Entry>& out, std::string* error = nullptr);

}
