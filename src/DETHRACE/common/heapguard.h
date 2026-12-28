#ifndef HEAPGUARD_H
#define HEAPGUARD_H

// dethrace-wide: the guard around the blocks of memory, for drmem.c

#include "dr_types.h"

// 0 with DETHRACE_HEAP_GUARD=0, and with AddressSanitizer, which sees more
int GuardEnabled(void);
// As malloc, with marked bytes around the block. type is BRender's, for the report. NULL = no memory
void* GuardAllocate(size_t size, br_uint_8 type);
// Only for blocks of GuardAllocate. A block that is damaged or was freed before is reported
void GuardFree(void* mem);

#endif
