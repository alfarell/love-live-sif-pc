# Costume collision shapes (M33 T2): the s_hit_data table in each costume's dynamics pack (BLBN collision_data).
#   py -3.14 -I repository/tools/hit_dump.py GAME_DIR                  census over chr/c*/**/*.pac: shape types, sizes, slots
#   py -3.14 -I repository/tools/hit_dump.py GAME_DIR chr/c04/d010/d010.pac   one pack's shapes, with their records
# s_hit_data = {entries, count}; entry 0x20 bytes: +0 name, +8 slot (int32: the bit in a joint's 64-bit hit mask),
# +0x10 type, +0x18 record (eboot FUN_000546C0 builds one object per entry by type). Prints, writes nothing.
import struct, sys
from collections import Counter
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from pac_list import parse_arc, unpack_cmp


def leaves(b, path=""):
    if b[:4] == b"cmp\0":
        b = unpack_cmp(b)
    if b[:4] != b"ARC\0":
        yield path, b
        return
    for name, _n, off, size, _h in parse_arc(b):
        yield from leaves(b[off:off + size], path + "/" + str(name))


def symbols(f):  # BLBN: "SYM\0" records after a 12-byte header (as engine/formats/blbn.cpp)
    pos, out = 12, {}
    while pos + 36 <= len(f) and f[pos:pos + 4] == b"SYM\0":
        size = struct.unpack_from("<I", f, pos + 4)[0]
        data, name = struct.unpack_from("<QQ", f, pos + 12)
        out[f[name:f.index(b"\0", name)].decode()] = (data, struct.unpack_from("<I", f, pos + 32)[0])
        pos += 12 + size
    return out


def cstr(b, o):
    return b[o:b.index(b"\0", o)].decode(errors="replace")


def shapes(b):
    syms = symbols(b)
    if "s_hit_data" not in syms:
        return None
    sizes = {d: s for d, s in syms.values()}
    arr, cnt = struct.unpack_from("<QI", b, syms["s_hit_data"][0])
    for i in range(cnt):
        name, slot, typ, rec = struct.unpack_from("<Qi4xi4xQ", b, arr + 0x20 * i)
        yield (cstr(b, name) if name else ""), slot, typ, rec, sizes.get(rec, 0)


def record(b, rec, size):  # floats, with pointers to names shown as 'name'
    out = []
    for o in range(0, size - 3, 4):
        w = struct.unpack_from("<i", b, rec + o)[0]
        if o % 8 == 0 and o + 8 <= size:
            q = struct.unpack_from("<Q", b, rec + o)[0]
            if 0 < q < len(b) and q >> 32 == 0 and b[q:q + 1].isalpha() and b"\0" in b[q:q + 64]:
                out.append(f"+{o:x}:'{cstr(b, q)}'")
                continue
        f = struct.unpack_from("<f", b, rec + o)[0]
        out.append(f"+{o:x}:{f:.4g}" if w == 0 or abs(w) > 0x10000 else f"+{o:x}:i{w}")
    return " ".join(out)


def main():
    game = Path(sys.argv[1])
    if len(sys.argv) > 2:
        for path, b in leaves((game / sys.argv[2]).read_bytes()):
            if b.startswith(b"BLBN") and (s := shapes(b)) is not None:
                print("==", path)
                for name, slot, typ, rec, size in s:
                    print(f"{name:28s} slot {slot:2d} type {typ:#x} ({size} bytes)\n    {record(b, rec, size)}")
        return
    types, slots, files = Counter(), Counter(), 0
    for pac in sorted(game.glob("chr/c*/**/*.pac")):
        for _path, b in leaves(pac.read_bytes()):
            if not b.startswith(b"BLBN") or (s := shapes(b)) is None:
                continue
            files += 1
            for _name, slot, typ, _rec, size in s:
                types[(typ, size)] += 1
                slots[slot] += 1
    print("files", files)
    for (typ, size), n in sorted(types.items(), key=lambda kv: -kv[1]):
        print(f"type {typ:#x} ({size} bytes): {n}")
    print("slots", " ".join(f"{k}:{v}" for k, v in sorted(slots.items())))


if __name__ == "__main__":
    main()
