#include "engine/formats/efx.h"

#include <algorithm>
#include <cstring>

namespace sif::efx {
namespace {

template <class T> bool Get(std::span<const uint8_t> d, size_t off, T& v) {
    if (off + sizeof(T) > d.size()) return false;
    std::memcpy(&v, d.data() + off, sizeof(T));
    return true;
}

Record ReadRecord(std::span<const uint8_t> f, size_t at) {
    Record r;
    uint32_t flags = 0;
    Get(f, at, r.value), Get(f, at + 4, r.random), Get(f, at + 12, flags), Get(f, at + 16, r.min), Get(f, at + 20, r.max);
    r.percent = flags & 1, r.has_min = flags & 2, r.has_max = flags & 4;
    return r;
}

void ReadForces(std::span<const uint8_t> f, size_t block, Forces& out) {
    uint32_t on = 0, count = 0;
    Get(f, block + 0x13E8, on), Get(f, block + 0x13EC, count);
    for (uint32_t i = 0; on && i < count && i < 9; ++i) {
        uint32_t slot = 0;
        Get(f, block + 0x13F0 + 4 * i, slot);
        out.slots.push_back(int(slot));
    }
    for (size_t i = 0; i < 3; ++i) {
        out.speed[i] = ReadRecord(f, block + 0x1234 + 0x18 * i);
        Get(f, block + 0x1280 + 4 * i, out.gravity_dir[i]), Get(f, block + 0x12A8 + 4 * i, out.wind_dir[i]);
        Get(f, block + 0x1300 + 4 * i, out.plane_point[i]), Get(f, block + 0x130C + 4 * i, out.plane_angles[i]);
        Get(f, block + 0x1354 + 4 * i, out.quake_axis[i]), Get(f, block + 0x1380 + 4 * i, out.wander_axis[i]);
    }
    out.gravity = ReadRecord(f, block + 0x128C), out.quake = ReadRecord(f, block + 0x1364);
    out.wander = ReadRecord(f, block + 0x1390);
    uint8_t byte = 0;
    Get(f, block + 0x127D, byte), out.gravity_offset = byte & 1;
    Get(f, block + 0x1351, byte), out.quake_spread = byte & 1;
    Get(f, block + 0x12B4, out.wind), Get(f, block + 0x12FC, out.plane_flags);
    Get(f, block + 0x1318, out.bounce), Get(f, block + 0x131C, out.friction);
    Get(f, block + 0x1360, out.quake_period), Get(f, block + 0x138C, out.wander_period);
}

struct Reader {
    std::span<const uint8_t> f;
    Effect& out;
    bool Node(size_t& o, int type, int depth) {
        static constexpr size_t kRoot = 0x1C0, kEmitter = 0x1880, kGroup = 0x2C0;
        const size_t block = o, size = type == 0 ? kRoot : type == 1 ? kEmitter : kGroup;
        if (block + size > f.size()) return false;
        o += size;
        int32_t curves = 0, subs = 0;
        Get(f, block + 0xA8, curves), Get(f, block + 0xAC, subs);
        if (curves < 0 || subs < 0 || curves > 4096 || subs > 4096) return false;
        std::vector<Curve> list;
        for (int c = 0; c < curves; ++c) {
            Curve curve;
            int32_t keys = 0;
            if (!Get(f, o + 0x0C, curve.target) || !Get(f, o + 0x30, keys) || keys < 0 || o + 0x40 + 16 * size_t(keys) > f.size()) {
                return false;
            }
            for (int k = 0; k < keys; ++k) {
                Key key;
                Get(f, o + 0x40 + 16 * size_t(k) + 4, key.time), Get(f, o + 0x40 + 16 * size_t(k) + 8, key.value);
                curve.keys.push_back(key);
            }
            list.push_back(std::move(curve));
            o += 0x40 + 16 * size_t(keys);
        }
        if (type == 1) {
            Emitter e;
            const char* name = reinterpret_cast<const char*>(f.data() + block + 0x28);
            e.name.assign(name, strnlen(name, 0x40));
            e.depth = depth;
            Get(f, block + 0x464, e.kind), Get(f, block + 0x17C, e.shape), Get(f, block + 0x180, e.axis);
            Get(f, block + 0x184, e.radius), Get(f, block + 0x1A4, e.fill), Get(f, block + 0x460, e.space);
            Get(f, block + 0x194, e.angles[0]), Get(f, block + 0x198, e.angles[1]);
            Get(f, block + 0x19C, e.latitude[0]), Get(f, block + 0x1A0, e.latitude[1]), Get(f, block + 0x26C, e.pivot);
            for (size_t i = 0; i < 3; ++i) Get(f, block + 0x188 + 4 * i, e.box[i]);
            e.duration = ReadRecord(f, block + 0xB0), e.delay = ReadRecord(f, block + 0xC8);
            e.interval = ReadRecord(f, block + 0xE0), e.count = ReadRecord(f, block + 0xF8);
            e.pause = ReadRecord(f, block + 0x110);
            e.cone = ReadRecord(f, block + 0x154);
            e.life = ReadRecord(f, block + 0x448), e.speed = ReadRecord(f, block + 0x1590);
            e.radial = ReadRecord(f, block + 0x15A8);
            e.width = ReadRecord(f, block + 0x1514), e.height = ReadRecord(f, block + 0x152C);
            e.scale = ReadRecord(f, block + 0x155C);
            ReadForces(f, block, e.forces);
            for (size_t i = 0; i < 3; ++i) {
                e.node_position[i] = ReadRecord(f, block + 0x27C + 0x18 * i);
                e.node_rotation[i] = ReadRecord(f, block + 0x2C4 + 0x18 * i);
                e.node_scale[i] = ReadRecord(f, block + 0x30C + 0x18 * i);
            }
            Get(f, block + 0x38C, e.node_flags);
            for (size_t i = 0; i < 3; ++i) {
                e.rotation[i] = ReadRecord(f, block + 0x143C + 0x18 * i);
                e.spin[i] = ReadRecord(f, block + 0x1484 + 0x18 * i);
            }
            for (size_t layer = 0; layer < 10 && e.texture < 0; ++layer) {  // the first enabled texture layer
                const size_t l = block + 0x598 + 0x134 * layer;
                uint32_t kind = 0, flags = 0;
                int32_t ref = -1;
                Get(f, l, kind), Get(f, l + 4, ref), Get(f, l + 8, flags);
                if (kind != 0 || !(flags & 1) || ref < 0) continue;
                e.texture = ref;
                Get(f, l + 0x14, e.columns), Get(f, l + 0x18, e.rows), Get(f, l + 0x1C, e.sheet_mode), Get(f, l + 0x20, e.sheet_fps);
                int32_t frames = 0;
                Get(f, l + 0x2C, frames);
                for (int32_t i = 0; i < frames && i < 0x100; ++i) e.frames.push_back(int(f[l + 0x30 + size_t(i)]));
                Get(f, l + 0x50, e.flip[0]), Get(f, l + 0x54, e.flip[1]);
            }
            e.blend = f[block + 0x588];
            e.curves = std::move(list);
            out.emitters.push_back(std::move(e));
        }
        for (int s = 0; s < subs; ++s) {
            if (o >= f.size()) return false;
            const int t = f[o];
            if (t != 1 && t != 3) return false;
            if (!Node(o, t, depth + 1)) return false;
        }
        return true;
    }
};

}  // namespace

float Curve::At(float t) const {
    if (keys.empty()) return 0;
    if (t <= keys.front().time) return keys.front().value;
    for (size_t i = 1; i < keys.size(); ++i) {
        if (t <= keys[i].time) {
            const Key& a = keys[i - 1];
            const Key& b = keys[i];
            const float span = b.time - a.time;
            return span > 0 ? a.value + (b.value - a.value) * (t - a.time) / span : b.value;
        }
    }
    return keys.back().value;
}

bool Forces::Has(int slot) const { return std::find(slots.begin(), slots.end(), slot) != slots.end(); }

const Curve* Emitter::Find(uint32_t target) const {
    for (const Curve& c : curves) {
        if (c.target == target) return &c;
    }
    return nullptr;
}

bool Parse(std::span<const uint8_t> f, Effect& out, std::string* error) {
    out = {};
    const auto fail = [&](const char* what) {
        if (error) *error = what;
        return false;
    };
    if (f.size() < 0x10 || f[0] != 0x01 || f[1] != 0x02 || f[2] != 0x08 || f[3] != 0x05) return fail("not an efx payload");
    size_t o = 0x10;
    Reader reader{f, out};
    if (!reader.Node(o, 0, 0)) return fail("bad efx node");
    int32_t textures = 0, models = 0;
    if (!Get(f, o, textures) || !Get(f, o + 4, models) || textures < 0 || models < 0) return fail("bad efx references");
    o += 0x50;
    for (int i = 0; i < textures + models; ++i) {
        if (o + 0x230 > f.size()) return fail("efx references past the end");
        const char* name = reinterpret_cast<const char*>(f.data() + o + 4);
        (i < textures ? out.textures : out.models).emplace_back(name, strnlen(name, 0x200));
        o += 0x230;
    }
    uint32_t size = 0;
    Get(f, 8, size);
    if (o != f.size() || size != f.size()) return fail("efx walk does not end at its size");
    return true;
}

}  // namespace sif::efx
