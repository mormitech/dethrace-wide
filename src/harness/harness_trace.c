#include "harness/trace.h"

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/types.h>

int harness_debug_level = 4;

// The last few log lines, kept so a crash report can show what the game did just before
#define TRACE_RING_LINES 64
#define TRACE_RING_WIDTH 200
static char trace_ring[TRACE_RING_LINES][TRACE_RING_WIDTH];
static unsigned trace_ring_count = 0;

static void trace_ring_add(const char* fn, const char* fmt2, va_list ap) {
    char* line = trace_ring[trace_ring_count % TRACE_RING_LINES];
    int n = snprintf(line, TRACE_RING_WIDTH, "%s: ", fn);
    if (n < 0 || n >= TRACE_RING_WIDTH) {
        line[0] = '\0';
        n = 0;
    }
    vsnprintf(line + n, TRACE_RING_WIDTH - n, fmt2, ap);
    trace_ring_count++;
}

// i = 0 is the oldest kept line; NULL past the newest
const char* Harness_RecentLogLine(int i) {
    unsigned kept = trace_ring_count < TRACE_RING_LINES ? trace_ring_count : TRACE_RING_LINES;
    if (i < 0 || (unsigned)i >= kept) {
        return NULL;
    }
    return trace_ring[(trace_ring_count - kept + (unsigned)i) % TRACE_RING_LINES];
}

void debug_printf(const char* fmt, const char* fn, const char* fmt2, ...) {
    va_list ap;

    printf(fmt, fn);

    va_start(ap, fmt2);
    vprintf(fmt2, ap);
    va_end(ap);

    va_start(ap, fmt2);
    trace_ring_add(fn, fmt2, ap);
    va_end(ap);

    puts("\033[0m");
}

void panic_printf(const char* fmt, const char* fn, const char* fmt2, ...) {
    va_list ap;

    FILE* fp = fopen("dethrace.log", "w");

    puts("\033[0;31m");
    printf(fmt, fn);

    if (fp != NULL) {
        fprintf(fp, fmt, fn);
    }

    va_start(ap, fmt2);
    vprintf(fmt2, ap);
    if (fp != NULL) {
        vfprintf(fp, fmt2, ap);
    }
    va_end(ap);
    if (fp != NULL) {
        fclose(fp);
    }
    puts("\033[0m");
}
