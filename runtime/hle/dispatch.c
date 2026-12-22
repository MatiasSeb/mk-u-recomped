// Routes calls to imported stubs to their HLE implementation.
#include <stdlib.h>
#ifndef __EMSCRIPTEN__
#include <execinfo.h>
#endif

#include "../func_table.h"
#include "hle.h"

extern const HleEntry g_hle_table[];
extern const unsigned g_hle_table_count;

int g_hle_log;
static HleFunc *g_resolved;
static uint8_t *g_warned;

static HleFunc resolve(const char *name) {
    for (unsigned k = 0; k < g_hle_table_count; k++)
        if (!strcmp(g_hle_table[k].name, name)) return g_hle_table[k].fn;
    return NULL;
}

void hle_init(void) {
    g_resolved = calloc(g_import_count, sizeof *g_resolved);
    g_warned = calloc(g_import_count, 1);
    unsigned done = 0;
    for (unsigned k = 0; k < g_import_count; k++)
        if ((g_resolved[k] = resolve(g_imports[k].name))) done++;
    fprintf(stderr, "HLE: %u/%u imports implemented\n", done, g_import_count);
}

// HLE_TIME=1: every 5 s, the call sites where guest threads spent the most wall time
static void time_call(const char *name, uint32_t ra, uint64_t us) {
    static struct { const char *name; uint32_t ra, n; uint64_t us; } t[256];
    static uint64_t last;
    unsigned k = 0;
    while (k < 255 && t[k].name && (t[k].ra != ra || t[k].name != name)) k++;
    t[k].name = name; t[k].ra = ra; t[k].n++; t[k].us += us;
    uint64_t now = hle_time_us();
    if (now - last < 5000000) return;
    last = now;
    for (k = 0; k < 256; k++)
        if (t[k].us > 100000)
            fprintf(stderr, "time %3us: %-30s ra=%08X n=%u %llu ms\n", (unsigned)(now / 1000000), t[k].name, t[k].ra,
                    t[k].n, (unsigned long long)t[k].us / 1000);
    memset(t, 0, sizeof t);
}

void hle_call(Ctx *c, uint32_t idx) {
    const ImportEntry *e = &g_imports[idx];
    HleFunc fn = g_resolved[idx];
    static int timed = -1;
    if (timed < 0) timed = getenv("HLE_TIME") != NULL;
    uint32_t ra = c->r[31];
    uint64_t t0 = timed ? hle_time_us() : 0;
    HLOG("%s(%08X, %08X, %08X, %08X) ra=%08X\n", e->name, c->r[4], c->r[5], c->r[6], c->r[7],
         c->r[31]);
#ifndef __EMSCRIPTEN__
    // HLE_BT=name: print the guest call chain (host frames are f_<address>)
    static const char *bt_name;
    static int bt_init;
    if (!bt_init) { bt_init = 1; bt_name = getenv("HLE_BT"); }
    if (bt_name && !strcmp(bt_name, e->name)) {
        void *bt[64];
        int n = backtrace(bt, 64);
        fprintf(stderr, "backtrace at %s:\n", e->name);
        backtrace_symbols_fd(bt, n, 2);
    }
#endif
    if (fn) {
        fn(c);
    } else {
        if (!g_warned[idx]) {
            g_warned[idx] = 1;
            fprintf(stderr, "HLE: unimplemented %s::%s (returning 0) ra=%08X\n", e->lib, e->name,
                    c->r[31]);
        }
        c->r[2] = 0;
    }
    if (g_hle_log && fn) HLOG("  -> %08X\n", c->r[2]);
    sched_check_events();
    if (timed) time_call(e->name, ra, hle_time_us() - t0);
}

// Call back into guest code from an HLE function, on the current thread
// (below its stack pointer). The caller's registers are preserved; v0 is
// left holding the guest function's return value.
void hle_call_guest(Ctx *c, uint32_t fn, uint32_t a0, uint32_t a1, uint32_t a2) {
    Ctx saved = *c;
    c->r[4] = a0;
    c->r[5] = a1;
    c->r[6] = a2;
    c->r[29] = (c->r[29] - 0x100) & ~15u;
    c->r[31] = 0;
    call_indirect(c, fn);
    uint32_t v0 = c->r[2];
    *c = saved;
    c->r[2] = v0;
}
