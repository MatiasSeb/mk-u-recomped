// runtime/hle/thread.c with guest threads written in C: sceKernelCpuSuspendIntr must keep every other thread out.
#include <stdlib.h>
#include <string.h>

#include "func_table.h"
#include "hle/hle.h"

uint8_t *g_mem;
int g_hle_log;
void recomp_trap(Ctx *c, uint32_t pc, const char *why) { (void)c; (void)pc; printf("trap: %s\n", why); exit(1); }
uint32_t sysmem_alloc(uint32_t size, int type, uint32_t addr, uint32_t align) {
    static uint32_t top = 0x08900000u;
    (void)type; (void)addr; (void)align;
    return (top += size) - size;
}
void sysmem_free(uint32_t addr) { (void)addr; }
void gpu_run_interrupts(Ctx *c) { (void)c; }
int gpu_busy(int id) { (void)id; return 0; }

void sceKernelCreateThread(Ctx *), sceKernelStartThread(Ctx *), sceKernelDelayThread(Ctx *);
void sceKernelCpuSuspendIntr(Ctx *), sceKernelCpuResumeIntr(Ctx *), sceKernelIsCpuIntrEnable(Ctx *);

enum { MAIN = 0x08804000, WAKER = 0x08804100 };
const uint32_t g_entry = MAIN;
static int g_failures, g_ran, g_ran_masked, g_masked;

// what a translated import stub does: the call, then a chance to switch threads (dispatch.c)
static uint32_t sys(Ctx *c, void (*fn)(Ctx *), uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    c->r[4] = a0; c->r[5] = a1; c->r[6] = a2; c->r[7] = a3;
    fn(c);
    uint32_t v = c->r[2];
    sched_check_events();
    return v;
}
static void check(int ok, const char *what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    g_failures += !ok;
}
static void busy(uint32_t us) { for (uint64_t t = hle_time_us() + us; hle_time_us() < t;); }

static void waker(Ctx *c) {  // higher priority: runs as soon as its delay ends
    for (;;) {
        sys(c, sceKernelDelayThread, 300, 0, 0, 0);
        g_ran++;
        g_ran_masked += g_masked || !sys(c, sceKernelIsCpuIntrEnable, 0, 0, 0, 0);
    }
}
static void nothing(Ctx *c) { (void)c; }

static void guest_main(Ctx *c) {
    uint32_t id = sys(c, sceKernelCreateThread, 0, WAKER, 16, 0x1000);
    sys(c, sceKernelStartThread, id, 0, 0, 0);
    for (int k = 0; k < 50; k++) {
        c->r[4] = 0;
        sceKernelCpuSuspendIntr(c);
        uint32_t was = c->r[2];
        g_masked = 1;
        busy(1000);            // the other thread's delay runs out in here
        sched_check_events();  // the end of the suspend call itself
        sys(c, nothing, 0, 0, 0, 0);
        g_masked = 0;
        int before = g_ran;
        sys(c, sceKernelCpuResumeIntr, was, 0, 0, 0);
        if (g_ran == before) { check(0, "the pending switch happens on resume"); break; }
    }
    check(g_ran_masked == 0, "no thread runs while interrupts are off");

    // blocking with them off must not leave the rest of the system stuck, and the state is the thread's own
    c->r[4] = 0;
    sceKernelCpuSuspendIntr(c);
    int before = g_ran;
    sys(c, sceKernelDelayThread, 5000, 0, 0, 0);
    check(g_ran > before + 1, "the others go on if that thread blocks");
    check(g_ran_masked == 0, "and see interrupts on");
    check(!sys(c, sceKernelIsCpuIntrEnable, 0, 0, 0, 0), "still off when it comes back");
    printf(g_failures ? "%d FAILED\n" : "all passed\n", g_failures);
    exit(g_failures != 0);
}

void call_indirect(Ctx *c, uint32_t addr) { addr == MAIN ? guest_main(c) : waker(c); }

int main(void) {
    static Ctx boot;
    setvbuf(stdout, NULL, _IONBF, 0);
    g_mem = calloc(1, 0x0A000000);
    sched_boot(&boot);
    for (;;) busy(1000000);
}
