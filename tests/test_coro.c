// runtime/coro.c with a small stand-in for the guest side of the proc scheduler: the
// f_*_orig functions below do what the translated originals do to the proc structure.
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>

#include "recomp.h"

#define CURRENT_PROC 0x08D92900u
#define PROC(n) (0x08E00000u + (n) * 0x100u)
#define TOP 140
#define CUR 144

#define RESUME f_089E0D3C
#define RESUME_COPIED f_089E0794
#define START f_089E0644
#define YIELD f_089E1024
#define YIELD_COPIED f_089E0A98
#define DIE f_089E0578
void RESUME(Ctx *), RESUME_COPIED(Ctx *), START(Ctx *), YIELD(Ctx *), YIELD_COPIED(Ctx *), DIE(Ctx *);
void f_089E0614(Ctx *), f_08A4BDE8(Ctx *);

uint8_t *g_mem;
static jmp_buf g_trap;
static int g_trapped, g_failures;
void recomp_trap(Ctx *c, uint32_t pc, const char *why) {
    (void)c; (void)pc; (void)why;
    g_trapped = 1;
    longjmp(g_trap, 1);
}

static RecompFunc g_body;  // what a fresh proc runs
static uint32_t cur(void) { return mem_r32(CURRENT_PROC); }

static void fresh_or_resume(Ctx *c) {
    uint32_t p = cur();
    if (mem_r32(p + CUR) == mem_r32(p + TOP)) {
        g_body(c);
        return;
    }
    for (int k = 0; k < 8; k++) c->r[16 + k] = mem_r32(p + 4 * k);
    coro_resume(c);
}
static void save(Ctx *c) {
    uint32_t p = cur();
    for (int k = 0; k < 8; k++) mem_w32(p + 4 * k, c->r[16 + k]);
    mem_w32(p + CUR, mem_r32(p + TOP) - 16);
}
static void reset(Ctx *c) { (void)c; mem_w32(cur() + CUR, mem_r32(cur() + TOP)); }
void f_089E0D3C_orig(Ctx *c) { fresh_or_resume(c); }
void f_089E0794_orig(Ctx *c) { fresh_or_resume(c); }
void f_089E0644_orig(Ctx *c) { g_body(c); }
void f_089E1024_orig(Ctx *c) { save(c); }
void f_089E0A98_orig(Ctx *c) { save(c); }
void f_089E0578_orig(Ctx *c) { reset(c); }
void f_089E0614_orig(Ctx *c) { reset(c); }
void f_089E0764_orig(Ctx *c) { reset(c); }
void f_089E0D08_orig(Ctx *c) { reset(c); }
void f_08A4BDE8_orig(Ctx *c) { c->r[2] = c->r[5]; }

#define CHECK(x) do { if (!(x)) { g_failures++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static void new_proc(int n) {
    mem_w32(PROC(n) + TOP, 0x1000);
    mem_w32(PROC(n) + CUR, 0x1000);
}
static void tick(Ctx *c, int n, RecompFunc f) {
    mem_w32(CURRENT_PROC, PROC(n));
    for (int k = 0; k < 8; k++) c->r[16 + k] = 0xDEAD0000u + k;  // the scheduler's own registers
    f(c);
}

static int g_trace[8], g_after_death;

// yields from three calls deep; the callers' frames must survive
static void deep(Ctx *c, int depth, RecompFunc yield) {
    volatile int local = depth * 100 + (int)(cur() >> 8 & 0xFF);
    c->r[16] = (uint32_t)local;
    if (depth) deep(c, depth - 1, yield);
    else yield(c);
    if (!depth) CHECK(c->r[16] == (uint32_t)local);  // restored on resume
    CHECK(local == depth * 100 + (int)(cur() >> 8 & 0xFF));
}
static void body_yields(Ctx *c) {
    int n = (int)(cur() >> 8 & 0xFF);
    for (int k = 0; k < 3; k++) {
        g_trace[n]++;
        deep(c, 3, YIELD);
    }
    g_trace[n] += 100;
    reset(c);
}
static void interleaved(void) {
    Ctx c = {0};
    g_body = body_yields;
    for (int n = 0; n < 4; n++) new_proc(n);
    for (int round = 0; round < 3; round++)
        for (int n = 0; n < 4; n++) {
            tick(&c, n, RESUME);
            CHECK(g_trace[n] == round + 1);
        }
    for (int n = 3; n >= 0; n--) {  // finishing order does not matter
        tick(&c, n, RESUME);
        CHECK(g_trace[n] == 103);
    }
    tick(&c, 0, RESUME);  // a finished proc starts over
    CHECK(g_trace[0] == 104);
}

static void body_copied(Ctx *c) { g_trace[5]++; deep(c, 1, YIELD_COPIED); g_trace[5] += 10; reset(c); }
static void copied_stack(void) {
    Ctx c = {0};
    g_body = body_copied;
    new_proc(5);
    tick(&c, 5, RESUME_COPIED);
    CHECK(g_trace[5] == 1);
    tick(&c, 5, RESUME_COPIED);
    CHECK(g_trace[5] == 11);
}

static void die_deep(Ctx *c, int depth) {
    if (depth) die_deep(c, depth - 1);
    else DIE(c);
    g_after_death++;
}
static void body_dies(Ctx *c) { die_deep(c, 5); }
static void body_becomes(Ctx *c) { f_089E0614(c); g_after_death++; }
static void leaving(void) {
    Ctx c = {0};
    new_proc(6);
    g_body = body_dies;
    tick(&c, 6, RESUME);
    tick(&c, 6, START);
    g_body = body_becomes;
    tick(&c, 6, RESUME);
    CHECK(g_after_death == 0);
}

// The scheduler calls a hook before each resume; it may kill the proc (its owner is gone).
static int g_hook_kills, g_hooks;
static void hook(Ctx *c) {
    g_hooks++;
    c->r[29] -= 16;
    if (g_hook_kills) {
        die_deep(c, 2);
        g_after_death++;
    }
    c->r[29] += 16;
}
void call_indirect(Ctx *c, uint32_t addr) { CHECK(addr == 0x1234); hook(c); }
static void hooks(void) {
    static Ctx c;
    c.r[29] = 0x9000;
    g_body = body_yields;
    new_proc(7);
    g_trace[7] = 0;
    for (g_hook_kills = 0; g_hook_kills < 2; g_hook_kills++) {
        mem_w32(CURRENT_PROC, PROC(7));
        int died = coro_hook(&c, 0x1234);
        CHECK(died == g_hook_kills);
        CHECK(c.r[29] == 0x9000);
        if (!died) tick(&c, 7, RESUME);  // leaves it waiting: killed next time with a live fiber
    }
    CHECK(g_hooks == 2 && g_trace[7] == 1);
    tick(&c, 7, RESUME);  // the address is reused by a new proc
    CHECK(g_trace[7] == 2);
}

static size_t private_bytes(void) {
    PROCESS_MEMORY_COUNTERS_EX m = {.cb = sizeof m};
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&m, sizeof m);
    return m.PrivateUsage;
}
static void body_once(Ctx *c) { YIELD(c); }
static void body_returns(Ctx *c) { reset(c); }
static void many(Ctx *c, RecompFunc body, int same_proc) {
    g_body = body;
    for (int k = 0; k < 1500; k++) {
        int n = same_proc ? 7 : 8 + k;  // a proc that ends must not count on its address being reused
        new_proc(n);
        tick(c, n, RESUME);
    }
}
static void no_leaks(void) {
    static const struct { RecompFunc body; int same_proc; } t[] = {
        {body_returns, 0}, {body_dies, 0}, {body_becomes, 0},
        {body_once, 1},  // killed from outside while it waits: freed when the address is reused
    };
    Ctx c = {0};
    many(&c, body_returns, 1);  // warm up the allocator
    for (unsigned k = 0; k < sizeof t / sizeof *t; k++) {
        size_t before = private_bytes();
        many(&c, t[k].body, t[k].same_proc);
        if (private_bytes() > before + (8u << 20)) {
            g_failures++;
            printf("FAIL no_leaks case %u: +%zu KB\n", k, (private_bytes() - before) >> 10);
        }
    }
}

static void body_longjmps(Ctx *c) {
    c->r[4] = 0x08B00000;
    c->r[5] = 7;
    f_08A4BDE8(c);
    g_after_death++;
}
static void mode_change(void) {
    static Ctx c;
    static volatile int jumps;
    jmp_buf *j = guest_jmpbuf(&c, 0x08B00000);
    c.r[2] = 0;
    (void)HOST_SETJMP(*j);
    if (jumps) CHECK(c.r[2] == 7);
    if (jumps == 50) return;
    jumps++;
    g_body = body_longjmps;
    new_proc(1);
    tick(&c, 1, RESUME);
    CHECK(!"longjmp returned");
}

#define TRAPS(expr) do { g_trapped = 0; if (!HOST_SETJMP(g_trap)) { expr; } CHECK(g_trapped); } while (0)
static void misuse(void) {
    static Ctx c;
    TRAPS(YIELD(&c));
    TRAPS(DIE(&c));
    new_proc(2);
    mem_w32(PROC(2) + CUR, 0x800);  // claims a saved stack that no fiber has
    TRAPS(tick(&c, 2, RESUME));
    c.r[4] = 0x08B00100;
    TRAPS(f_08A4BDE8(&c));
}

int main(void) {
    g_mem = calloc(1, GUEST_MEM_SIZE);
    if (!g_mem) return 2;
    interleaved();
    copied_stack();
    leaving();
    hooks();
    no_leaks();
    mode_change();
    misuse();
    CHECK(g_after_death == 0);
    printf(g_failures ? "%d FAILED\n" : "ok\n", g_failures);
    return g_failures != 0;
}
