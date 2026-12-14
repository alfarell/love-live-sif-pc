#include "engine/formats/dyns.h"

#include <algorithm>
#include <cctype>

#include "engine/formats/blbn.h"

namespace sif::dyns {

Params Merge(const Params& over, const Params& base) {
    Params out{};
    const auto f = [](const Params& p, size_t o) { return F(p, o); };
    const auto put = [&out](size_t o, float v) { std::memcpy(out.data() + o, &v, 4); };
    const auto u32 = [](const Params& p, size_t o) {
        uint32_t v;
        std::memcpy(&v, p.data() + o, 4);
        return v;
    };
    out[0] = int8_t(over[0]) >= 0 ? over[0] : base[0];
    out[1] = int8_t(over[1]) >= 0 ? over[1] : base[1];
    out[2] = over[2] != 0 ? over[2] : base[2];
    // floats: the own value unless it is a "not set" sentinel (below 0, -1, -10, or at the +-90 degree limits)
    for (size_t o = 0x04; o <= 0x28; o += 4) put(o, f(over, o) < 0 ? f(base, o) : f(over, o));
    put(0x2C, f(over, 0x2C) < -1.0f ? f(base, 0x2C) : f(over, 0x2C));
    for (size_t o : {size_t(0x30), size_t(0x34)}) put(o, f(over, o) < -10.0f ? f(base, o) : f(over, o));
    for (size_t o : {size_t(0x38), size_t(0x3C)}) put(o, f(over, o) < 0 ? f(base, o) : f(over, o));
    for (size_t o = 0x40; o <= 0x48; o += 4) put(o, -90.0f < f(over, o) ? f(over, o) : f(base, o));  // lower limits
    for (size_t o = 0x4C; o <= 0x60; o += 4) put(o, f(over, o) < 90.0f ? f(over, o) : f(base, o));   // upper, offsets
    const uint32_t flags64 = u32(over, 0x64) | u32(base, 0x64), flags68 = u32(over, 0x68) | u32(base, 0x68);
    std::memcpy(out.data() + 0x64, &flags64, 4);
    std::memcpy(out.data() + 0x68, &flags68, 4);
    for (size_t o : {size_t(0x6C), size_t(0x70)}) put(o, f(over, o) < 0 ? f(base, o) : f(over, o));
    for (size_t o = 0x80; o < 0x100; ++o) {  // flag bytes and the 64-entry mask: negative clears
        out[o] = int8_t(over[o]) < 0 || int8_t(base[o]) < 0 ? 0 : uint8_t(over[o] | base[o]);
    }
    return out;
}

bool Parse(std::span<const uint8_t> f, std::vector<Entry>& out, std::string* error) {
    out.clear();
    std::vector<blbn::Symbol> symbols;
    if (!blbn::Parse(f, symbols, error)) return false;
    const blbn::Symbol* root = blbn::Find(symbols, "s_dynamics_data");
    if (!root || root->data.size() < 12) {
        if (error) *error = "no s_dynamics_data";
        return false;
    }
    bool ok = true;
    const auto at = [&](uint64_t o, size_t n) -> const uint8_t* {
        if (o + n > f.size()) ok = false;
        return ok ? f.data() + o : nullptr;
    };
    const auto u64 = [&](uint64_t o) {
        uint64_t v = 0;
        if (const uint8_t* p = at(o, 8)) std::memcpy(&v, p, 8);
        return v;
    };
    const auto u32 = [&](uint64_t o) { return uint32_t(u64(o) & 0xFFFFFFFF); };
    const auto str = [&](uint64_t o) {
        std::string s;
        while (const uint8_t* p = at(o++, 1)) {
            if (!*p) break;
            s += char(*p);
        }
        return s;
    };
    const auto params = [&](uint64_t o) {
        Params p{};
        if (const uint8_t* q = at(o, p.size())) std::memcpy(p.data(), q, p.size());
        return p;
    };
    // a strand at `s` ({joints*, count, P}) under the merged block `base` (nullptr: its own P stands)
    const auto strand = [&](uint64_t s, const Params* base) {
        const Params own = params(s + 0xC), sp = base ? Merge(own, *base) : own;
        std::vector<Joint> joints(u32(s + 8));
        const uint64_t list = u64(s);
        for (size_t j = 0; j < joints.size() && ok; ++j) {
            const uint64_t r = list + 0x108 * j;
            joints[j] = {str(u64(r)), Merge(params(r + 8), sp)};
        }
        return joints;
    };
    uint64_t list = 0;
    std::memcpy(&list, root->data.data(), 8);
    uint32_t count = 0;
    std::memcpy(&count, root->data.data() + 8, 4);
    for (uint32_t i = 0; i < count && ok; ++i) {
        const uint64_t e = u64(list + 8 * uint64_t(i));
        Entry entry;
        const uint32_t word = u32(e);
        entry.type = word & 0xFFFFFF;
        entry.flags = word >> 24;
        entry.name = str(u64(e + 8));
        if (entry.type == 0) {
            entry.strands.push_back(strand(e + 0x10, nullptr));
        } else if (entry.type == 1 || entry.type == 4 || entry.type == 9 || entry.type == 0x101) {
            // 1 and 4 share their builder (FUN_000584C0); 9 is repacked into 0x101's (FUN_00058DF0 -> FUN_00058870)
            // shortcut: type 9's three bones and angle (+0x148 ... +0x168, FUN_0005B1C0) are not used
            const Params group = params(e + 0x1C);
            const uint64_t records = u64(e + 0x10);
            for (uint32_t k = 0, n = u32(e + 0x18); k < n && ok; ++k) entry.strands.push_back(strand(records + 0x110 * k, &group));
        } else if (entry.type == 7) {  // FUN_0005DBB0: +0x10 rows {names*, u32 count}, +0x1C slot, +0x26/+0x27 rows, columns
            entry.slot = int(u32(e + 0x1C));
            const uint64_t rows = u64(e + 0x10);
            for (uint32_t r = 0, n = uint32_t(u64(e + 0x26) & 0xFF); r < n && ok; ++r) {
                std::vector<std::string> row(u32(rows + 16ull * r + 8) & 0xFF);
                for (size_t c = 0; c < row.size() && ok; ++c) {
                    const uint64_t name = u64(u64(rows + 16ull * r) + 8 * c);
                    if (name) row[c] = str(name);  // 0: an empty cell
                }
                entry.grid.push_back(std::move(row));
            }
            for (int k = 0; k < 6; ++k) {
                const uint32_t w = u32(e + (k < 3 ? 0x3C : 0x48 - 12) + 4ull * k);
                std::memcpy(&entry.offset[k], &w, 4);
            }
        }  // shortcut: types 2, 3, 5, 6, 8, 0x201/0x202, 0xFF (mixes, ...) keep no strands until their builders are ported
        out.push_back(std::move(entry));
    }
    if (!ok && error) *error = "dynamics data out of range";
    return ok;
}

bool ParseHits(std::span<const uint8_t> f, std::vector<Hit>& out, std::string* error) {
    out.clear();
    std::vector<blbn::Symbol> symbols;
    if (!blbn::Parse(f, symbols, error)) return false;
    const blbn::Symbol* root = blbn::Find(symbols, "s_hit_data");
    if (!root || root->data.size() < 12) {
        if (error) *error = "no s_hit_data";
        return false;
    }
    const auto u64 = [&](uint64_t o) {
        uint64_t v = 0;
        if (o + 8 <= f.size()) std::memcpy(&v, f.data() + o, 8);
        return v;
    };
    const auto str = [&](uint64_t o) {  // a node name, or "" when `o` is not a pointer to one
        std::string s;
        for (; o > 0 && o < f.size() && f[o] && s.size() < 64; ++o) s += char(f[o]);
        return o < f.size() && !f[o] && !s.empty() && (std::isalpha(uint8_t(s[0])) || s[0] == '_') ? s : std::string();
    };
    uint64_t list = 0;
    uint32_t count = 0;
    std::memcpy(&list, root->data.data(), 8);
    std::memcpy(&count, root->data.data() + 8, 4);
    if (list + 0x20ull * count > f.size()) {
        if (error) *error = "hit data out of range";
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        const uint64_t e = list + 0x20ull * i, rec = u64(e + 0x18);
        Hit h;
        h.name = str(u64(e));
        h.slot = int32_t(uint32_t(u64(e + 8)));
        h.type = uint32_t(u64(e + 0x10));
        size_t size = 0;
        for (const blbn::Symbol& s : symbols) {
            if (s.data.data() == f.data() + rec) size = s.data.size();
        }
        h.f.resize(std::min<size_t>(size, f.size() - std::min<uint64_t>(rec, f.size())) / 4);
        if (!h.f.empty()) std::memcpy(h.f.data(), f.data() + rec, h.f.size() * 4);
        if (h.type == 0x200 || h.type == 0x280 || h.type == 0x202) {
            h.bone = str(u64(rec)), h.bone_b = str(u64(rec + 0x38));
        } else if (h.type == 0x100) {
            h.bone = str(u64(rec));
        } else if (h.type >= 0x400 && h.type <= 0x402) {
            h.bone = str(u64(rec)), h.bone_b = str(u64(rec + 8)), h.bone_c = str(u64(rec + 0x10));
        } else if (size >= 0x30 && h.type != 0x500) {
            h.bone = str(u64(rec + 0x28));
        }
        out.push_back(std::move(h));
    }
    return true;
}

}
