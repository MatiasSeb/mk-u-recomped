// Midway's "proc" scheduler (0x089E0644-0x089E1210 in ULUS-10102 1.03) is a hand-written
// coroutine system: a proc saves sp/ra and jumps back to the scheduler from any depth, and
// is later resumed in the middle of the function that yielded. Translated C cannot jump
// into the middle of a function, so every proc runs on a host fiber. The original code still
// does all the guest-side work (registers, guest stack, sleep times); only control flow is
// replaced. recomp/emit.py (COROUTINES) renames the originals to f_XXXXXXXX_orig.
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>

#include "recomp.h"

#ifndef _WIN32
#error "shortcut: Windows fibers only; use ucontext when another host is needed"
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#define CURRENT_PROC 0x08D92900u  // guest: pointer to the running proc
#define PROC_STACK_TOP 140
#define PROC_STACK_CUR 144

typedef struct Coro {
    uint32_t proc;
    void *fiber;
    RecompFunc entry;
    Ctx *c;
    int done;
    struct Coro *next;
} Coro;

static Coro *g_coros, *g_running;
static void *g_sched;  // fiber of the thread that runs the scheduler

typedef struct { uint32_t guest; jmp_buf host; } JumpBuf;
static JumpBuf g_jump[8];
static JumpBuf *g_pending_jump;
static jmp_buf *g_hook;  // set while the scheduler runs a proc's hook

static void drop(Coro *co) {
    for (Coro **l = &g_coros; *l; l = &(*l)->next)
        if (*l == co) {
            *l = co->next;
            break;
        }
    DeleteFiber(co->fiber);
    free(co);
}

static Coro *find(uint32_t proc) {
    for (Coro *co = g_coros; co; co = co->next)
        if (co->proc == proc) return co;
    return NULL;
}

static void to_sched(void) {
    g_running = NULL;
    SwitchToFiber(g_sched);
}

static void CALLBACK fiber_main(void *arg) {
    Coro *co = arg;
    co->entry(co->c);
    co->done = 1;
    to_sched();
}

// Scheduler side: run a proc until it yields or ends.
static void run(Coro *co) {
    g_running = co;
    SwitchToFiber(co->fiber);
    if (co->done) drop(co);
    if (g_pending_jump) {  // the proc called longjmp: finish it on the stack that called setjmp
        JumpBuf *j = g_pending_jump;
        g_pending_jump = NULL;
        longjmp(j->host, 1);
    }
}

static void start(Ctx *c, RecompFunc entry) {
    if (g_running) recomp_trap(c, c->r[31], "proc started from inside a proc");
    if (!IsThreadAFiber()) g_sched = ConvertThreadToFiber(NULL);
    uint32_t proc = mem_r32(CURRENT_PROC);
    // a proc killed from outside leaves its fiber behind until its memory is reused
    Coro *co = find(proc);
    if (co) drop(co);
    co = calloc(1, sizeof *co);
    co->proc = proc;
    co->entry = entry;
    co->c = c;
    // shortcut: one fiber per start; pool them if CreateFiber shows up in a profile
    co->fiber = CreateFiberEx(64 << 10, 1 << 20, 0, fiber_main, co);
    if (!co->fiber) recomp_trap(c, c->r[31], "CreateFiber failed");
    co->next = g_coros;
    g_coros = co;
    run(co);
}

// Replaces "jr saved_ra" at the end of the resume functions.
void coro_resume(Ctx *c) {
    Coro *co = find(mem_r32(CURRENT_PROC));
    if (!co) recomp_trap(c, c->r[31], "resuming a proc that has no fiber");
    run(co);
}

static int fresh(void) {  // nothing saved on the proc's stack
    uint32_t p = mem_r32(CURRENT_PROC);
    return (int32_t)(mem_r32(p + PROC_STACK_TOP) - mem_r32(p + PROC_STACK_CUR)) <= 0;
}

static void yield(Ctx *c, RecompFunc orig) {
    if (!g_running) recomp_trap(c, c->r[31], "yield outside a proc");
    orig(c);
    to_sched();
}

static void leave(Ctx *c, RecompFunc orig) {  // the proc's stack is abandoned
    Coro *co = g_running;
    if (!co) recomp_trap(c, c->r[31], "proc exit outside a proc");
    orig(c);
    co->done = 1;
    to_sched();
}

// The hook runs on the scheduler's stack, before the proc: there is no fiber to leave.
int coro_hook(Ctx *c, uint32_t hook) {
    jmp_buf j;
    uint32_t sp = c->r[29];
    g_hook = &j;
    int died = HOST_SETJMP(j);
    if (!died) call_indirect(c, hook);
    else c->r[29] = sp;
    g_hook = NULL;
    return died;
}

static void die(Ctx *c, RecompFunc orig) {
    if (g_running || !g_hook) {
        leave(c, orig);
        return;
    }
    orig(c);
    longjmp(*g_hook, 1);
}

#define ORIG(a) void f_##a##_orig(Ctx *c)
#define START(a) ORIG(a); void f_##a(Ctx *c) { start(c, f_##a##_orig); }
#define RESUME(a) ORIG(a); void f_##a(Ctx *c) { if (fresh()) start(c, f_##a##_orig); else f_##a##_orig(c); }
#define YIELD(a) ORIG(a); void f_##a(Ctx *c) { yield(c, f_##a##_orig); }
#define DIE(a) ORIG(a); void f_##a(Ctx *c) { die(c, f_##a##_orig); }
#define LEAVE(a) ORIG(a); void f_##a(Ctx *c) { leave(c, f_##a##_orig); }

START(089E0644)   // procs with no stack of their own: always start over
RESUME(089E0794)  // stack copied out to the proc
RESUME(089E0D3C)  // private stack
YIELD(089E0A98)
YIELD(089E1024)
DIE(089E0578)
LEAVE(089E0614)   // continue as another function
LEAVE(089E0764)
LEAVE(089E0D08)

// setjmp/longjmp: the host setjmp has to sit in the frame that calls it, see emit.py.
jmp_buf *guest_jmpbuf(Ctx *c, uint32_t guest) {
    for (unsigned k = 0; k < sizeof g_jump / sizeof *g_jump; k++)
        if (!g_jump[k].guest || g_jump[k].guest == guest) {
            if (g_running) recomp_trap(c, c->r[31], "setjmp inside a proc");
            g_jump[k].guest = guest;
            return &g_jump[k].host;
        }
    recomp_trap(c, c->r[31], "too many jmp_bufs");
    return NULL;
}

ORIG(08A4BDE8);
void f_08A4BDE8(Ctx *c) {
    uint32_t guest = c->r[4];
    g_hook = NULL;  // its frame is gone if a hook called this
    for (unsigned k = 0; k < sizeof g_jump / sizeof *g_jump; k++)
        if (g_jump[k].guest == guest && guest) {
            f_08A4BDE8_orig(c);
            if (g_running) {
                g_running->done = 1;
                g_pending_jump = &g_jump[k];
                to_sched();
            }
            longjmp(g_jump[k].host, 1);
        }
    recomp_trap(c, c->r[31], "longjmp without setjmp");
}
