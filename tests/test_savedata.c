// sceUtilitySavedata and the ms0: device against a real folder: the calls MK: Unchained makes,
// in its order, and what happens when the disk refuses a write.
#include <dirent.h>
#include <stdlib.h>
#include <unistd.h>

#include "hle/hle.h"

uint8_t *g_mem;
int g_hle_log;
static int g_failures;
void web_persist(void) {}

void sceUtilitySavedataInitStart(Ctx *), sceUtilitySavedataGetStatus(Ctx *), sceUtilitySavedataUpdate(Ctx *),
    sceUtilitySavedataShutdownStart(Ctx *), sceUtilityMsgDialogInitStart(Ctx *), sceUtilityMsgDialogGetStatus(Ctx *),
    sceUtilityMsgDialogUpdate(Ctx *), sceUtilityMsgDialogShutdownStart(Ctx *), sceIoGetstat(Ctx *);

#define CHECK(x) do { if (!(x)) { g_failures++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
#define PARAM 0x08900000u
#define DATA 0x08A00000u
#define ICON 0x08B00000u
#define DIR_NAME "ms0/PSP/SAVEDATA/TEST00000SLOT"
enum { LOAD = 0, SAVE = 1, DELETE_ALL = 21, FILES = 12, WRITE = 17 };

static uint32_t call(void (*f)(Ctx *), uint32_t a0, uint32_t a1) {
    Ctx c = {0};
    c.r[4] = a0;
    c.r[5] = a1;
    f(&c);
    return c.r[2];
}

static void params(uint32_t mode, uint32_t cap, uint32_t size) {
    memset(host(PARAM), 0, 0x600);
    mem_w32(PARAM, 0x600);
    mem_w32(PARAM + 0x30, mode);
    strcpy((char *)host(PARAM + 0x3C), "TEST00000");
    strcpy((char *)host(PARAM + 0x4C), "SLOT");
    strcpy((char *)host(PARAM + 0x64), "DATA.BIN");
    mem_w32(PARAM + 0x74, DATA);
    mem_w32(PARAM + 0x78, cap);
    mem_w32(PARAM + 0x7C, size);
}

// The game's loop: it leaves right after ShutdownStart, without polling back to NONE
static uint32_t dialog(void) {
    if (call(sceUtilitySavedataInitStart, PARAM, 0)) return 0xBAD;
    for (int k = 0; k < 10; k++) {
        uint32_t s = call(sceUtilitySavedataGetStatus, 0, 0);
        if (s == 2) call(sceUtilitySavedataUpdate, 1, 0);
        if (s == 3) {
            call(sceUtilitySavedataShutdownStart, 0, 0);
            return mem_r32(PARAM + 0x1C);
        }
    }
    return 0xBAD;
}

static void fill(uint32_t n, unsigned seed) {
    for (uint32_t k = 0; k < n; k++) mem_w8(DATA + k, (uint8_t)(k * 7 + (k >> 8) + seed));
}
static int filled(uint32_t n, unsigned seed) {
    for (uint32_t k = 0; k < n; k++)
        if (mem_r8(DATA + k) != (uint8_t)(k * 7 + (k >> 8) + seed)) return 0;
    return 1;
}
static uint32_t load(uint32_t cap) {
    memset(host(DATA), 0xEE, 300000);
    params(LOAD, cap, 0);
    return dialog();
}
static uint32_t save(uint32_t mode, uint32_t n, unsigned seed) {
    fill(n, seed);
    params(mode, n, n);
    strcpy((char *)host(PARAM + 0x80), "Title");
    mem_w32(PARAM + 0x584, ICON);
    mem_w32(PARAM + 0x584 + 8, 64);
    return dialog();
}
static int leftovers(void) {
    int n = 0;
    DIR *d = opendir(DIR_NAME);
    for (struct dirent *e; d && (e = readdir(d));) n += strstr(e->d_name, ".tmp") != NULL;
    if (d) closedir(d);
    return n;
}

int main(void) {
    enum { SIZE = 262680 };
    g_mem = calloc(1, GUEST_MEM_SIZE);
    if (!g_mem) return 2;
    params(DELETE_ALL, 0, 0);  // from a previous run
    dialog();

    CHECK(load(SIZE) == 0x80110307);
    CHECK(save(SAVE, SIZE, 1) == 0);  // right after the failed load
    CHECK(load(SIZE) == 0);
    CHECK(filled(SIZE, 1) && mem_r32(PARAM + 0x7C) == SIZE);
    CHECK(!strcmp((char *)host(PARAM + 0x80), "Title"));
    CHECK(save(SAVE, SIZE - 100, 2) == 0);  // overwrite with something shorter
    CHECK(load(SIZE) == 0);
    CHECK(filled(SIZE - 100, 2) && mem_r32(PARAM + 0x7C) == SIZE - 100);
    CHECK(mem_r8(DATA + SIZE - 100) == 0xEE);
    CHECK(load(1000) == 0);  // never past the game's buffer
    CHECK(filled(1000, 2) && mem_r8(DATA + 1000) == 0xEE);

    // the game looks at its save through an upper-case device name
    strcpy((char *)host(PARAM + 0x1000), "MS0:/PSP/SAVEDATA/TEST00000SLOT/DATA.BIN");
    CHECK(call(sceIoGetstat, PARAM + 0x1000, PARAM + 0x2000) == 0);
    CHECK(mem_r32(PARAM + 0x2008) == SIZE - 100);

    // a write that fails is reported and leaves the old save whole
    FILE *lock = fopen(DIR_NAME "/DATA.BIN", "rb");  // Windows: an open file cannot be replaced
    CHECK(lock && save(SAVE, SIZE, 3) == 0x80110385);
    CHECK(save(WRITE, SIZE, 3) == 0x80110325);
    if (lock) fclose(lock);
    CHECK(leftovers() == 0);
    CHECK(load(SIZE) == 0 && filled(SIZE - 100, 2));

    // a temporary file left by a crash is not shown to the game
    fclose(fopen(DIR_NAME "/DATA.BIN.tmp", "wb"));
    params(FILES, 0, 0);
    mem_w32(PARAM + 0x5F8, PARAM + 0x3000);
    CHECK(dialog() == 0);
    CHECK(mem_r32(PARAM + 0x3000 + 12) == 1);

    // a dialog still on screen does refuse a second one
    params(LOAD, SIZE, 0);
    CHECK(call(sceUtilitySavedataInitStart, PARAM, 0) == 0);
    CHECK(call(sceUtilitySavedataInitStart, PARAM, 0) == 0x80110001);
    call(sceUtilitySavedataShutdownStart, 0, 0);

    for (int k = 0; k < 2; k++) {  // message dialogs, same loop
        CHECK(call(sceUtilityMsgDialogInitStart, PARAM + 0x4000, 0) == 0);
        call(sceUtilityMsgDialogShutdownStart, 0, 0);
    }
    params(DELETE_ALL, 0, 0);
    CHECK(dialog() == 0);
    CHECK(load(SIZE) == 0x80110307);
    printf(g_failures ? "%d FAILED\n" : "ok\n", g_failures);
    return g_failures != 0;
}
