#pragma once
#include "recomp.h"
typedef struct {
    const char *name;
    uint32_t addr, nwords;
    const uint32_t *words;
    RecompFunc translated;
} InterpCase;
extern const InterpCase g_cases[];
extern const unsigned g_case_count;
