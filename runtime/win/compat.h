// Force-included on Windows: the few POSIX calls mingw-w64 lacks or spells differently.
#pragma once
#ifdef _WIN32
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <time.h>
#define mkdir(path, mode) _mkdir(path)
#define timegm _mkgmtime
static inline int win_setenv(const char *k, const char *v, int o) { (void)o; return _putenv_s(k, v); }
static inline int win_unsetenv(const char *k) { return _putenv_s(k, ""); }
#define setenv win_setenv
#define unsetenv win_unsetenv
#endif
#ifdef _WIN32
#define _SC_NPROCESSORS_ONLN 84
static inline long win_sysconf(int n) {  // only the CPU count is ever asked for
    (void)n;
    const char *e = getenv("NUMBER_OF_PROCESSORS");
    return e ? atol(e) : 4;
}
#define sysconf win_sysconf
#endif
