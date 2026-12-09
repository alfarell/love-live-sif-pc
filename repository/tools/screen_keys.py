"""Map the eboot's key-sound tables to their screens (M28 T1).

For every function that sets a key-sound table (calls FUN_0028AC40), find its class: the vtable that holds the
function or a function calling it (a run of >= 4 function pointers in the data), then every function reachable from
that vtable within --depth calls (skipping helpers with more than --shared callers). Over that set it reports:
  keys  the keys the screen asks for (FUN_0028ACC0 pressed, ~ = FUN_0028AD80 repeat, ENTER, BACK);
  cues  the sounds it plays in code (FUN_00229C30 with a constant, as seNNN = 23000 + NNN);
  known the names given with NAME=0xADDR for functions earlier analyses traced;
  msgs  message ids loaded with FUN_001C03F0 (game id - 5046 = the port's message number) and their English text;
  strs  the strings it refers to (layout part names).
Classes without a vtable fall back to the setter and its direct callers.

  py -3.14 -I -X utf8 screen_keys.py work/eboot.asm work/elf/eboot.elf --messages work/m11/messages_en.txt \
      Prepare=0x176620 TopMenu=0x1b94c0 ... > work/m28/screen_keys.txt

Pad bits (M28 T1): 0x1000 = L2, 0x2000 = R2 (the Task List's FUN_001041B0: 0x1000 toggles the mode, 0x2000 opens
the member box); 0x40 / 0x80 L1 / R1; 0x200 / 0x400 O / X; 0x800 SQ; 0x100 TRI (hypothesis); 0x2 OPTIONS.
"""
import argparse
import collections
import re
import struct

LINE = re.compile(r"^\s*([0-9a-f]+):\s*\t(\S+)\s*(.*?)\s*$")
EDI = re.compile(r"^\$0x([0-9a-f]+), %edi")
ESI = re.compile(r"^\$0x([0-9a-f]+), %esi")
REF = re.compile(r"# 0x([0-9a-f]+)")
DIRECT = re.compile(r"^0x([0-9a-f]+) <")
KEYS = {0x2: 'OPT', 0x1: 'k1', 0x100: 'TRI', 0x200: 'O', 0x400: 'X', 0x800: 'SQ', 0x40: 'L1', 0x1000: 'L2',
        0x4000: 'k4000', 0x80: 'R1', 0x2000: 'R2', 0x8000: 'k8000', 0x4: 'U', 0x10: 'D', 0x8: 'L', 0x20: 'R'}
MSG_BASE = 0x13B6  # game message id 0x13B6 + n = the port's message n (0x1683 = 717 "Change Language")


def string_at(elf, addr):
    o = addr + 0x4000  # file offset = address + 0x4000
    if o < 0 or o >= len(elf):
        return None
    e = elf.find(b'\0', o, o + 100)
    if e <= o + 3:
        return None
    try:
        t = elf[o:e].decode('utf-8')
    except UnicodeDecodeError:
        return None
    return t if all(c.isprintable() for c in t) and any(c.isalpha() for c in t) else None


def functions(asm, elf):
    """Per function start: calls (direct calls and tail jumps), keys, message ids, strings, cues, table setter."""
    funcs, cur, prev, edi, esi = {}, None, None, None, None
    with open(asm, encoding='utf-8', errors='replace') as f:
        for raw in f:
            m = LINE.match(raw)
            if not m:
                continue
            a, mn, ops = int(m.group(1), 16), m.group(2), m.group(3)
            if prev and prev[1] == 'pushq' and prev[2] == '%rbp' and mn == 'movq' and ops == '%rsp, %rbp':
                cur = funcs.setdefault(prev[0], {'calls': set(), 'keys': set(), 'msgs': [], 'strs': [], 'cues': [],
                                                 'table': False})
            prev = (a, mn, ops)
            if cur is None:
                continue
            o = ops.split(' #')[0]
            if mn == 'movl' and (e := EDI.match(o)):
                edi = int(e.group(1), 16)
            if mn == 'movl' and (e := ESI.match(o)):
                esi = int(e.group(1), 16)
            if (r := REF.search(ops)) and (s := string_at(elf, int(r.group(1), 16))) and s not in cur['strs']:
                cur['strs'].append(s)
            if mn not in ('callq', 'jmp', 'jmpq') or not (d := DIRECT.match(ops)):
                if mn == 'callq':
                    edi = esi = None
                continue
            t = int(d.group(1), 16)
            if mn == 'callq':
                if t == 0x1C03F0 and edi and MSG_BASE <= edi < 0x2000:
                    cur['msgs'].append(edi - MSG_BASE)
                elif t in (0x28ACC0, 0x28AD80):
                    cur['keys'].add(('~' if t == 0x28AD80 else '') + KEYS.get(esi, '?'))
                elif t == 0x28ADF0:
                    cur['keys'].add('ENTER')
                elif t == 0x28AE40:
                    cur['keys'].add('BACK')
                elif t == 0x229C30 and esi:
                    cur['cues'].append(f"se{esi - 23000:03d}")
                elif t == 0x28AC40:
                    cur['table'] = True
                edi = esi = None
            cur['calls'].add(t)
    return funcs


def vtables(elf, starts):
    """Runs of >= 4 consecutive 8-byte function pointers: {vtable address: [functions]}."""
    out, run, q = {}, [], struct.Struct('<Q')
    for k in range(len(elf) // 8):
        v = q.unpack_from(elf, k * 8)[0]
        if v in starts:
            run.append(v)
            continue
        if len(run) >= 4:
            out[k * 8 - 8 * len(run) - 0x4000] = run
        run = []
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('asm')
    ap.add_argument('elf')
    ap.add_argument('--messages', help='message list: number<TAB>text per line (work/m11/messages_en.txt)')
    ap.add_argument('--depth', type=int, default=3)
    ap.add_argument('--shared', type=int, default=6, help='skip functions with more callers than this')
    ap.add_argument('known', nargs='*', help='NAME=0xADDR')
    a = ap.parse_args()

    elf = open(a.elf, 'rb').read()
    msg = {}
    if a.messages:
        for line in open(a.messages, encoding='utf-8'):
            p = line.rstrip('\n').split('\t', 1)
            if len(p) == 2 and p[0].isdigit():
                msg[int(p[0])] = p[1]
    known = {int(addr, 16): name for name, addr in (k.split('=', 1) for k in a.known)}

    F = functions(a.asm, elf)
    callers = collections.Counter(t for f in F.values() for t in f['calls'])
    vts = vtables(elf, set(F))
    vt_of = collections.defaultdict(set)
    for v, fs in vts.items():
        for f in fs:
            vt_of[f].add(v)

    def reach(roots):
        seen, frontier = set(roots), list(roots)
        for _ in range(a.depth):
            frontier = [t for f in frontier for t in F.get(f, {}).get('calls', ())
                        if t in F and t not in seen and callers[t] <= a.shared and not seen.add(t)]
        return seen

    for s in sorted(f for f, d in F.items() if d['table']):
        holders = {s} | {f for f, d in F.items() if s in d['calls']}
        mine = set().union(*(vt_of[h] for h in holders))
        roots = set().union(*(vts[v] for v in mine)) if mine else holders
        fs = reach({r for r in roots if callers[r] <= a.shared} | {s})
        msgs = list(dict.fromkeys(m for f in sorted(fs) for m in F[f]['msgs']))
        strs = list(dict.fromkeys(x for f in sorted(fs) for x in F[f]['strs']))
        print(f"0x{s:x}\tvtable {','.join(hex(v) for v in sorted(mine)) or '-'}\t{len(fs)} functions")
        print(f"   keys: {' '.join(sorted(set().union(*(F[f]['keys'] for f in fs))))}")
        print(f"   cues: {' '.join(sorted({c for f in fs for c in F[f]['cues']}))}")
        if kn := sorted({known[f] for f in fs if f in known}):
            print(f"   known: {', '.join(kn)}")
        print(f"   msgs: {' | '.join(f'{m}:{msg.get(m, chr(63))[:30]}' for m in msgs[:8])}")
        print(f"   strs: {' | '.join(strs[:12])[:260]}")


if __name__ == '__main__':
    main()
