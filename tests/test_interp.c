// runtime/interp.c against the ahead-of-time translation of the same instructions, plus
// a few results written by hand (the two sides share recomp.h helpers) and the exits
// from generated code back into translated code.
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

#include "interp_cases.h"

#define WINDOW 0x08C00000u  // $gp; the cases touch +-128 bytes
#define STACK 0x08D00000u
#define RETURN_TO 0x08900000u
#define NATIVE_FN 0x08810000u

uint8_t *g_mem;
static jmp_buf g_trap;
static char g_trap_msg[128];
static int g_native_calls, g_failures;

void recomp_trap(Ctx *c, uint32_t pc, const char *why) {
    (void)c;
    snprintf(g_trap_msg, sizeof g_trap_msg, "trap at %08X: %s", pc, why);
    longjmp(g_trap, 1);
}
void call_indirect(Ctx *c, uint32_t addr) {
    if (addr != NATIVE_FN) recomp_trap(c, addr, "unexpected call");
    g_native_calls++;
    c->r[2] = c->r[4] * 2;
}
void hle_call(Ctx *c, uint32_t k) { (void)k; recomp_trap(c, 0, "hle"); }
void coro_resume(Ctx *c) { recomp_trap(c, 0, "coro"); }
void vfpu_exec(Ctx *c, uint32_t pc, uint32_t w) { c->v[0].u = c->v[0].u * 31 + (pc ^ w); }

static uint32_t rnd(void) {
    static uint32_t s = 2463534242u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return s;
}
static uint32_t rnd_value(void) {
    static const uint32_t edge[] = {0, 1, 2, 31, 32, 0x7FFF, 0x8000, 0xFFFF, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF,
                                    0x3F800000, 0xBF800000, 0x3F000000, 0x40200000, 0x7F800000, 0xFF800000,
                                    0x7FC00000, 0x4F000000, 0xCF000000, 0x4B7FFFFF, 0x00000001};
    uint32_t r = rnd();
    return r & 3 ? rnd() : edge[(r >> 8) % (sizeof edge / sizeof *edge)];
}

static void seed(Ctx *c, uint8_t *win) {
    memset(c, 0, sizeof *c);
    for (int k = 1; k < 32; k++) c->r[k] = rnd_value();
    for (int k = 0; k < 32; k++) c->f[k].u = rnd_value();
    c->hi = rnd_value();
    c->lo = rnd_value();
    c->fcc = rnd() & 1;
    c->fcr31 = rnd() & 3;
    c->vfpu_ctrl[3] = rnd() & 63;
    c->ic = rnd() & 1;
    c->r[28] = WINDOW + (rnd() & 3 ? 0 : rnd() & 3);  // sometimes unaligned, for lwl/lwr/swl/swr
    c->r[29] = STACK;
    c->r[31] = RETURN_TO;
    for (int k = 0; k < 512; k++) win[k] = (uint8_t)rnd();
}

// NaN payloads depend on operand order, which the C compiler is free to pick
static void canon(Ctx *c) {
    for (int k = 0; k < 32; k++)
        if (isnan(c->f[k].f)) c->f[k].u = 0x7FC00000;
}
static int same(const Ctx *a, const Ctx *b) {
    return !memcmp(a->r, b->r, sizeof a->r) && a->hi == b->hi && a->lo == b->lo && !memcmp(a->f, b->f, sizeof a->f) && a->fcr31 == b->fcr31 &&
           a->fcc == b->fcc && !memcmp(a->v, b->v, sizeof a->v) && a->ic == b->ic;
}

static void fail(const char *name, uint32_t w, const char *why) {
    if (g_failures++ < 40) printf("FAIL %s (%08X): %s\n", name, w, why);
}

static void differential(void) {
    for (unsigned k = 0; k < g_case_count; k++) {
        const InterpCase *t = &g_cases[k];
        int program = t->nwords > 3;
        for (uint32_t i = 0; i < t->nwords; i++) mem_w32(t->addr + 4 * i, t->words[i]);
        for (int round = 0; round < 48; round++) {
            Ctx a, b;
            uint8_t in[512], out[512], *win = host(WINDOW - 256);
            seed(&a, in);
            b = a;
            if (setjmp(g_trap)) {
                fail(t->name, t->words[0], g_trap_msg);
                break;
            }
            memcpy(win, in, 512);
            t->translated(&a);
            memcpy(out, win, 512);
            memcpy(win, in, 512);
            interp_run(&b, t->addr);
            canon(&a);
            canon(&b);
            if (!same(&a, &b) || memcmp(out, win, 512)) {
                fail(t->name, t->words[0], program ? "program state differs" : "state differs");
                break;
            }
        }
    }
    printf("%u differential cases\n", g_case_count);
}

static void run_words(Ctx *c, const uint32_t *w, int n) {
    uint32_t at = 0x09800000;
    for (int k = 0; k < n; k++) mem_w32(at + 4 * k, w[k]);
    c->r[31] = RETURN_TO;
    if (setjmp(g_trap)) {
        fail("handwritten", w[0], g_trap_msg);
        return;
    }
    interp_run(c, at);
}

// One instruction, rs = $a0, rt = $a1, result in $v0 (or $a1 for `in_a1`); values from the MIPS manual's definitions
static void by_hand(void) {
    static const struct { const char *name; uint32_t w, a0, a1, want; int in_a1; } t[] = {
        {"sra", 0x00051103, 0, 0x80000000, 0xF8000000, 0},      // sra v0,a1,4
        {"rotr", 0x00251202, 0, 0x12345678, 0x78123456, 0},     // rotr v0,a1,8
        {"slt", 0x0085102A, 0xFFFFFFFF, 1, 1, 0},
        {"sltu", 0x0085102B, 0xFFFFFFFF, 1, 0, 0},
        {"sltiu sign-extends", 0x2C85FFFF, 5, 0, 1, 1},         // sltiu a1,a0,-1
        {"lui", 0x3C058000, 0, 0, 0x80000000, 1},
        {"clz", 0x00801016, 0x00010000, 0, 15, 0},
        {"clo", 0x00801017, 0xFFF00000, 0, 12, 0},
        {"seb", 0x7C051420, 0, 0x00000180, 0xFFFFFF80, 0},
        {"seh", 0x7C051620, 0, 0x00018000, 0xFFFF8000, 0},
        {"wsbh", 0x7C0510A0, 0, 0x11223344, 0x22114433, 0},
        {"wsbw", 0x7C0510E0, 0, 0x11223344, 0x44332211, 0},
        {"bitrev", 0x7C051520, 0, 0x00000001, 0x80000000, 0},
        {"ext", 0x7C853900, 0x12345678, 0, 0x67, 1},            // ext a1,a0,4,8
        {"ins", 0x7C855904, 0x000000AB, 0xFFFFFFFF, 0xFFFFFABF, 1},  // ins a1,a0,4,8
        {"max", 0x0085102C, 0xFFFFFFFF, 1, 1, 0},
        {"min", 0x0085102D, 0xFFFFFFFF, 1, 0xFFFFFFFF, 0},
    };
    for (unsigned k = 0; k < sizeof t / sizeof *t; k++) {
        Ctx c = {0};
        c.r[4] = t[k].a0;
        c.r[5] = t[k].a1;
        run_words(&c, (uint32_t[]){t[k].w, 0x03E00008, 0}, 3);
        if (c.r[t[k].in_a1 ? 5 : 2] != t[k].want) fail(t[k].name, t[k].w, "wrong value");
    }
    // unaligned load of 0x44332211..: lwr a1,1(a0); lwl a1,4(a0)
    Ctx c = {0};
    c.r[4] = WINDOW;
    mem_w32(WINDOW, 0x44332211);
    mem_w32(WINDOW + 4, 0x88776655);
    run_words(&c, (uint32_t[]){0x98850001, 0x88850004, 0x03E00008, 0}, 4);
    if (c.r[5] != 0x55443322) fail("lwr/lwl", 0x98850001, "wrong value");
}

static void leaves_generated_code(void) {
    // jalr to translated code and back: li a0,21; jalr t9; nop; addiu v0,v0,1; jr s0 (saved ra)
    Ctx c = {0};
    c.r[25] = NATIVE_FN;
    g_native_calls = 0;
    run_words(&c, (uint32_t[]){0x03E08025, 0x24040015, 0x0320F809, 0, 0x24420001, 0x02000008, 0}, 7);
    if (g_native_calls != 1 || c.r[2] != 43) fail("jalr out", 0x0320F809, "wrong result");
    // tail jump: the translated function returns straight to our caller
    c = (Ctx){0};
    c.r[4] = 5;
    c.r[25] = NATIVE_FN;
    g_native_calls = 0;
    run_words(&c, (uint32_t[]){0x03200008, 0}, 2);
    if (g_native_calls != 1 || c.r[2] != 10) fail("tail jump out", 0x03200008, "wrong result");
    // an instruction nobody implements must stop, not be skipped
    if (!setjmp(g_trap)) {
        mem_w32(0x09800000, 0x4C000000);
        c.r[31] = RETURN_TO;
        interp_run(&c, 0x09800000);
        fail("unknown opcode", 0x4C000000, "did not trap");
    }
}

int main(void) {
    g_mem = calloc(1, GUEST_MEM_SIZE);
    if (!g_mem) return 2;
    by_hand();
    leaves_generated_code();
    differential();
    printf(g_failures ? "%d FAILED\n" : "ok\n", g_failures);
    return g_failures != 0;
}
