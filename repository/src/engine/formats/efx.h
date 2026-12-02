#pragma once
// SIF effects: the `efx` payload of effect/ef.pac's `.efxa` archives (spec docs/formats/efx.md, traced in M23 T3;
// tools/efx_dump.py walks all 330). Magic 01 02 08 05 (big-endian 0x01020805), u32 size at +8, the root node at +0x10:
// a node is a block (root 0x1C0, emitter 0x1880, group 0x2C0; a sub-node's first byte is its type), then the block's
// +0xA8 curves (0x40-byte header, target at +0x0C, key count at +0x30; 16-byte keys: tag, f32 time, f32 value, u32
// interpolation), then its +0xAC sub-nodes; after the tree u32 textures, u32 models, 0x48 bytes, and 0x230-byte
// references (name from +4) with the textures first.

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace sif::efx {

// A block record (0x18 bytes): value + random x (-1..1), the random as a % of the value if `percent`, clamped
struct Record {
    float value = 0, random = 0;
    bool percent = false, has_min = false, has_max = false;
    float min = 0, max = 0;
};

struct Key {
    float time = 0, value = 0;  // time 0-1 of the effect (group 0) or of the particle's life (groups 1-3)
};
// target = (group << 8) | index into the eboot's property table (tools/efx_dump.py CURVE_NAMES): 0x000 ejection,
// 0x100 particle scale, 0x101 width, 0x102 height, 0x117 rotationangle_z, 0x300 alpha, 0x301 color, 0x302-0x304
// color_r/g/b, 0x305 colorscale
struct Curve {
    uint32_t target = 0;
    std::vector<Key> keys;
    float At(float t) const;  // linear between keys (shortcut: the keys' interpolation types are not applied)
};

struct Emitter {
    std::string name;   // Shift-JIS as stored
    int depth = 0;      // 1 = under the root; deeper = under another node (a child emitter)
    int kind = 0;       // +0x464: 3 a quad (most), 5 a model
    int shape = 0;      // +0x17C: 0 point, 1 ring, 2 sphere, 3 box, 9 line, 10 steps …
    int axis = 0;       // +0x180: the ring's plane / the line's axis
    float radius = 0;   // +0x184: ring radius / line length
    std::array<float, 3> box{};  // +0x188 / +0x18C / +0x190
    float fill = 0;     // +0x1A4, % (a hollow ring or box)
    Record duration, delay, interval, count, pause;  // +0xB0, +0xC8, +0xE0, +0xF8, +0x110 (frames; duration 0 = until stopped)
    Record life, speed;                              // +0x448 (frames), +0x1590
    Record size;  // +0x128C, the particle's size (shortcut: the data fits, the spawn's use is not traced; T4 part 2)
    std::array<Record, 3> rotation, spin;            // +0x143C / +0x1454 / +0x146C degrees; +0x1484 / +0x149C / +0x14B4
    int texture = -1;   // the first enabled texture layer's reference (index into Effect::textures)
    int columns = 1, rows = 1, sheet_mode = 0, sheet_fps = 0;  // layer +0x14 / +0x18 / +0x1C / +0x20
    std::vector<int> frames;  // layer +0x2C count and +0x30 order (empty = every cell)
    std::array<int, 2> flip{};  // layer +0x50 / +0x54: 1 always, 2 at random
    int draw = 0;       // +0x470: 2 on almost all emitters (material +0x8C); its blend is not traced
    std::vector<Curve> curves;
    const Curve* Find(uint32_t target) const;
};

struct Effect {
    std::vector<Emitter> emitters;  // in file order (parents before their children)
    std::vector<std::string> textures, models;
};

bool Parse(std::span<const uint8_t> file, Effect& out, std::string* error = nullptr);

}  // namespace sif::efx
