#ifndef HEAPGUARD_H
#define HEAPGUARD_H

// dethrace-wide: the guard around the blocks of memory, for drmem.c

#include "dr_types.h"

int GuardEnabled(void);
void* GuardAllocate(size_t size, br_uint_8 type);
void GuardFree(void* mem);

#endif
