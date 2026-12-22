// Shim for aligned allocations.
#pragma once
#ifdef _WIN32
#include <malloc.h>
static inline int posix_memalign(void **p, size_t a, size_t n) { return (*p = _aligned_malloc(n, a)) ? 0 : 12; }
#define AT3_FREE _aligned_free
#else
#define AT3_FREE free
#endif
#include <cstdlib>
inline void *AllocateAlignedMemory(size_t size, size_t align) {
    void *p = nullptr;
    return posix_memalign(&p, align, size ? size : align) == 0 ? p : nullptr;
}
inline void FreeAlignedMemory(void *p) { AT3_FREE(p); }
