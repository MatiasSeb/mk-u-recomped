// Windows host support: crash reports, backtraces and the OpenGL entry points above 1.1.
#include <SDL.h>
#include <windows.h>
#include <tlhelp32.h>
#include <io.h>
#include "execinfo.h"
#define GL_WIN_IMPL
#include "gl_win.h"

extern uint8_t *g_mem;

int backtrace(void **buf, int n) { return CaptureStackBackTrace(1, (DWORD)n, buf, NULL); }
void backtrace_symbols_fd(void *const *buf, int n, int fd) {
    (void)fd;
    uintptr_t base = (uintptr_t)GetModuleHandleW(NULL);
    // printed at the preferred base so llvm-symbolizer can be fed directly
    for (int i = 0; i < n; i++)
        fprintf(stderr, "  bt 0x%llx\n", (unsigned long long)((uintptr_t)buf[i] - base + 0x140000000ull));
}

static void print_stack(CONTEXT ctx) {
    void *pcs[40];
    int n = 0;
    for (; n < 40 && ctx.Rip; n++) {
        DWORD64 ib, ef;
        void *hd;
        pcs[n] = (void *)ctx.Rip;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(ctx.Rip, &ib, NULL);
        if (!f) { n++; break; }
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, ib, ctx.Rip, f, &ctx, &hd, &ef, NULL);
    }
    backtrace_symbols_fd(pcs, n, 2);
}

// SAMPLE_AT=seconds: print what every busy thread is running then, twice (finds guest spins)
static DWORD WINAPI sampler(void *arg) {
    Sleep((DWORD)(uintptr_t)arg * 1000);
    for (int round = 0; round < 2; round++, Sleep(500)) {
        THREADENTRY32 te = {.dwSize = sizeof te};
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId()) continue;
            HANDLE h = OpenThread(THREAD_ALL_ACCESS, FALSE, te.th32ThreadID);
            FILETIME x, k0, u0, k1, u1;
            GetThreadTimes(h, &x, &x, &k0, &u0);
            Sleep(60);
            GetThreadTimes(h, &x, &x, &k1, &u1);
            if (u1.dwLowDateTime - u0.dwLowDateTime > 200000 || getenv("SAMPLE_ALL")) {  // over a third of the interval
                CONTEXT ctx = {.ContextFlags = CONTEXT_FULL};
                SuspendThread(h);
                GetThreadContext(h, &ctx);
                ResumeThread(h);  // shortcut: unwinds a live stack, frames may be stale; fine for spins
                fprintf(stderr, "sample %d thread %lu\n", round, te.th32ThreadID);
                print_stack(ctx);
            }
            CloseHandle(h);
        }
        CloseHandle(snap);
    }
    fflush(stderr);
    return 0;
}

static LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    uintptr_t at = e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0;
    uintptr_t off = at - (uintptr_t)g_mem, base = (uintptr_t)GetModuleHandleW(NULL);
    fprintf(stderr, "\n*** exception %08lX at bt 0x%llx, address %p (guest offset %08lX)\n",
            e->ExceptionRecord->ExceptionCode,
            (unsigned long long)((uintptr_t)e->ExceptionRecord->ExceptionAddress - base + 0x140000000ull), (void *)at,
            off < 0x20000000u ? (unsigned long)off : 0xFFFFFFFFul);
    print_stack(*e->ContextRecord);  // from the faulting frame, not from this handler
    fflush(stderr);
    TerminateProcess(GetCurrentProcess(), 139);
    return EXCEPTION_EXECUTE_HANDLER;
}
void win_install_crash_handler(void) {
    SetUnhandledExceptionFilter(on_crash);
    const char *at = getenv("SAMPLE_AT");
    if (at) CreateThread(NULL, 0, sampler, (void *)(uintptr_t)atoi(at), 0, NULL);
}

int gl_win_load(void) {
    int ok = 1;
#define X(type, name) if (!(p_##name = (type)SDL_GL_GetProcAddress(#name))) { fprintf(stderr, "GL: missing %s\n", #name); ok = 0; }
    GL_WIN_FUNCS
#undef X
    return ok;
}
