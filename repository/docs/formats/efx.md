# SIF effects: `efx` (`.efxa`)

Status: the container is decoded (M23 T3, 2026-12-01). The loader was traced in the eboot, and all 330 payloads in `effect/ef.pac` and `effect/ef2.pac` walk to their exact size. The emitter block's fields (what each particle does) are **not decoded yet**.

**Reader:** `tools/efx_dump.py` (`--check` walks every payload).

## Where

- **`effect/ef.pac`:** 329 `ef_NNN_<name>.efxa` archives.
  - Each holds one `efx` payload named like the archive.
  - Some also hold their own `btx` textures and `BMAR` models, for example `ef_007_fountain`: `ef_00_suiteki`, `fountain`, `fountain_01`, `fountain_02`.
- **`effect/ef2.pac`** (and its `_en` / `_cn` / `_tw` copies): `ef_812_ff_text00`.
- **`effect/ef_common.pac`:** the shared textures (`.btx`), such as `ef_00_kira03_2x2_anm`, `pearl` and `music00`.
- **The engine's paths:** `effect/ef_common.pac`, `effect/ef.pac` and `effect/ef2.pac` (eboot strings `0x5FA443`-`0x5FA466`).

## Layout

Little-endian unless noted. The loader is `FUN_00421DF0`. It finds the payload in the archive, checks the magic, and calls the root's virtual +0x48, `FUN_004CE930`.

| Offset | Type | Field |
|---|---|---|
| 0x00 | u32 big-endian | magic `0x01020805` |
| 0x08 | u32 | total size |
| 0x10 | node | the root node |

### Node

A node is a fixed block, then its curves, then its sub-nodes (`FUN_004CD5B0`).

| Kind | Block size | Reader | Engine class |
|---|---|---|---|
| root | 0x1C0 | `FUN_004CE930` | vtable `0xC16088` |
| type 1, an **emitter** | 0x1880 | `FUN_004C4690` → `FUN_004C8E90` | vtable `0xC15F08` (object 0x1A68 bytes) |
| type 3, a group | 0x2C0 | `FUN_004C3500` | vtable `0xC15E68` (object 0x3C0 bytes) |

- **The type byte** is the first byte of a sub-node's block. The factory is `FUN_004CD990(…, type)`.
- **Inside every block:**
  - +0xA8 u32 is the curve count;
  - +0xAC u32 is the sub-node count;
  - in an emitter, +0x28 is its name in Shift-JIS, for example `きらきら#00`, `FlowerShower`, `ハート1`, `パール01`.
- **Curve:**
  - a 0x40-byte header; +0x0C u32 is a key that selects the property it drives;
  - +0x30 u32 is the key count;
  - then the keys, 16 bytes each.

### After the root's tree

| Size | Field |
|---|---|
| 4 | u32 texture count T |
| 4 | u32 model count M |
| 0x48 | zero in the files read |
| 0x230 × (T + M) | references (`FUN_0051EE70`): u32 tag (`0xBEEF5555` for a texture), the name from +4 (Shift-JIS, NUL-terminated), u32 at +0x20C, then 4 × u64. The textures come first, then the models |

## Which effects the live uses

- **Special Effect Shower and Frame** (skill kinds 36 / 37). `live_params.bin` has `s_skillEffectShower` (21 rows) and `s_skillEffectFrame` (58 rows).
  - Each row is 4 × i32: effect id, 9 for Shower or 12 for Frame, member (0 = any, 1-9 µ's, 11-19 Aqours), and a group mask (7 all, 1 µ's, 6 Aqours).
  - The id is the file's number.
  - **Shower:** 32 `flowershower`, 1 `snow`, 121, then 61-69 and 111-119 per µ's member.
  - **Frame:**
    - 123, 124;
    - 161-169 and 101-109 (`heartframe_<member>`), 221-229 per µ's member;
    - 171-179, 191-199, 231-239 per Aqours member;
    - 122, 240.
- **When a skill fires:** `FUN_000BBE40` (M23 T1 part 3) plays effect id = skill +0x60 | 0x10000000 through the stage effect player `FUN_0023A370`. The time is from the skill's value.
- **The 800s are the live's own effects:**
  - `ef_804_notes_perfect00`, `ef_805_ingame_long00`;
  - `ef_811_mike_ff00` and `ef_812`/`813_ff_text*` for the finale;
  - `ef_842`/`843_skill_effect0x`;
  - `ef_857_combo00`;
  - and others.

## Curves (M23 T3 part 2)

- **Header** (0x40 bytes): +0x00 tag `0xBEEF3333`, +0x0C the target key, +0x30 the key count.
- **Keys** (16 bytes): tag `0xBEEF4444`, f32 time (0-1), f32 value, u32 interpolation.
- **The target key** is (group << 8) | index into a window of one 78-row property table (`FUN_00508DA0`, group pointers at eboot `0xC19060`, rows of 0x30 bytes from `0xC190B0`):
  - group 0 starts at `ejection` (the emitter over the effect's time);
  - group 1 at `scale` (each particle over its life);
  - group 2 at `velocity_u` (UV);
  - group 3 at `alpha` (colour);
  - group 4 at `position` (the node's transform).
- **For example:**
  - 0x000 `ejection` (rate);
  - 0x100 particle `scale`;
  - 0x117 `rotationangle_z`;
  - 0x300 `alpha`;
  - 0x302-0x304 `color_r/g/b`;
  - 0x206 / 0x207 `uscl` / `vscl`.

## Emitter block (type 1), fields known

| Offset | Field |
|---|---|
| +0x28 | name (Shift-JIS) |
| +0x17C | emitter shape (M24 T3 part 4): 0 point, 1 ring / disc, 2 sphere, 3 box (1,762 emitters), 4 cylinder, 5 rectangle, 6 model (reference +0x1BC, mode +0x24C), 7 arc steps, 8 preset directions, 9 line (326), 10 line steps |
| +0x460 | 0 3D (the emitter's matrix applies), 1 / 2 2D (x, y only; the Frame effects 122-124 and the backgrounds) |
| +0x464 | particle kind (3 a quad, 2, 5 = model particle with its reference at +0x1614) |
| +0x598 + 0x134 × n (n < 10) | texture layers: u32 type (0 texture), i32 reference index, u32 flags (bit 0 on) |
| +0x11A0, +0x11A4 + 4n | the count and indices of the layers in use |
| +0x470 | draw queue (byte, material +0x40): 2 on 2,850 of 2,857 emitters (material +0x8C), 3 (+0x8D); picks the model renderer's sorted list (FUN_004EBDD0), not the blend |
| +0x588 | **blend mode** (byte, material +0x41; M24 T3): an index into the table at eboot 0x92D180 (FUN_0047B140, 24 bytes per mode: colour function, source, destination, then alpha); 0 alpha (2,310 emitters), 2 additive (491), 4 multiply (34), 5 (13), 1 opaque (7), 3 subtract (1), 11 screen (1) |
| layer +0x14 / +0x18 | UV sheet columns / rows |
| layer +0x1C | sheet mode: 0 random cell, 1 over life, 2 loop, 3 once, 4 loop with random jumps |
| layer +0x20 | sheet rate, frames per second |
| layer +0x2C / +0x30 | frame count (0 = all) / frame-to-cell byte table |
| layer +0x50 / +0x54 | flip U / V (1 always, 2 at random) |
| layer +0xD4 / +0xD8 | U / V scale |
| +0x448 | record: particle life in frames |
| +0xB0 | record: emitter duration in frames (0 = until stopped; block +0x04 flag 0x200: % of the parent's) |
| +0xC8 | record: start delay (flag 0x400: % of the parent's) |
| +0xE0 / +0xF8 | records: interval and count; rate = count / (interval + 1) per frame × the `ejection` curve |
| +0x110 | record: pause after each spawn, in frames; the next spawn is again a burst of ceil(rate) (`FUN_004D58C0`) |
| +0x154 | record: the cone's tilt in degrees around the emitter's +Y; the spin around +Y is random |
| +0x180 … +0x1B8 | shape parameters: plane / axis +0x180 (0 YZ / X, 1 XZ / Y, 2 XY / Z), radius or length +0x184, box size +0x188 / +0x18C / +0x190 (+0x18C is also the cylinder's length), angle range +0x194 / +0x198 (degrees), latitude +0x19C / +0x1A0 (polar angle from +Y, degrees), fill +0x1A4 (% left empty inside: radius × √(fill + (1 − fill) u), box edge ± 0.5 (fill + (1 − fill) u)), arc offset +0x1AC, steps +0x1B0, arc jitter +0x1B4, order +0x1B8 (0 in turn, 1 reversed, 2 / 3 ping-pong, 4 random) |
| +0x26C | the line shapes' pivot: position = length × (fill + (1 − fill) u − pivot); 0.8 on 175 emitters, 0.5 on 142 |
| +0x27C … +0x38C | the node's transform (M24 T4; `FUN_004D1D90` builds the emitter's matrix from it): position records +0x27C / +0x294 / +0x2AC, rotation in degrees +0x2C4 / +0x2DC / +0x2F4, scale +0x30C / +0x324 / +0x33C; +0x38C enables them (bit 0 position, bit 1 rotation, bit 2 scale). The spawn point and the start direction go through it. For example, `ef_161_kiraframe` puts its bars at y = ±450 display pixels, and `ef_001_snow` its layers 4 m up |
| +0x1514 / +0x152C / +0x1544 | records: the particle's width, height and depth (particle +0x1A0 / +0x1B8 / +0x1D0; curves 0x101-0x103 replace the value) |
| +0x155C | record: the particle's scale (particle +0x188; curve 0x100 replaces it). The quad is width × scale by height × scale: flowershower 0.2 × 0.3 × 0.3 m, the heart frame 300 × 300 pixels. (M23 took +0x128C for the size; it is gravity's strength.) |
| +0x498 … +0x4A8 | rate by camera distance (on, near, near scale, far, far scale) |
| +0x1590 | record: start speed along the cone direction (× the emitter's speed factor); clamped each frame to [+0x15CC, +0x15D0] |
| +0x15A8 | record: radial speed, away from the emitter's centre; added to the start velocity, whose length becomes the speed (snow, flowershower, the bd flowers) |
| +0x4D4 … | colour block; +0x4EC a record |
| +0x1438 | feature flags (bit 1 start rotation, bits 15-17 random sign per axis, bit 24 has a spin) |
| +0x143C / +0x1454 / +0x146C | records: start rotation x / y / z (degrees) |
| +0x1484 / +0x149C / +0x14B4 | records: spin x / y / z |

**A record** is 0x18 bytes:
- f32 value, f32 random, 4 bytes;
- u32 flags: bit 0 random in % of the value, bit 1 clamp to min, bit 2 clamp to max;
- f32 min, f32 max.

At spawn it is value + random × (−1…1), using the LCG seed × 0x343FD + 0x269EC3 (`FUN_004D7CF0`).

## Forces (M24 T3 part 3)

- **Block +0x13E8** turns forces on, **+0x13EC** is a count, and **+0x13F0 …** the slot indices.
- **Each slot is one of nine force classes** built into every particle (`FUN_004BDE10`). Its curve name is in brackets.
- **dt:** the particle's `+0x50` is in frames. Its `+0x54` is not traced (*hypothesis:* seconds).

| Slot | Force | Block fields |
|---|---|---|
| 0 | speed change: speed ×= (*f* × (1 + *e*))^dt, then += *a* × dt | records +0x1234 *f*, +0x124C *a*, +0x1264 *e* |
| 1 | gravity (`gravity_force`): bends the velocity (mode 0) or adds a growing displacement (mode 1) | direction +0x1280 … (normalised), record +0x128C, mode bit 0 of +0x127D |
| 2 | wind (`wind_force`): a constant drift, direction × strength × `+0x54` | direction +0x12A8 …, strength +0x12B4, mode +0x12B8 (1 / 2 use the scene's wind), bit 0 of +0x12A5 |
| 3 | spin (`spin_anglevelocity`, `spinouter`); motion not read | +0x12D0, record +0x12E4 |
| 4 | plane collision, after the move: bounce and friction | flags +0x12FC (0x400 end, 0x800 at the emitter, 0x1000 lay flat), point +0x1300 …, angles +0x130C … (degrees), bounce +0x1318, friction +0x131C |
| 5 | homing (`homing_force`); not read | +0x132C |
| 6 | quake (`quakeforce`, `quakeinterp`): every period, a random jump of strength / 60 × axis | axis +0x1354 …, interpolated bit 0 of +0x1351, period +0x1360 (frames), record +0x1364 |
| 7 | random force (`randforce`): a Catmull-Rom wander through random points of strength / 60 × axis, one per period | axis +0x1380 …, period +0x138C (frames), record +0x1390 |
| 8 | unused (the particle index modulo +0x13C8) | +0x13C8 |

The uses across all 2,857 emitters:
- 707 slot 7, 245 slot 0, 226 slot 1, 162 slot 2, 106 slot 4, 18 slot 6, 5 slot 3, 5 slot 5;
- 1,896 emitters have no force.

## Not decoded

- **The rest of the emitter block:** the curves behind the emitter's copies +0x504 / +0x508 / +0x528 (*hypothesis:* `velcoef`, `radiantcoef`, `angle`), shape 6's modes 1-3, shape 8's direction table, and the effect's length and loop. Its readers are `FUN_004DD120`, `FUN_004D7CF0` and `FUN_004D52B0`.
- **The key interpolation numbers.**
- **The group node's fields.**
