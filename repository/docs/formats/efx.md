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
| +0x17C | emitter shape (3 most often, then 0, 9; 6 = model-shaped, model reference at +0x1BC) |
| +0x464 | particle kind (3 a quad, 2, 5 = model particle with its reference at +0x1614) |
| +0x598 + 0x134 × n (n < 10) | texture layers: u32 type (0 texture), i32 reference index, u32 flags (bit 0 on) |
| +0x11A0, +0x11A4 + 4n | the count and indices of the layers in use |
| +0x470 | draw mode (byte): 2 on 2,850 of 2,857 emitters (material +0x8C), 3 (+0x8D); its blend function is not traced |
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
| +0x110 | record: pause after a burst |
| +0x180 … +0x1B8 | shape parameters: plane / axis +0x180, radius or length +0x184, box size +0x188 / +0x18C / +0x190, angle range +0x194 / +0x198, latitude +0x19C / +0x1A0, fill +0x1A4 (%), steps +0x1B0, order +0x1B8 |
| +0x498 … +0x4A8 | rate by camera distance (on, near, near scale, far, far scale) |
| +0x1590 | record: start speed (× the emitter's speed factor); clamped each frame to [+0x15CC, +0x15D0] |
| +0x4D4 … | colour block; +0x4EC a record |
| +0x1438 | feature flags (bit 1 start rotation, bits 15-17 random sign per axis, bit 24 has a spin) |
| +0x143C / +0x1454 / +0x146C | records: start rotation x / y / z (degrees) |
| +0x1484 / +0x149C / +0x14B4 | records: spin x / y / z |

**A record** is 0x18 bytes:
- f32 value, f32 random, 4 bytes;
- u32 flags: bit 0 random in % of the value, bit 1 clamp to min, bit 2 clamp to max;
- f32 min, f32 max.

At spawn it is value + random × (−1…1), using the LCG seed × 0x343FD + 0x269EC3 (`FUN_004D7CF0`).

## Forces (partly)

- **Block +0x13E8** is a mask, **+0x13EC** a count, and **+0x13F0 …** the slot indices.
- **Each slot is a force** on the particle, run each frame (velocity += force × dt).
- **Not traced:** the force classes and their strengths.
  - *Hypothesis:* slots 0, 1, 2 are gravity, wind and spin, with the records at +0x14CC / +0x14E4 / +0x14FC as their strengths.

## Not decoded

- **The rest of the emitter block:** life, start speed and spread, the emitter's size, the UV-sheet division and frame rate, blend, the effect's length and loop. Its readers are `FUN_004DD120`, `FUN_004D7CF0` and `FUN_004D52B0`.
- **The key interpolation numbers.**
- **The group node's fields.**
