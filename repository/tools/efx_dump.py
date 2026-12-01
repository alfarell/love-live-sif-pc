"""List SIF effect files (`effect/ef.pac`, `ef2.pac`: `.efxa` archives holding one `efx` payload, magic 01 02 08 05,
plus their own btx textures and BMAR models). Layout traced in the eboot (M23 T3, docs/formats/efx.md):
  +0x00 u32 magic (big-endian 0x01020805), +0x08 u32 total size, then from +0x10 the root node:
  node = block (root 0x1C0 bytes, type 1 0x1880, type 3 0x2C0; the type byte is the block's first byte), then the
  block's +0xA8 curve count of curves (0x40-byte header, u32 key count at +0x30, 16-byte keys), then its +0xAC
  sub-node count of nodes (FUN_004CD5B0 / FUN_004CD990); after the root: u32 textures, u32 models, 0x48 more bytes,
  then 0x230-byte references (u32 tag, a name from +4; FUN_0051EE70), the textures first.
Usage: py -3.14 -I efx_dump.py <game_root> [NAME ...] [--check]
  NAME: effect names (ef_032_flowershower); none lists every effect in one line each. --check walks all payloads
  and reports any whose walk does not end at its size.
"""
import os
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))  # -I drops the script folder from sys.path
from pac_list import parse_arc, unpack_cmp  # noqa: E402

MAGIC = b"\x01\x02\x08\x05"
BLOCK = {"root": 0x1C0, 1: 0x1880, 3: 0x2C0}
PACS = ["effect/ef.pac", "effect/ef2.pac"]
# Curve targets (M23 T3 part 2): a curve's u32 at header +0x0C is (group << 8) | index. FUN_00508DA0 looks it up in
# the group pointers at eboot 0xC19060, each a window into one table of 0x30-byte property rows (name, defaults, range):
# group 0 the emitter over the effect's time, 1 each particle over its life, 2 UV, 3 colour, 4 the node's transform.
CURVE_NAMES = ('ejection angle ejectionscale scalecoef velcoef radiantcoef rotvelcoef scale width height depth velocityscale_x '
    'velocityscale_y velocityscale_z velocityscale rotationvelocity_x rotationvelocity_y rotationvelocity_z rotationvelocity modelanimprog ring_r0 ring_r1 ring_h0 ring_h1 '
    'ring_alpha0 ring_alpha1 ring_alpha2 scalebymovement rotationangle_x rotationangle_y rotationangle_z gravity_force wind_force spin_anglevelocity spinouter homing_force '
    'quakeforce quakeinterp randforce litintensity litrange litspotangle meltspread velocity_u velocity_v uvrotate uvrotatevelocity uofs '
    'vofs uscl vscl texextend0 texextendrnd alpha color color_r color_g color_b colorscale luminancescale '
    'interpcolor interpcolor_r interpcolor_g interpcolor_b hue_offset position rotation scale position_x position_y position_z rotation_x '
    'rotation_y rotation_z scale_x scale_y scale_z constraintanimprog ').split()
CURVE_GROUP_START = {0: 0, 1: 7, 2: 43, 3: 53, 4: 65}


def unpack(b: bytes) -> bytes:
    return unpack_cmp(b) if b[:4] == b"cmp\0" else b


def walk(b: bytes, path: str):
    b = unpack(b)
    for _tag, name, off, size, _h in parse_arc(b):
        q = unpack(b[off:off + size])
        if q[:4] == b"ARC\0":
            yield from walk(q, f"{path}/{name}")
        else:
            yield f"{path}/{name}", q


def node(f: bytes, o: int, kind, out: list, depth: int) -> int:
    block = o
    o += BLOCK[kind]
    curves, subs = struct.unpack_from("<ii", f, block + 0xA8)
    name = f[block + 0x28:block + 0x68].split(b"\0")[0].decode("cp932", "replace") if kind == 1 else ""
    out.append({"depth": depth, "type": kind, "at": block, "curves": curves, "subs": subs, "name": name})
    out[-1]["curve_list"] = []
    for _ in range(curves):
        target, keys = struct.unpack_from("<I", f, o + 0x0C)[0], struct.unpack_from("<i", f, o + 0x30)[0]
        # keys: u32 0xBEEF4444, f32 time (0-1), f32 value, u32 interpolation
        out[-1]["curve_list"].append((target, [struct.unpack_from("<4xffI", f, o + 0x40 + 16 * k) for k in range(keys)]))
        o += 0x40 + 16 * keys
    if kind == 1:
        # texture layers: 10 x 0x134 from +0x598 (u32 type, 0 = texture; i32 reference; u32 flags, bit 0 on; FUN_004C61D0)
        layers = [struct.unpack_from("<IiI", f, block + 0x598 + 0x134 * i) for i in range(10)]
        out[-1]["textures"] = [r for t, r, fl in layers if t == 0 and fl & 1 and r >= 0]
        # the first layer's UV sheet (FUN_004DD120 at 0x4DF2EC): columns +0x14, rows +0x18, mode +0x1C (0 random cell,
        # 1 over life, 2 loop at +0x20 frames per second, 3 once, 4 loop with random jumps), frames +0x2C (0 = all) with
        # an order table from +0x30; flips U / V +0x50 / +0x54 (1 always, 2 at random; FUN_004D1A80)
        lay = block + 0x598
        cols, rows, mode, fps = struct.unpack_from("<iiii", f, lay + 0x14)
        frames = struct.unpack_from("<i", f, lay + 0x2C)[0]
        flip = struct.unpack_from("<ii", f, lay + 0x50)
        out[-1]["sheet"] = (f"sheet {cols}x{rows} mode {mode}" + (f" {fps} fps" if mode in (2, 3, 4) else "")
                            + (f" frames {list(f[lay + 0x30:lay + 0x30 + frames])}" if frames > 0 else "")
                            + (f" flip {flip[0]}/{flip[1]}" if any(flip) else ""))
        out[-1]["draw"] = f[block + 0x470]  # 2 on 2,850 of 2,857 emitters: material flag +0x8C; 3: +0x8D (0x50A3A0)
        out[-1]["kind"] = struct.unpack_from("<i", f, block + 0x464)[0]   # 5: model particles
        out[-1]["shape"] = struct.unpack_from("<i", f, block + 0x17C)[0]  # 6: a model-shaped emitter
        # value records (f32 value, f32 random, ?, u32 flags: bit 0 random in % of the value, bit 1 min, bit 2 max;
        # f32 min, f32 max; FUN_004D7CF0's spawn): +0x448 life (frames), +0x143C/+0x1454/+0x146C start rotation x/y/z
        # (degrees), +0x1484/+0x149C/+0x14B4 rotation speed x/y/z
        def record(o):
            v, r, _x, fl = struct.unpack_from("<ffII", f, block + o)
            return f"{v:g}" + (f"±{r:g}{'%' if fl & 1 else ''}" if r else "")
        out[-1]["life"] = record(0x448)
        out[-1]["speed"] = record(0x1590)  # x the emitter's speed factor; clamped to [+0x15CC, +0x15D0] each frame
        # the emitter (FUN_004D74A0 / FUN_004D58C0): duration (0 = until stopped), delay, count per interval, interval
        # and pause in frames; rate = count / (interval + 1) per frame x the ejection curve
        out[-1]["emit"] = (f"duration {record(0xB0)}, delay {record(0xC8)}, {record(0xF8)} per {record(0xE0)}+1 frames, "
                           f"pause {record(0x110)}")
        # the shape (FUN_004D7CF0's switch): 0 point, 1 ring / disc (radius +0x184, angles +0x194..+0x198, plane
        # +0x180), 2 sphere, 3 box (+0x188 / +0x18C / +0x190, fill +0x1A4 %), 9 line (+0x184 along +0x180), 10 steps
        sx, sy, sz = struct.unpack_from("<3f", f, block + 0x188)
        radius, = struct.unpack_from("<f", f, block + 0x184)
        out[-1]["size"] = {3: f"box {sx:g} x {sy:g} x {sz:g}", 1: f"ring r {radius:g}", 9: f"line {radius:g}",
                           10: f"line {radius:g}"}.get(out[-1]["shape"], "")
        out[-1]["rotation"] = "/".join(record(o) for o in (0x143C, 0x1454, 0x146C))
    for _ in range(subs):
        t = f[o]
        if t not in BLOCK:
            raise ValueError(f"unknown node type {t} at {o:#x}")
        o = node(f, o, t, out, depth + 1)
    return o


def parse(f: bytes) -> dict:
    if f[:4] != MAGIC:
        raise ValueError("not an efx payload")
    nodes: list = []
    o = node(f, 0x10, "root", nodes, 0)
    textures, models = struct.unpack_from("<ii", f, o)
    o += 0x50
    refs = []
    for _ in range(textures + models):
        c = f[o:o + 0x230]
        refs.append(c[4:c.index(b"\0", 4)].decode("cp932", "replace"))
        o += 0x230
    return {"nodes": nodes, "textures": refs[:textures], "models": refs[textures:], "end": o,
            "size": struct.unpack_from("<I", f, 8)[0]}


def main() -> int:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")  # the emitter names are Japanese
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if not args:
        print(__doc__)
        return 2
    root, names = Path(args[0]), set(args[1:])
    bad = count = 0
    for pac in PACS:
        if not (root / pac).exists():
            continue
        for path, q in walk((root / pac).read_bytes(), pac):
            if q[:4] != MAGIC:
                continue
            name = path.rsplit("/", 1)[1]
            if names and name not in names:
                continue
            count += 1
            e = parse(q)
            if not (e["end"] == e["size"] == len(q)):
                bad += 1
                print(f"MISMATCH {path}: walk ends at {e['end']:#x}, size {e['size']:#x}, payload {len(q):#x}")
            if "--check" in sys.argv:
                continue
            emitters = [n for n in e["nodes"] if n["type"] == 1]
            print(f"{path}: {len(emitters)} emitters, {len(e['nodes']) - 1 - len(emitters)} groups; "
                  f"textures {e['textures']}; models {e['models']}")
            if names:
                for n in e["nodes"][1:]:
                    pad = "  " * n["depth"]
                    line = f"  {pad}type {n['type']} at {n['at']:#x}: {n['name']!r}"
                    if n["type"] == 1:
                        tex = [e["textures"][t] if t < len(e["textures"]) else t for t in n["textures"]]
                        line += (f", kind {n['kind']}, shape {n['shape']} {n['size']}, textures {tex} ({n['sheet']}, draw {n['draw']}), {n['emit']}, life {n['life']} frames, speed {n['speed']}, "
                                 f"start rotation {n['rotation']} deg")
                    print(line)
                    for target, keys in n["curve_list"]:
                        group, index = target >> 8, target & 0xFF
                        k = CURVE_GROUP_START.get(group, len(CURVE_NAMES)) + index
                        label = CURVE_NAMES[k] if k < len(CURVE_NAMES) else f"#{index}"
                        print(f"  {pad}  curve {target:#05x} (group {group}) {label}: "
                              + ", ".join(f"{t:.2f}:{v:.3f}" for t, v, _i in keys))
    print(f"{count} effects, {bad} mismatches")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
