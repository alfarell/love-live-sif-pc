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

// The particle forces (block +0x13E8 on, +0x13EC count, +0x13F0 slots; M24 T3 part 3, nine classes per particle).
// The skill effects use slots 0, 1, 2, 4, 6 and 7; spin (3), homing (5) and slot 8 are not ported.
struct Forces {
    std::vector<int> slots;  // empty = no forces
    std::array<Record, 3> speed;  // 0: +0x1234 factor f, +0x124C add a, +0x1264 extra e: speed x (f (1 + e))^dt + a dt
    std::array<float, 3> gravity_dir{};  // 1: +0x1280 …
    Record gravity;                      // 1: +0x128C (curve 0x118 gravity_force)
    bool gravity_offset = false;         // 1: bit 0 of +0x127D: a growing displacement instead of bending the velocity
    std::array<float, 3> wind_dir{};     // 2: +0x12A8 …
    float wind = 0;                      // 2: +0x12B4 (curve 0x119 wind_force)
    uint32_t plane_flags = 0;            // 4: +0x12FC (0x400 the particle ends at the hit)
    std::array<float, 3> plane_point{}, plane_angles{};  // 4: +0x1300 …, +0x130C … degrees
    float bounce = 0, friction = 0;      // 4: +0x1318, +0x131C
    std::array<float, 3> quake_axis{};   // 6: +0x1354 …
    bool quake_spread = false;           // 6: bit 0 of +0x1351: the jump is spread over the next period
    float quake_period = 0;              // 6: +0x1360, frames
    Record quake;                        // 6: +0x1364 (curve 0x11D quakeforce)
    std::array<float, 3> wander_axis{};  // 7: +0x1380 …
    float wander_period = 0;             // 7: +0x138C, frames
    Record wander;                       // 7: +0x1390 (curve 0x11F randforce)
    bool Has(int slot) const;
};

struct Emitter {
    std::string name;   // Shift-JIS as stored
    int depth = 0;      // 1 = under the root; deeper = under another node (a child emitter)
    int kind = 0;       // +0x464: 3 a quad (most), 5 a model
    int space = 0;      // +0x460: 0 3D, 1 / 2 2D (x, y only; the Frame effects)
    int shape = 0;      // +0x17C: 0 point, 1 ring, 2 sphere, 3 box, 4 cylinder, 5 rectangle, 6 model, 7 arc steps,
                        // 8 preset directions, 9 line, 10 line steps (M24 T3 part 4)
    int axis = 0;       // +0x180: the flat shapes' plane (0 YZ, 1 XZ, 2 XY) / the line's axis (0 X, 1 Y, 2 Z)
    float radius = 0;   // +0x184: ring radius / line length
    std::array<float, 3> box{};  // +0x188 / +0x18C / +0x190 (+0x18C is also the cylinder's length)
    std::array<float, 2> angles{0, 360}, latitude{0, 180};  // +0x194 / +0x198, +0x19C / +0x1A0: degrees
    float fill = 0;     // +0x1A4, % left empty inside (a hollow ring, sphere or box)
    float pivot = 0.5f; // +0x26C: the line's pivot
    Record duration, delay, interval, count, pause;  // +0xB0, +0xC8, +0xE0, +0xF8, +0x110 (frames; duration 0 = until stopped)
    Record cone;                                     // +0x154: the start direction's tilt from +Y, degrees
    Record life, speed, radial;                      // +0x448 (frames), +0x1590, +0x15A8 (away from the centre)
    Record width, height, scale;  // +0x1514, +0x152C, +0x155C: the quad is width x scale by height x scale (curves
                                  // 0x101, 0x102, 0x100 replace the value)
    std::array<Record, 3> rotation, spin;            // +0x143C / +0x1454 / +0x146C degrees; +0x1484 / +0x149C / +0x14B4
    Forces forces;
    // The node's transform (block +0x27C, read by FUN_004D1D90 into the emitter's matrix): position records +0x27C /
    // +0x294 / +0x2AC, rotation (degrees) +0x2C4 / +0x2DC / +0x2F4, scale +0x30C / +0x324 / +0x33C; +0x38C enables
    // them (bit 0 position, bit 1 rotation, bit 2 scale)
    std::array<Record, 3> node_position, node_rotation, node_scale;
    uint32_t node_flags = 0;
    int texture = -1;   // the first enabled texture layer's reference (index into Effect::textures)
    int columns = 1, rows = 1, sheet_mode = 0, sheet_fps = 0;  // layer +0x14 / +0x18 / +0x1C / +0x20
    std::vector<int> frames;  // layer +0x2C count and +0x30 order (empty = every cell)
    std::array<int, 2> flip{};  // layer +0x50 / +0x54: 1 always, 2 at random
    int blend = 0;      // +0x588: the blend table row (eboot 0x92D180): 0 alpha, 1 opaque, 2 additive, 4 multiply …
    std::vector<Curve> curves;
    const Curve* Find(uint32_t target) const;
};

struct Effect {
    std::vector<Emitter> emitters;  // in file order (parents before their children)
    std::vector<std::string> textures, models;
};

bool Parse(std::span<const uint8_t> file, Effect& out, std::string* error = nullptr);

}  // namespace sif::efx
