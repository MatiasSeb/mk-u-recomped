// Allegrex interpreter for code the game writes to RAM at run time (Unchained
// builds its skinning loops with a small MIPS assembler at 0x0881A104). Everything
// else is translated ahead of time; as soon as execution leaves that code, the
// translated function or import takes over.
#include <stdio.h>
#include <stdlib.h>

#include "recomp.h"

#define RS ((w >> 21) & 31)
#define RT ((w >> 16) & 31)
#define RD ((w >> 11) & 31)
#define SA ((w >> 6) & 31)
#define SIMM ((uint32_t)(int32_t)(int16_t)w)
#define R c->r
#define SETR(n, v) do { uint32_t v_ = (v); if (n) R[n] = v_; } while (0)


static void bad(Ctx *c, uint32_t pc, uint32_t w) {
    fprintf(stderr, "interp: unsupported instruction %08X\n", w);
    recomp_trap(c, pc, "interpreter");
}

// One instruction without control flow.
static void step(Ctx *c, uint32_t pc, uint32_t w) {
    uint32_t a = R[RS] + SIMM;
    switch (w >> 26) {
    case 0x00:
        switch (w & 63) {
        case 0x00: SETR(RD, R[RT] << SA); return;
        case 0x02: SETR(RD, (w >> 21) & 1 && SA ? (R[RT] >> SA) | (R[RT] << (32 - SA)) : R[RT] >> SA); return;
        case 0x03: SETR(RD, (uint32_t)((int32_t)R[RT] >> SA)); return;
        case 0x04: SETR(RD, R[RT] << (R[RS] & 31)); return;
        case 0x06: {
            uint32_t s = R[RS] & 31;
            SETR(RD, SA & 1 && s ? (R[RT] >> s) | (R[RT] << (32 - s)) : R[RT] >> s);
            return;
        }
        case 0x07: SETR(RD, (uint32_t)((int32_t)R[RT] >> (R[RS] & 31))); return;
        case 0x0A: if (!R[RT]) SETR(RD, R[RS]); return;
        case 0x0B: if (R[RT]) SETR(RD, R[RS]); return;
        case 0x0F: return;  // sync
        case 0x10: SETR(RD, c->hi); return;
        case 0x11: c->hi = R[RS]; return;
        case 0x12: SETR(RD, c->lo); return;
        case 0x13: c->lo = R[RS]; return;
        case 0x16: SETR(RD, clz32(R[RS])); return;
        case 0x17: SETR(RD, clz32(~R[RS])); return;
        case 0x18: { int64_t p = (int64_t)(int32_t)R[RS] * (int32_t)R[RT]; c->lo = (uint32_t)p; c->hi = (uint32_t)((uint64_t)p >> 32); return; }
        case 0x19: { uint64_t p = (uint64_t)R[RS] * R[RT]; c->lo = (uint32_t)p; c->hi = (uint32_t)(p >> 32); return; }
        case 0x1A: do_div(c, (int32_t)R[RS], (int32_t)R[RT]); return;
        case 0x1B: do_divu(c, R[RS], R[RT]); return;
        case 0x1C: acc_add(c, (int64_t)(int32_t)R[RS] * (int32_t)R[RT]); return;
        case 0x1D: acc_add(c, (int64_t)((uint64_t)R[RS] * R[RT])); return;
        case 0x2E: acc_add(c, -((int64_t)(int32_t)R[RS] * (int32_t)R[RT])); return;
        case 0x2F: acc_add(c, -(int64_t)((uint64_t)R[RS] * R[RT])); return;
        case 0x20: case 0x21: SETR(RD, R[RS] + R[RT]); return;
        case 0x22: case 0x23: SETR(RD, R[RS] - R[RT]); return;
        case 0x24: SETR(RD, R[RS] & R[RT]); return;
        case 0x25: SETR(RD, R[RS] | R[RT]); return;
        case 0x26: SETR(RD, R[RS] ^ R[RT]); return;
        case 0x27: SETR(RD, ~(R[RS] | R[RT])); return;
        case 0x2A: SETR(RD, (int32_t)R[RS] < (int32_t)R[RT]); return;
        case 0x2B: SETR(RD, R[RS] < R[RT]); return;
        case 0x2C: SETR(RD, (int32_t)R[RS] > (int32_t)R[RT] ? R[RS] : R[RT]); return;
        case 0x2D: SETR(RD, (int32_t)R[RS] < (int32_t)R[RT] ? R[RS] : R[RT]); return;
        }
        bad(c, pc, w);
        return;
    case 0x08: case 0x09: SETR(RT, a); return;
    case 0x0A: SETR(RT, (int32_t)R[RS] < (int32_t)SIMM); return;
    case 0x0B: SETR(RT, R[RS] < SIMM); return;
    case 0x0C: SETR(RT, R[RS] & (w & 0xFFFF)); return;
    case 0x0D: SETR(RT, R[RS] | (w & 0xFFFF)); return;
    case 0x0E: SETR(RT, R[RS] ^ (w & 0xFFFF)); return;
    case 0x0F: SETR(RT, w << 16); return;
    case 0x11: {
        FReg *f = c->f;
        uint32_t fs = RD, ft = RT, fd = SA;
        switch (RS) {
        case 0x00: SETR(RT, f[fs].u); return;
        case 0x02: SETR(RT, fs == 31 ? c->fcr31 | (c->fcc << 23) : 0x3351u); return;
        case 0x04: f[fs].u = R[RT]; return;
        case 0x06: if (fs == 31) { c->fcr31 = R[RT] & ~(1u << 23); c->fcc = (R[RT] >> 23) & 1; } return;
        case 0x14: if ((w & 63) == 0x20) { f[fd].f = (float)f[fs].s; return; } break;
        case 0x10:
            switch (w & 63) {
            case 0: f[fd].f = f[fs].f + f[ft].f; return;
            case 1: f[fd].f = f[fs].f - f[ft].f; return;
            case 2: f[fd].f = f[fs].f * f[ft].f; return;
            case 3: f[fd].f = f[fs].f / f[ft].f; return;
            case 4: f[fd].f = sqrtf(f[fs].f); return;
            case 5: f[fd].f = fabsf(f[fs].f); return;
            case 6: f[fd].u = f[fs].u; return;
            case 7: f[fd].u = f[fs].u ^ 0x80000000u; return;
            case 12: case 13: case 14: case 15: f[fd].s = f2i(f[fs].f, (int)(w & 3)); return;
            case 0x24: f[fd].s = f2i(f[fs].f, (int)(c->fcr31 & 3)); return;
            }
            if ((w & 0x30) == 0x30) { c->fcc = (uint32_t)fcmp(f[fs].f, f[ft].f, (int)(w & 7)); return; }
        }
        bad(c, pc, w);
        return;
    }
    case 0x1C:
        if ((w & 63) == 0x24) { SETR(RT, c->ic); return; }
        if ((w & 63) == 0x26) { c->ic = R[RT]; return; }
        bad(c, pc, w);
        return;
    case 0x1F:
        switch (w & 63) {
        case 0x00: SETR(RT, (R[RS] >> SA) & (uint32_t)((1ull << (RD + 1)) - 1)); return;
        case 0x04: {
            uint32_t m = (uint32_t)((1ull << (RD - SA + 1)) - 1) << SA;
            SETR(RT, (R[RT] & ~m) | ((R[RS] << SA) & m));
            return;
        }
        case 0x20:
            if (SA == 0x02) { SETR(RD, ((R[RT] & 0x00FF00FFu) << 8) | ((R[RT] >> 8) & 0x00FF00FFu)); return; }
            if (SA == 0x03) { SETR(RD, __builtin_bswap32(R[RT])); return; }
            if (SA == 0x14) { SETR(RD, bitrev32(R[RT])); return; }
            if (SA == 0x10) { SETR(RD, (uint32_t)(int8_t)R[RT]); return; }
            if (SA == 0x18) { SETR(RD, (uint32_t)(int16_t)R[RT]); return; }
        }
        bad(c, pc, w);
        return;
    case 0x20: SETR(RT, (uint32_t)(int8_t)mem_r8(a)); return;
    case 0x21: SETR(RT, (uint32_t)(int16_t)mem_r16(a)); return;
    case 0x22: SETR(RT, do_lwl(R[RT], a)); return;
    case 0x23: case 0x30: SETR(RT, mem_r32(a)); return;
    case 0x24: SETR(RT, mem_r8(a)); return;
    case 0x25: SETR(RT, mem_r16(a)); return;
    case 0x26: SETR(RT, do_lwr(R[RT], a)); return;
    case 0x28: mem_w8(a, (uint8_t)R[RT]); return;
    case 0x29: mem_w16(a, (uint16_t)R[RT]); return;
    case 0x2A: do_swl(R[RT], a); return;
    case 0x2B: mem_w32(a, R[RT]); return;
    case 0x2E: do_swr(R[RT], a); return;
    case 0x38: mem_w32(a, R[RT]); SETR(RT, 1); return;  // sc: one CPU, always succeeds
    case 0x2F: return;  // cache
    case 0x31: c->f[RT].u = mem_r32(a); return;
    case 0x39: mem_w32(a, c->f[RT].u); return;
    case 0x12: case 0x18: case 0x19: case 0x1B: case 0x32: case 0x34: case 0x35: case 0x36:
    case 0x37: case 0x3A: case 0x3C: case 0x3D: case 0x3E: case 0x3F:
        vfpu_exec(c, pc, w);
        return;
    }
    bad(c, pc, w);
}

// Runs from `pc` until the generated function returns to its caller.
void interp_run(Ctx *c, uint32_t pc) {
    const uint32_t stop = c->r[31];
    const uint32_t lo = pc & ~0xFFFFu, hi = lo + 0x20000u;  // the generated routine and its neighbours
    static int reported;
    if (!reported) {
        reported = 1;
        fprintf(stderr, "interp: first call to generated code at %08X (ra=%08X)\n", pc, stop);
    }
    for (;;) {
        if (pc == stop) return;
        if (pc < lo || pc >= hi) {  // back into translated code: it returns to $ra
            uint32_t ra = c->r[31];
            call_indirect(c, pc);
            pc = ra;
            continue;
        }
        uint32_t w = mem_r32(pc), op = w >> 26, next = pc + 4, target = pc + 4 + (SIMM << 2);
        int taken = -1, likely = 0;
        if (op == 0 && ((w & 63) == 8 || (w & 63) == 9)) {
            target = R[RS];
            if ((w & 63) == 9) SETR(RD, pc + 8);
            taken = 1;
        } else if (op == 2 || op == 3) {
            target = (next & 0xF0000000u) | ((w & 0x3FFFFFFu) << 2);
            if (op == 3) R[31] = pc + 8;
            taken = 1;
        } else if (op == 1) {
            taken = (RT & 1) ? (int32_t)R[RS] >= 0 : (int32_t)R[RS] < 0;
            likely = (RT & 2) != 0;
            if (RT & 16) R[31] = pc + 8;
        } else if ((op & 0x2C) == 4) {  // 4-7 and the likely forms 20-23
            likely = op >= 20;
            switch (op & 3) {
            case 0: taken = R[RS] == R[RT]; break;
            case 1: taken = R[RS] != R[RT]; break;
            case 2: taken = (int32_t)R[RS] <= 0; break;
            default: taken = (int32_t)R[RS] > 0; break;
            }
        } else if (op == 0x11 && RS == 8) {
            taken = (RT & 1) ? c->fcc != 0 : !c->fcc;
            likely = (RT & 2) != 0;
        } else if (op == 0x12 && RS == 8) {
            int cc = (int)(c->vfpu_ctrl[3] >> ((RT >> 2) & 7)) & 1;
            taken = (RT & 1) ? cc : !cc;
            likely = (RT & 2) != 0;
        }
        if (taken < 0) {
            step(c, pc, w);
            pc = next;
            continue;
        }
        if (taken || !likely) step(c, next, mem_r32(next));  // delay slot
        pc = taken ? target : pc + 8;
    }
}
