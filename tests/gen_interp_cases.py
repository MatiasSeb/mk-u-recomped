"""Differential cases for runtime/interp.c: the same instructions, translated by recomp/emit.py.

Usage: python gen_interp_cases.py <out.c>. Deterministic (fixed seed). Fails if the emitter
supports an instruction that no case covers, so a new one cannot be forgotten in the interpreter.
"""
import os
import random
import re
import sys
from collections import Counter
from types import SimpleNamespace

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from recomp import emit, mips  # noqa: E402

rng = random.Random(1010203)
CODE = 0x09000000
# $gp (28) points into the memory window and is never written; $sp/$ra belong to the programs
WRITABLE = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25]
READABLE = WRITABLE + [28]
ALIGN = {"lh": 2, "lhu": 2, "sh": 2, "lw": 4, "sw": 4, "ll": 4, "sc": 4, "lwc1": 4, "swc1": 4}


def src():
    return rng.choice(READABLE)


def dst():
    return rng.choice(WRITABLE)


def enc_r(op, funct, rs=None, rt=None, rd=None, sa=0):
    pick = lambda v, f: f() if v is None else v
    return op << 26 | pick(rs, src) << 21 | pick(rt, src) << 16 | pick(rd, dst) << 11 | sa << 6 | funct


def templates():
    """name -> function returning one random encoding"""
    t = {}
    for funct, name in mips._SPECIAL.items():
        if name in ("jr", "jalr", "syscall", "break"):
            continue
        shift = name in ("sll", "srl", "sra")
        t[name] = lambda f=funct, s=shift: enc_r(0, f, rs=0 if s else None, sa=rng.randrange(32) if s else 0)
    t["rotr"] = lambda: enc_r(0, 2, rs=1, sa=rng.randrange(32))
    t["rotrv"] = lambda: enc_r(0, 6, sa=1)
    t["nop"] = lambda: 0
    for op, name in mips._PRIMARY.items():
        if name in mips.BRANCHES or name in ("j", "jal"):
            continue
        if op < 0x10:
            t[name] = lambda o=op: (o << 26 | src() << 21 | dst() << 16
                                    | rng.choice([0, 1, 0x7FFF, 0x8000, 0xFFFF, rng.randrange(65536)]))
        else:
            a = ALIGN.get(name, 1)
            t[name] = lambda o=op, a=a: o << 26 | 28 << 21 | dst() << 16 | (rng.randrange(-128, 124) // a * a & 0xFFFF)
    t["lwc1"] = lambda: 0x31 << 26 | 28 << 21 | rng.randrange(32) << 16 | (rng.randrange(-32, 31) * 4 & 0xFFFF)
    t["swc1"] = lambda: 0x39 << 26 | 28 << 21 | rng.randrange(32) << 16 | (rng.randrange(-32, 31) * 4 & 0xFFFF)

    def ext():
        pos = rng.randrange(32)
        return enc_r(0x1F, 0, rd=rng.randrange(32 - pos), sa=pos, rt=dst())

    def ins():
        pos = rng.randrange(32)
        return enc_r(0x1F, 4, rd=rng.randrange(pos, 32), sa=pos, rt=dst())

    t["ext"], t["ins"] = ext, ins
    for sa, name in ((2, "wsbh"), (3, "wsbw"), (0x10, "seb"), (0x14, "bitrev"), (0x18, "seh")):
        t[name] = lambda s=sa: enc_r(0x1F, 0x20, rs=0, sa=s)
    f = lambda: rng.randrange(32)
    for sub, name in ((0, "mfc1"), (4, "mtc1")):
        t[name] = lambda s=sub: 0x11 << 26 | s << 21 | dst() << 16 | f() << 11
    for sub, name in ((2, "cfc1"), (6, "ctc1")):
        t[name] = lambda s=sub: 0x11 << 26 | s << 21 | dst() << 16 | rng.choice([0, 31, 31]) << 11
    for fn in list(range(8)) + [12, 13, 14, 15, 0x24] + list(range(0x30, 0x40)):
        name = mips.decode(0, 0x11 << 26 | 16 << 21 | fn).op
        t[name] = lambda fn=fn: 0x11 << 26 | 16 << 21 | f() << 16 | f() << 11 | f() << 6 | fn
    t["cvt.s.w"] = lambda: 0x11 << 26 | 20 << 21 | f() << 11 | f() << 6 | 0x20
    t["mfic"] = lambda: 0x1C << 26 | dst() << 16 | 0x24
    t["mtic"] = lambda: 0x1C << 26 | dst() << 16 | 0x26
    return t


def check_coverage(t):
    for name, make in t.items():
        for _ in range(20):
            got = mips.decode(CODE, make()).op
            if got != name and (name, got) not in (("sll", "nop"),):
                sys.exit(f"template {name} encodes {got}")
    text = open(emit.__file__).read()
    simple = text[text.index("simple = {"):text.index("if op in simple")]
    missing = set(re.findall(r'^        "([\w.]+)": lambda', simple, re.M)) - set(t)
    if missing:
        sys.exit(f"no interpreter case for: {sorted(missing)}")


def program(t):
    """Straight code, forward branches and a counted loop that calls a leaf function.
    Returns (words, length of the main function, index of the jal)."""
    names = [n for n in t if n != "nop"]
    plain = lambda: t[rng.choice(names)]()
    out = []

    def forward():
        skip = rng.randrange(1, 6)  # instructions jumped over, after the delay slot
        off = skip + 1
        kind = rng.choice([4, 5, 6, 7, 20, 21, 22, 23, "ri", "bc1", "bv"])
        if kind == "ri":
            w = 1 << 26 | src() << 21 | rng.randrange(4) << 16 | off
        elif kind in ("bc1", "bv"):
            cc = rng.randrange(6) << 2 if kind == "bv" else 0
            w = (0x11 if kind == "bc1" else 0x12) << 26 | 8 << 21 | (cc | rng.randrange(4)) << 16 | off
        else:
            w = kind << 26 | src() << 21 | (0 if kind & 2 else src()) << 16 | off
        out.extend([w, plain()] + [plain() for _ in range(skip)])

    out += [0x27BDFFF0, 0xAFBF0000]                    # addiu sp,-16; sw ra,0(sp)
    out += [0x24100000 | rng.randrange(1, 5)]          # li s0,n
    top = len(out)
    for _ in range(rng.randrange(1, 4)):
        forward()
    call = len(out)
    out += [0, plain()]                                # jal leaf (patched by the caller)
    out += [0x2610FFFF]                                # addiu s0,-1
    out += [0x16000000 | (top - len(out) - 1) & 0xFFFF, plain()]  # bnez s0,top
    forward()
    out += [0x8FBF0000, 0x03E00008, 0x27BD0010]        # lw ra; jr ra; addiu sp,16
    main_len = len(out)
    out += [plain() for _ in range(4)] + [0x03E00008, plain()]
    return out, main_len, call


def main():
    t = templates()
    check_coverage(t)
    lines = ['#include "interp_cases.h"', ""]
    table, addr = [], CODE

    def add(name, words, funcs):
        nonlocal addr
        k = len(table)
        lines.append(f"static const uint32_t w{k}[] = {{{', '.join(f'{w:#010x}u' for w in words)}}};")
        lines.extend(funcs)
        table.append(f'    {{"{name}", {addr:#010x}u, {len(words)}, w{k}, f_{addr:08X}}},')
        addr += (len(words) * 4 + 63) & ~63

    for name, make in t.items():
        for _ in range(24):
            w = make()
            add(name, [w, 0x03E00008, 0],
                [f"static void f_{addr:08X}(Ctx *c) {{ {emit.body(mips.decode(addr, w))} }}"])
    for n in range(400):
        words, main_len, call = program(t)
        leaf = addr + 4 * main_len
        words[call] = 0x0C000000 | (leaf & 0x0FFFFFFF) >> 2
        insns = {addr + 4 * k: mips.decode(addr + 4 * k, w) for k, w in enumerate(words)}
        end = addr + 4 * len(words)
        p = SimpleNamespace(insns=insns, stubs={}, stub_index={}, func_starts={addr: "", leaf: ""},
                            jump_tables={}, internal_labels=set(), text_end=end)
        stats = Counter()
        body = [f"static void f_{addr:08X}(Ctx *c);", f"static void f_{leaf:08X}(Ctx *c);"]
        for start, size in ((addr, leaf - addr), (leaf, end - leaf)):
            code = emit.FunctionEmitter(p, start, size, stats).emit()
            body += ["static " + code[0]] + code[1:]
        if stats:
            sys.exit(f"program {n}: {dict(stats)}")
        add(f"program {n}", words, body)
    lines += ["const InterpCase g_cases[] = {"] + table + ["};", f"const unsigned g_case_count = {len(table)};", ""]
    with open(sys.argv[1], "w") as fh:
        fh.write("\n".join(lines))


main()
