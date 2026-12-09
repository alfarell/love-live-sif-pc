"""List the eboot's calls to a function, with the constant id passed in %esi and the calling function (M27 T1).

Reads an `objdump -d` listing of the decrypted eboot (work/eboot.asm; addresses = Ghidra's). For each `callq TARGET`
it walks back up to --back instructions in the same function for the last write to %esi / %rsi and reports:
  call address, function start, id (hex and decimal, or the instruction when it is not a constant).
A function start is a `pushq %rbp` followed by `movq %rsp, %rbp` (the eboot is clang code with frame pointers).

  py -3.14 -I sound_calls.py work/eboot.asm --target 0x229c30 [--cues work/sys_acb_cues.txt] > out.tsv
  py -3.14 -I sound_calls.py work/eboot.asm --object 0xe045a8      # which functions are called on that global
"""
import argparse
import re
import sys

LINE = re.compile(r"^\s*([0-9a-f]+):\s*\t(\S+)\s*(.*?)\s*$")
ESI_IMM = re.compile(r"^\$0x([0-9a-f]+), %(?:esi|rsi)$")


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        for raw in f:
            m = LINE.match(raw)
            if m:
                yield int(m.group(1), 16), m.group(2), m.group(3)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("asm")
    ap.add_argument("--target", help="call target, e.g. 0x229c30")
    ap.add_argument("--object", help="a global pointer; list the call targets that follow a load of it into %%rdi")
    ap.add_argument("--cues", help="cue list (id name per line) to name the ids")
    ap.add_argument("--back", type=int, default=40)
    ap.add_argument("--tables", metavar="ELF", help="list the screens' key-sound tables (needs work/elf/eboot.elf)")
    a = ap.parse_args()
    if not a.target and not a.object and not a.tables:
        ap.error("--target, --object or --tables")

    cues = {}
    if a.cues:
        with open(a.cues, encoding="utf-8") as f:
            for line in f:
                parts = line.split(None, 1)
                if len(parts) == 2 and parts[0].isdigit():
                    cues[int(parts[0])] = parts[1].strip().replace("lp5_se_", "se").replace("_master", "")
    if a.tables:
        tables(a.asm, a.tables, cues)
        return 0

    target = f"callq\t0x{int(a.target, 16):x} " if a.target else None
    obj = f"# 0x{int(a.object, 16):x} " if a.object else None
    window = []  # (addr, mnemonic, operands) since the function start
    func = 0
    prev = None
    rdi_obj = None  # address where %rdi was loaded from the object, in this function
    counts = {}
    for addr, mn, ops in read(a.asm):
        if prev and prev[1] == "pushq" and prev[2] == "%rbp" and mn == "movq" and ops == "%rsp, %rbp":
            func, window, rdi_obj = prev[0], [prev], None
        window.append((addr, mn, ops))
        prev = (addr, mn, ops)
        if obj and mn == "movq" and obj in ops + " " and ops.split("#")[0].strip().endswith("%rdi"):
            rdi_obj = addr
        if obj and mn == "callq" and rdi_obj is not None:
            t = ops.split()[0]
            counts[t] = counts.get(t, 0) + 1
            rdi_obj = None
        if target and mn == "callq" and f"callq\t{ops} ".startswith(target):
            value = "?"
            for b_addr, b_mn, b_ops in reversed(window[-a.back - 1:-1]):
                if b_mn == "callq":
                    break
                b_ops = b_ops.split(" #")[0].strip()  # drop objdump's "# imm = ..." comment
                if b_ops.endswith("%esi") or b_ops.endswith("%rsi") or b_ops.endswith("%sil"):
                    m = ESI_IMM.match(b_ops) if b_mn in ("movl", "orl") else None
                    if m:
                        n = int(m.group(1), 16)
                        value = f"0x{n:x}\t{n}\t{cues.get(n, '')}"
                        if b_mn == "orl":  # the low bit comes from an earlier setcc: id n or n + 1
                            value += f" | {cues.get(n + 1, n + 1)}"
                    else:
                        value = f"?\t\t{b_mn} {b_ops}"
                    break
            print(f"0x{addr:x}\t0x{func:x}\t{value}")
    for t, n in sorted(counts.items(), key=lambda kv: -kv[1]):
        print(f"{t}\t{n}")
    return 0


# --tables: the screens' key-sound tables. FUN_0028AC40(keys, table) copies a 16-entry table (two ymm loads of a
# rodata table onto the stack, sometimes patched by immediate stores) into the key object; FUN_0028AB80 sets the
# default (0x5FCBA0, decide 0x59DA, back 0x59DB). The entries by the copy order of FUN_0028AC40 (0x1000 = L2 and
# 0x2000 = R2, M28 T1):
SLOTS = ["OPTIONS 0x2", "0x1", "△? 0x100", "○ 0x200", "✕ 0x400", "□ 0x800", "L1 0x40", "L2 0x1000", "0x4000",
         "R1 0x80", "R2 0x2000", "0x8000", "Left/Right", "Up/Down", "decide", "back"]
YMM_LOAD = re.compile(r"^0x[0-9a-f]+\(%rip\), %ymm([01])\s+# 0x([0-9a-f]+) ")
YMM_STORE = re.compile(r"^%ymm([01]), -0x([0-9a-f]+)\(%rbp\)$")
RSI_LEA = re.compile(r"^-0x([0-9a-f]+)\(%rbp\), %rsi$")
IMM_STORE = re.compile(r"^\$0x([0-9a-f]+), -0x([0-9a-f]+)\(%rbp\)")
ABS_LOAD = re.compile(r"^\$0x([0-9a-f]+), %(r[a-z0-9]+)")
REG_STORE = re.compile(r"^%(r[a-z0-9]+), -0x([0-9a-f]+)\(%rbp\)")


def tables(asm, elf_path, cues):
    import struct
    elf = open(elf_path, "rb").read()
    print("call\tfunction\ttable\t" + "\t".join(SLOTS))
    func, window, prev = 0, [], None
    for addr, mn, ops in read(asm):
        if prev and prev[1] == "pushq" and prev[2] == "%rbp" and mn == "movq" and ops == "%rsp, %rbp":
            func, window = prev[0], [prev]
        window.append((addr, mn, ops))
        prev = (addr, mn, ops)
        if mn != "callq" or not ops.startswith("0x28ac40 "):
            continue
        loads, stores, patches, regs, base = {}, {}, {}, {}, None
        for _, w_mn, w_ops in window[-40:]:
            if w_mn == "vmovups" and (m := YMM_LOAD.match(w_ops)):
                loads[m.group(1)] = int(m.group(2), 16)
            elif w_mn == "vmovups" and (m := YMM_STORE.match(w_ops)):
                stores[m.group(1)] = -int(m.group(2), 16)
            elif w_mn == "leaq" and (m := RSI_LEA.match(w_ops)):
                base = -int(m.group(1), 16)
            elif w_mn == "movabsq" and (m := ABS_LOAD.match(w_ops)):
                regs[m.group(2)] = int(m.group(1), 16)
            elif w_mn in ("movl", "movq") and (m := IMM_STORE.match(w_ops)):
                v = int(m.group(1), 16)
                patches[-int(m.group(2), 16)] = v & 0xFFFFFFFF
                if w_mn == "movq":
                    patches[-int(m.group(2), 16) + 4] = v >> 32
            elif w_mn == "movq" and (m := REG_STORE.match(w_ops)) and m.group(1) in regs:
                v = regs[m.group(1)]
                patches[-int(m.group(2), 16)] = v & 0xFFFFFFFF
                patches[-int(m.group(2), 16) + 4] = v >> 32
        if base is None or set(loads) != {"0", "1"} or set(stores) != {"0", "1"}:
            print(f"0x{addr:x}	0x{func:x}	?")
            continue
        # the 64 bytes at the stack base: each ymm half where it was stored, then the immediate patches
        image = {}
        for r in "01":
            for k, v in enumerate(struct.unpack_from("<8I", elf, loads[r] + 0x4000)):  # file offset = address + 0x4000
                image[stores[r] + 4 * k] = v
        image.update(patches)
        entries = [image.get(base + 4 * k, 0) for k in range(16)]
        table = loads["0"] if stores["0"] == base else loads["1"]
        patched = any(0 <= o - base < 0x40 for o in patches)
        names = [f"{cues.get(v, hex(v))[:10]}" if v else "-" for v in entries]
        print(f"0x{addr:x}\t0x{func:x}\t0x{table:x}{'+' if patched else ''}\t"
              + "\t".join(names))


if __name__ == "__main__":
    sys.exit(main())
