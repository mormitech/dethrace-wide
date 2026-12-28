// dethrace-wide: watches the memory that the game asks for, and says which block was written past its end or after it was freed
#include "heapguard.h"
#include "drmem.h"
#include "harness/camtune.h"
#include "harness/os.h"
#include "harness/trace.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(DETHRACE_FIX_BUGS)
/* ---- dethrace-wide heap guard ----------------------------------------------------------------------------------------------------------
 * Every block BRender allocates gets a header (magic, size, type, where it was allocated from) and a trailer of known bytes. A freed block is
 * not given back at once: it is filled with a known byte and kept in a queue for a while. A little of this is checked every frame, and all of it
 * when the game quits and when a block is freed. A block written outside (overrun, underrun) or after it was freed is reported with the
 * place it was allocated from, so that a heap corruption is caught near where it happens instead of when the heap is found damaged later.
 * Switch off with the environment variable DETHRACE_HEAP_GUARD=0. */

#define GUARD_MAGIC 0x47524431u
#define GUARD_FREED 0x47524446u
#define GUARD_TRAILER 32
#define GUARD_FRAMES 6
#define GUARD_QUEUE_MAX 256
#define GUARD_QUEUE_BYTES (32u * 1024u * 1024u)
#define GUARD_REPORTS_MAX 3

typedef struct tGuard {
    uint32_t magic;
    uint32_t type;
    size_t size;
    uint64_t seq;
    uint32_t frame;
    uint32_t slot;
    uint64_t hash; /* of the start and end of the contents, taken when it was freed */
    int stack_count;
    void* stack[GUARD_FRAMES];
} tGuard;

#define GUARD_HEADER ((sizeof(tGuard) + 15u) & ~15u)

static int gGuard_state = -1; /* -1 not decided yet, 0 off, 1 on */
static tGuard** gGuard_tab;
static size_t gGuard_count;
static size_t gGuard_cap;
static size_t gGuard_cursor;
static uint64_t gGuard_seq;
static uint32_t gGuard_frame;
static int gGuard_reports;
static tGuard* gGuard_queue[GUARD_QUEUE_MAX];
static size_t gGuard_queue_head;
static size_t gGuard_queue_len;
static size_t gGuard_queue_bytes;
static size_t gGuard_queue_cursor;

static unsigned char GuardByte(size_t i) {
    return (unsigned char)(0xB7 + i * 13);
}

static unsigned char* GuardTrailer(const tGuard* g) {
    return (unsigned char*)g + GUARD_HEADER + g->size;
}

static uint64_t GuardHash(const tGuard* g);

static char gGuard_text[6000];
static size_t gGuard_text_len;

static void GuardPrint(const char* fmt, ...) {
    va_list ap;
    int n;

    if (gGuard_text_len >= sizeof(gGuard_text) - 1) {
        return;
    }
    va_start(ap, fmt);
    n = vsnprintf(gGuard_text + gGuard_text_len, sizeof(gGuard_text) - gGuard_text_len, fmt, ap);
    va_end(ap);
    if (n > 0) {
        gGuard_text_len += (size_t)n < sizeof(gGuard_text) - gGuard_text_len ? (size_t)n : sizeof(gGuard_text) - gGuard_text_len - 1;
    }
}

static const char* GuardTypeName(unsigned type) {
    unsigned n = 0;

    while (gMem_names[n] != NULL && n < type) {
        n++;
    }
    return gMem_names[n] != NULL && n == type ? gMem_names[n] : "?";
}

static void GuardReport(const char* title, const tGuard* g, const char* detail) {
    int i;

    if (gGuard_reports >= GUARD_REPORTS_MAX) {
        return;
    }
    gGuard_reports++;
    gGuard_text_len = 0;
    gGuard_text[0] = '\0';
    GuardPrint("--- Damaged block ---\n%s\n", detail);
    if (g != NULL) {
        GuardPrint("block %p, %lu bytes, type %u (%s), allocation number %llu, allocated in frame %u, found in frame %u\n", (const void*)((const unsigned char*)g + GUARD_HEADER),
            (unsigned long)g->size, (unsigned)g->type, GuardTypeName(g->type), (unsigned long long)g->seq, (unsigned)g->frame, (unsigned)gGuard_frame);
        GuardPrint("--- Call stack ---\n");
        for (i = 0; i < g->stack_count && i < GUARD_FRAMES; i++) {
            char where[300];

            OS_DescribeAddress(g->stack[i], where, sizeof(where));
            GuardPrint("%d: %p %s  (where the block was allocated)\n", i, g->stack[i], where);
        }
    }
    if (OS_crash_context_hook != NULL) {
        GuardPrint("--- Game state when found ---\n");
        OS_crash_context_hook(GuardPrint);
    }
    LOG_WARN("HEAP GUARD: %s | %s", title, detail);
    CamTune_Event("heap guard: %s | %s", title, detail);
    OS_ReportNote(title, gGuard_text);
}

static int GuardCheckLive(tGuard* g, const char* when) {
    char detail[700];
    unsigned char* t;
    size_t i;
    size_t bad_first = (size_t)-1;
    size_t bad_count = 0;

    if (g->magic != GUARD_MAGIC) {
        snprintf(detail, sizeof(detail), "the header of a block was overwritten (magic 0x%08x), found %s: something wrote before the start of this block", (unsigned)g->magic, when);
        GuardReport("heap guard: block header overwritten", NULL, detail);
        return 0;
    }
    t = GuardTrailer(g);
    for (i = 0; i < GUARD_TRAILER; i++) {
        if (t[i] != GuardByte(i)) {
            if (bad_first == (size_t)-1) {
                bad_first = i;
            }
            bad_count++;
        }
    }
    if (bad_count != 0) {
        char bytes[3 * GUARD_TRAILER + 1];
        size_t n = 0;

        for (i = 0; i < GUARD_TRAILER; i++) {
            n += (size_t)snprintf(bytes + n, sizeof(bytes) - n, "%02x ", t[i]);
        }
        snprintf(detail, sizeof(detail), "written past the end of the block (found %s): %lu of %d guard bytes changed, the first %lu bytes after the end; the 32 bytes after the end are now: %s", when,
            (unsigned long)bad_count, GUARD_TRAILER, (unsigned long)bad_first, bytes);
        GuardReport("heap guard: block written past its end", g, detail);
        /* so that it is not reported again */
        for (i = 0; i < GUARD_TRAILER; i++) {
            t[i] = GuardByte(i);
        }
        return 0;
    }
    return 1;
}

static int GuardCheckFreed(tGuard* g, const char* when) {
    char detail[700];
    if (g->magic != GUARD_FREED) {
        snprintf(detail, sizeof(detail), "the header of a freed block was overwritten (found %s)", when);
        GuardReport("heap guard: freed block header overwritten", NULL, detail);
        return 0;
    }
    if (GuardHash(g) != g->hash) {
        snprintf(detail, sizeof(detail), "written after it was freed (found %s): the start or end of its contents changed since it was freed", when);
        GuardReport("heap guard: block written after free", g, detail);
        g->hash = GuardHash(g);
        return 0;
    }
    return 1;
}

/* Eight bytes at a time: this runs in every frame. Each step can be undone, so one changed byte always gives another hash */
static uint64_t GuardHashPart(uint64_t h, const unsigned char* p, size_t n) {
    uint64_t v;

    for (; n >= sizeof(v); n -= sizeof(v), p += sizeof(v)) {
        memcpy(&v, p, sizeof(v));
        h = (h ^ v) * 1099511628211ull;
        h ^= h >> 32;
    }
    for (; n > 0; n--, p++) {
        h = (h ^ *p) * 1099511628211ull;
    }
    return h;
}

/* The contents of a freed block are left as they are (code that still reads a freed block keeps working), but a hash of the start and end of
 * them is kept: a block that is written after it was freed has another hash later. */
static uint64_t GuardHash(const tGuard* g) {
    const unsigned char* p = (const unsigned char*)g + GUARD_HEADER;
    uint64_t h = 1469598103934665603ull;

    if (g->size < 4096) {
        return GuardHashPart(h, p, g->size);
    }
    return GuardHashPart(GuardHashPart(h, p, 2048), p + g->size - 2048, 2048);
}

static void GuardRelease(tGuard* g) {
    free(g);
}

int GuardEnabled(void) {
#ifdef DETHRACE_ASAN
    // AddressSanitizer checks every access itself; the guard's own bytes around a block would hide a write past its end from it
    return 0;
#endif
    if (gGuard_state < 0) {
        const char* e = getenv("DETHRACE_HEAP_GUARD");

        gGuard_state = (e != NULL && e[0] == '0') ? 0 : 1;
    }
    return gGuard_state;
}

static void GuardFreeSlot(tGuard* g) {
    size_t slot = g->slot;

    if (slot >= gGuard_count || gGuard_tab[slot] != g) {
        for (slot = 0; slot < gGuard_count && gGuard_tab[slot] != g; slot++) {
        }
        if (slot >= gGuard_count) {
            return;
        }
    }
    gGuard_tab[slot] = gGuard_tab[gGuard_count - 1];
    gGuard_tab[slot]->slot = (uint32_t)slot;
    gGuard_count--;
}

void* GuardAllocate(size_t size, br_uint_8 type) {
    tGuard* g;
    unsigned char* t;
    size_t i;

    g = (tGuard*)malloc(GUARD_HEADER + size + GUARD_TRAILER);
    if (g == NULL) {
        return NULL;
    }
    if (gGuard_count == gGuard_cap) {
        size_t cap = gGuard_cap ? gGuard_cap * 2 : 4096;
        tGuard** tab = (tGuard**)realloc(gGuard_tab, cap * sizeof(*tab));

        if (tab == NULL) {
            free(g);
            return NULL;
        }
        gGuard_tab = tab;
        gGuard_cap = cap;
    }
    memset(g, 0, sizeof(*g));
    g->magic = GUARD_MAGIC;
    g->type = type;
    g->size = size;
    g->seq = ++gGuard_seq;
    g->frame = gGuard_frame;
    g->stack_count = OS_CaptureStack(g->stack, GUARD_FRAMES);
    g->slot = (uint32_t)gGuard_count;
    gGuard_tab[gGuard_count++] = g;
    t = GuardTrailer(g);
    for (i = 0; i < GUARD_TRAILER; i++) {
        t[i] = GuardByte(i);
    }
    return (unsigned char*)g + GUARD_HEADER;
}

/* A pointer whose header is not valid: a live block with an overwritten header, or not a block (any more), like one freed twice with a long time
 * between. The table of live blocks tells which; who freed it is in the call stack. */
static void GuardReportBadFree(const tGuard* g, const void* mem) {
    char detail[900];
    void* stack[GUARD_FRAMES];
    size_t n = 0;
    size_t i;
    int count;
    int live = 0;

    for (i = 0; i < gGuard_count && !live; i++) {
        live = gGuard_tab[i] == g;
    }
    n = (size_t)snprintf(detail, sizeof(detail), "%s\npointer %p, header now:",
        live ? "the header of a live block was overwritten, found when it was freed: something wrote before the start of this block"
             : "freed a pointer that is not a live block: freed earlier already, or never allocated here",
        mem);
    for (i = 0; i < 32; i++) {
        n += (size_t)snprintf(detail + n, sizeof(detail) - n, " %02x", ((const unsigned char*)g)[i]);
    }
    count = OS_CaptureStack(stack, GUARD_FRAMES);
    for (i = 0; i < (size_t)count && n + 1 < sizeof(detail); i++) {
        char where[300];

        OS_DescribeAddress(stack[i], where, sizeof(where));
        n += (size_t)snprintf(detail + n, sizeof(detail) - n, "\nfreed by %d: %p %.60s", (int)i, stack[i], where);
    }
    GuardReport(live ? "heap guard: block header overwritten" : "heap guard: freed a pointer that is not a block", NULL, detail);
}

void GuardFree(void* mem) {
    tGuard* g = (tGuard*)((unsigned char*)mem - GUARD_HEADER);

    if (g->magic == GUARD_FREED) {
        GuardReport("heap guard: block freed twice", g, "freed a second time");
        return;
    }
    if (g->magic != GUARD_MAGIC) {
        /* leak it rather than hand a wrong pointer to free */
        GuardReportBadFree(g, mem);
        return;
    }
    GuardCheckLive(g, "when it was freed");
    GuardFreeSlot(g);
    g->magic = GUARD_FREED;
    g->hash = GuardHash(g);
    if (gGuard_queue_len == GUARD_QUEUE_MAX || gGuard_queue_bytes + g->size > GUARD_QUEUE_BYTES) {
        while (gGuard_queue_len > 0 && (gGuard_queue_len == GUARD_QUEUE_MAX || gGuard_queue_bytes + g->size > GUARD_QUEUE_BYTES)) {
            tGuard* old = gGuard_queue[gGuard_queue_head];

            GuardCheckFreed(old, "when it left the queue of freed blocks");
            gGuard_queue_bytes -= old->size;
            gGuard_queue_head = (gGuard_queue_head + 1) % GUARD_QUEUE_MAX;
            gGuard_queue_len--;
            GuardRelease(old);
        }
    }
    gGuard_queue[(gGuard_queue_head + gGuard_queue_len) % GUARD_QUEUE_MAX] = g;
    gGuard_queue_len++;
    gGuard_queue_bytes += g->size;
}

/* A little in every frame: a new error is found within a second or so, and it costs next to nothing */
void DRHeapGuard_Frame(void) {
    size_t budget = 800;

    gGuard_frame++;
    if (!GuardEnabled() || gGuard_reports >= GUARD_REPORTS_MAX) {
        return;
    }
    while (budget > 0 && gGuard_count > 0) {
        if (gGuard_cursor >= gGuard_count) {
            gGuard_cursor = 0;
        }
        GuardCheckLive(gGuard_tab[gGuard_cursor], "in the regular check");
        gGuard_cursor++;
        budget--;
    }
    budget = 32;
    while (budget > 0 && gGuard_queue_len > 0) {
        gGuard_queue_cursor %= gGuard_queue_len;
        GuardCheckFreed(gGuard_queue[(gGuard_queue_head + gGuard_queue_cursor) % GUARD_QUEUE_MAX], "in the regular check");
        gGuard_queue_cursor++;
        budget--;
    }
}

/* All of it: when the game quits, before BRender is taken down */
void DRHeapGuard_FullCheck(const char* pWhen) {
    size_t i;

    if (!GuardEnabled()) {
        return;
    }
    for (i = 0; i < gGuard_count; i++) {
        GuardCheckLive(gGuard_tab[i], pWhen);
    }
    for (i = 0; i < gGuard_queue_len; i++) {
        GuardCheckFreed(gGuard_queue[(gGuard_queue_head + i) % GUARD_QUEUE_MAX], pWhen);
    }
    LOG_INFO("heap guard: checked %lu live and %lu freed blocks (%s), %d report(s) so far", (unsigned long)gGuard_count, (unsigned long)gGuard_queue_len, pWhen, gGuard_reports);
}
#endif
