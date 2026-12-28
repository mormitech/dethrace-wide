// dethrace-wide: the recorder of frame times (perf.h) and its report

#include "harness/perf.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2
#endif
#include <windows.h> // first, the other one needs it

#include <psapi.h>
#else
#include <sys/resource.h>
#endif

#include "harness/wide_tuning.h"
#define FRAME_RING WIDE_PERF_FRAME_RING
#define EVENT_RING WIDE_PERF_EVENT_RING
#define MAX_HITCHES WIDE_PERF_MAX_HITCHES
#define HITCH_EVENTS 6
#define WARMUP_FRAMES WIDE_PERF_WARMUP_FRAMES
#define HITCH_FACTOR WIDE_PERF_HITCH_FACTOR
#define LOAD_FRAME_MS WIDE_PERF_LOAD_FRAME_MS

typedef struct {
    double t_ms;
    double dt_ms;
    double swap_ms;
    float proc_cpu;   // percent of one core, whole process
    float thread_cpu; // percent of the frame the game's own thread spent running
    float sys_cpu;    // percent of all cores, whole computer (Windows only)
    unsigned io_ops;
    unsigned io_kb;
    unsigned faults;
    float parts_ms[ePerf_part_count];
} tFrame;

typedef struct {
    double t_ms;
    double dur_ms;
    char text[88];
} tEvent;

typedef struct {
    tFrame frame;
    double typical_ms;
    double before_ms[3];
    int event_count;
    tEvent events[HITCH_EVENTS];
    char context[160];
} tHitch;

typedef struct {
    double wall_s;
    double proc_cpu_s;
    double thread_cpu_s;
    double sys_busy_s;
    double sys_total_s;
    unsigned long long io_ops;
    unsigned long long io_bytes;
    unsigned long long faults;
} tCounters;

void (*Perf_context_hook)(char* buffer, int size) = NULL;

static int enabled;
static double start_ms;
static double swap_start_ms;
static double last_end_ms;
static tCounters last_counters;
static tFrame frames[FRAME_RING];
static unsigned frame_count; // frames since recording started
static tEvent events[EVENT_RING];
static unsigned event_count;
static tHitch hitches[MAX_HITCHES];
static int hitch_count;
static int hitches_lost;
static double typical_ms;
static double sum_dt, max_dt;
static unsigned long frames_total, frames_load;
static unsigned long buckets[5]; // <=5%, <=11%, <=25%, <=100%, more, over typical
static double recent_dts[3];

static const char* const part_names[ePerf_part_count] = {
    "game logic and sound",
    "sky and background",
    "3D world",
    "darkness and fog",
    "smoke, sparks, weather",
    "rear view mirror",
    "cockpit and messages",
    "picture to window colours",
    "display (and waiting for it)",
};
static tPerf_part current_part;
static double part_start_ms;
static double frame_parts[ePerf_part_count]; // of the frame that is running
static double sum_parts[ePerf_part_count];   // of all frames, without loading
static double max_parts[ePerf_part_count];
static double sum_parts_dt;
static unsigned long frames_parts;

double Perf_NowMs(void) {
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER now;
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
#endif
}

#ifdef _WIN32
static double filetime_s(FILETIME ft) {
    return (((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10000000.0;
}
#endif

static void read_counters(tCounters* c) {
    memset(c, 0, sizeof(*c));
    c->wall_s = Perf_NowMs() / 1000.0;
#ifdef _WIN32
    {
        FILETIME create, exit_t, kernel, user, idle;
        IO_COUNTERS io;
        PROCESS_MEMORY_COUNTERS mem;
        if (GetProcessTimes(GetCurrentProcess(), &create, &exit_t, &kernel, &user)) {
            c->proc_cpu_s = filetime_s(kernel) + filetime_s(user);
        }
        if (GetThreadTimes(GetCurrentThread(), &create, &exit_t, &kernel, &user)) {
            c->thread_cpu_s = filetime_s(kernel) + filetime_s(user);
        }
        if (GetSystemTimes(&idle, &kernel, &user)) {
            c->sys_total_s = filetime_s(kernel) + filetime_s(user);
            c->sys_busy_s = c->sys_total_s - filetime_s(idle);
        }
        if (GetProcessIoCounters(GetCurrentProcess(), &io)) {
            c->io_ops = io.ReadOperationCount;
            c->io_bytes = io.ReadTransferCount;
        }
        mem.cb = sizeof(mem);
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof(mem))) {
            c->faults = mem.PageFaultCount;
        }
    }
#else
    {
        struct rusage ru;
        if (getrusage(RUSAGE_SELF, &ru) == 0) {
            c->proc_cpu_s = ru.ru_utime.tv_sec + ru.ru_utime.tv_usec / 1e6 + ru.ru_stime.tv_sec + ru.ru_stime.tv_usec / 1e6;
            c->thread_cpu_s = c->proc_cpu_s;
            c->io_ops = ru.ru_inblock;
            c->io_bytes = (unsigned long long)ru.ru_inblock * 512;
            c->faults = ru.ru_minflt + ru.ru_majflt;
        }
    }
#endif
}

int Perf_IsEnabled(void) {
    return enabled;
}

static void reset_recording(void) {
    frame_count = 0;
    event_count = 0;
    hitch_count = 0;
    hitches_lost = 0;
    typical_ms = 0;
    sum_dt = 0;
    max_dt = 0;
    frames_total = 0;
    frames_load = 0;
    memset(buckets, 0, sizeof(buckets));
    memset(recent_dts, 0, sizeof(recent_dts));
    memset(frame_parts, 0, sizeof(frame_parts));
    memset(sum_parts, 0, sizeof(sum_parts));
    memset(max_parts, 0, sizeof(max_parts));
    sum_parts_dt = 0;
    frames_parts = 0;
    current_part = ePerf_game;
    start_ms = Perf_NowMs();
    part_start_ms = start_ms;
    last_end_ms = 0;
    read_counters(&last_counters);
}

void Perf_SetEnabled(int on) {
    if (on == enabled) {
        return;
    }
    if (on) {
        reset_recording();
        enabled = 1;
    } else {
        enabled = 0;
        Perf_WriteReport();
    }
}

void Perf_Event(const char* what, double duration_ms) {
    tEvent* e;
    if (!enabled) {
        return;
    }
    e = &events[event_count % EVENT_RING];
    e->t_ms = Perf_NowMs() - start_ms;
    e->dur_ms = duration_ms;
    snprintf(e->text, sizeof(e->text), "%s", what);
    event_count++;
}

tPerf_part Perf_Part(tPerf_part part) {
    tPerf_part before = current_part;
    double now;
    if (!enabled) {
        return ePerf_game;
    }
    now = Perf_NowMs();
    frame_parts[current_part] += now - part_start_ms;
    part_start_ms = now;
    current_part = part;
    return before;
}

void Perf_SwapBegin(void) {
    if (enabled) {
        Perf_Part(ePerf_convert);
        swap_start_ms = part_start_ms;
    }
}

void Perf_SwapPresent(void) {
    Perf_Part(ePerf_display);
}

static void record_hitch(const tFrame* f) {
    tHitch* h;
    unsigned i, from;
    double lo = f->t_ms - f->dt_ms - 60.0;
    if (hitch_count >= MAX_HITCHES) {
        hitches_lost++;
        return;
    }
    h = &hitches[hitch_count++];
    memset(h, 0, sizeof(*h));
    h->frame = *f;
    h->typical_ms = typical_ms;
    for (i = 0; i < 3; i++) {
        h->before_ms[i] = recent_dts[i];
    }
    from = event_count > EVENT_RING ? event_count - EVENT_RING : 0;
    for (i = event_count; i > from; i--) {
        const tEvent* e = &events[(i - 1) % EVENT_RING];
        if (e->t_ms + e->dur_ms < lo) {
            break;
        }
        if (h->event_count < HITCH_EVENTS) {
            h->events[h->event_count++] = *e;
        }
    }
    if (Perf_context_hook != NULL) {
        Perf_context_hook(h->context, (int)sizeof(h->context));
    }
}

void Perf_SwapEnd(void) {
    double now, dt;
    tCounters c;
    tFrame* f;
    double wall;
    int i;

    if (!enabled) {
        return;
    }
    Perf_Part(ePerf_game);
    now = part_start_ms;
    if (last_end_ms == 0) {
        last_end_ms = now;
        memset(frame_parts, 0, sizeof(frame_parts));
        read_counters(&last_counters);
        return;
    }
    dt = now - last_end_ms;
    read_counters(&c);
    wall = c.wall_s - last_counters.wall_s;
    if (wall <= 0) {
        wall = dt / 1000.0;
    }

    f = &frames[frame_count % FRAME_RING];
    memset(f, 0, sizeof(*f));
    f->t_ms = now - start_ms;
    f->dt_ms = dt;
    f->swap_ms = now - swap_start_ms;
    f->proc_cpu = (float)((c.proc_cpu_s - last_counters.proc_cpu_s) / wall * 100.0);
    f->thread_cpu = (float)((c.thread_cpu_s - last_counters.thread_cpu_s) / wall * 100.0);
    if (c.sys_total_s > last_counters.sys_total_s) {
        f->sys_cpu = (float)((c.sys_busy_s - last_counters.sys_busy_s) / (c.sys_total_s - last_counters.sys_total_s) * 100.0);
    }
    f->io_ops = (unsigned)(c.io_ops - last_counters.io_ops);
    f->io_kb = (unsigned)((c.io_bytes - last_counters.io_bytes) / 1024);
    f->faults = (unsigned)(c.faults - last_counters.faults);
    for (i = 0; i < ePerf_part_count; i++) {
        f->parts_ms[i] = (float)frame_parts[i];
        if (dt <= LOAD_FRAME_MS) {
            sum_parts[i] += frame_parts[i];
            max_parts[i] = fmax(max_parts[i], frame_parts[i]);
        }
        frame_parts[i] = 0;
    }
    if (dt <= LOAD_FRAME_MS) {
        sum_parts_dt += dt;
        frames_parts++;
    }
    last_counters = c;
    last_end_ms = now;
    frame_count++;
    frames_total++;
    sum_dt += dt;
    if (dt > max_dt) {
        max_dt = dt;
    }

    if (dt > LOAD_FRAME_MS) {
        // a loading screen or a pause, not a stutter
        frames_load++;
    } else {
        if (typical_ms == 0) {
            typical_ms = dt;
        }
        if (frame_count > WARMUP_FRAMES && dt > typical_ms * HITCH_FACTOR) {
            double over = dt / typical_ms - 1.0;
            buckets[over <= 0.25 ? 0 : over <= 0.5 ? 1
                    : over <= 1.0                  ? 2
                    : over <= 3.0                  ? 3
                                                   : 4]++;
            record_hitch(f);
        } else {
            typical_ms += (dt - typical_ms) * 0.03;
        }
    }
    recent_dts[0] = recent_dts[1];
    recent_dts[1] = recent_dts[2];
    recent_dts[2] = dt;
}

static void report_path(char* out, size_t size) {
#ifdef _WIN32
    char dir[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, dir, MAX_PATH);
    char* slash;
    if (n > 0 && n < MAX_PATH && (slash = strrchr(dir, '\\')) != NULL) {
        *slash = '\0';
        snprintf(out, size, "%s\\dethrace-perf.txt", dir);
        return;
    }
#endif
    snprintf(out, size, "dethrace-perf.txt");
}

static const char* cause_text(const tHitch* h, char* buf, size_t size) {
    const tFrame* f = &h->frame;
    size_t used = 0;
    buf[0] = '\0';
#define ADD(...) used += (size_t)snprintf(buf + used, used < size ? size - used : 0, __VA_ARGS__)
    if (h->event_count > 0) {
        ADD("file opened (%s); ", h->events[0].text);
    }
    if (f->io_kb > 0 || f->io_ops > 0) {
        ADD("disk read %u KB in %u reads; ", f->io_kb, f->io_ops);
    }
    if (f->faults > 300) {
        ADD("%u page faults (memory being loaded); ", f->faults);
    }
    if (f->swap_ms > f->dt_ms * 0.6) {
        ADD("waited %.1f ms in the display swap (vsync, GPU or window compositor); ", f->swap_ms);
    } else if (f->thread_cpu < 50.0f && f->io_ops == 0 && h->event_count == 0) {
        ADD("game thread was only running %.0f%% of the frame: it was waiting for something (disk, lock, other process); ", f->thread_cpu);
    } else if (f->thread_cpu >= 85.0f) {
        ADD("game code was busy the whole frame (CPU %.0f%%): too much work; ", f->thread_cpu);
    }
    if (f->sys_cpu > 85.0f) {
        ADD("whole computer CPU %.0f%% busy: other programs; ", f->sys_cpu);
    }
    if (buf[0] == '\0') {
        ADD("no clear cause");
    }
#undef ADD
    return buf;
}

// Where the time of an average frame goes
void Perf_WriteParts(FILE* f) {
    double work = 0;
    int i;
    if (frames_parts == 0 || sum_parts_dt <= 0) {
        return;
    }
    fprintf(f, "\nWhat an average frame costs (without loading frames):\n");
    for (i = 0; i < ePerf_part_count; i++) {
        fprintf(f, "  %-30s %7.2f ms  %5.1f%%   (longest %.1f ms)\n", part_names[i], sum_parts[i] / frames_parts, sum_parts[i] / sum_parts_dt * 100.0, max_parts[i]);
        if (i != ePerf_display) {
            work += sum_parts[i] / frames_parts;
        }
    }
    if (work > 0) {
        fprintf(f, "  All without the display: %.2f ms, which would be %.0f fps\n", work, 1000.0 / work);
    }
}

void Perf_WriteReport(void) {
    char path[512], cause[512];
    FILE* f;
    int i, with_file = 0, with_io = 0, with_swap = 0, with_wait = 0, with_busy = 0, with_sys = 0, with_faults = 0;
    double avg;

    if (frames_total == 0) {
        return;
    }
    report_path(path, sizeof(path));
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    avg = sum_dt / (double)frames_total;
    fprintf(f, "dethrace frame time report\n");
    fprintf(f, "Recorded %lu frames over %.1f s (%lu loading frames over %d ms not counted as stutter)\n", frames_total, sum_dt / 1000.0, frames_load, (int)LOAD_FRAME_MS);
    fprintf(f, "Average frame %.2f ms (%.1f fps), typical %.2f ms (%.1f fps), longest %.1f ms\n", avg, 1000.0 / avg, typical_ms, typical_ms > 0 ? 1000.0 / typical_ms : 0.0, max_dt);
    fprintf(f, "Hitches (frame more than 10%% longer than typical): %d%s\n", hitch_count, hitches_lost ? " (more were not kept)" : "");
    fprintf(f, "  by size over typical: up to 25%%: %lu, up to 50%%: %lu, up to 100%%: %lu, up to 300%%: %lu, more: %lu\n", buckets[0], buckets[1], buckets[2], buckets[3], buckets[4]);
    Perf_WriteParts(f);
    for (i = 0; i < hitch_count; i++) {
        const tHitch* h = &hitches[i];
        if (h->event_count > 0)
            with_file++;
        if (h->frame.io_kb > 0 || h->frame.io_ops > 0)
            with_io++;
        if (h->frame.swap_ms > h->frame.dt_ms * 0.6)
            with_swap++;
        else if (h->frame.thread_cpu < 50.0f && h->frame.io_ops == 0 && h->event_count == 0)
            with_wait++;
        else if (h->frame.thread_cpu >= 85.0f)
            with_busy++;
        if (h->frame.sys_cpu > 85.0f)
            with_sys++;
        if (h->frame.faults > 300)
            with_faults++;
    }
    if (hitch_count > 0) {
        fprintf(f, "\nWhat the hitches had in common:\n");
        fprintf(f, "  a file was opened:                         %d of %d\n", with_file, hitch_count);
        fprintf(f, "  the process read from disk:                %d of %d\n", with_io, hitch_count);
        fprintf(f, "  many page faults (memory loaded):          %d of %d\n", with_faults, hitch_count);
        fprintf(f, "  waited in display swap (vsync/GPU):        %d of %d\n", with_swap, hitch_count);
        fprintf(f, "  game thread was waiting, not computing:    %d of %d\n", with_wait, hitch_count);
        fprintf(f, "  game code busy the whole frame:            %d of %d\n", with_busy, hitch_count);
        fprintf(f, "  whole computer over 85%% CPU:               %d of %d\n", with_sys, hitch_count);
    }
    fprintf(f, "\nEach hitch: time since recording started, frame time (typical), time in the display swap, game thread CPU, process CPU,\n");
    fprintf(f, "whole computer CPU, disk reads this frame, page faults, the three frames before, what the game was doing, files opened just before.\n\n");
    for (i = 0; i < hitch_count; i++) {
        const tHitch* h = &hitches[i];
        int k;
        fprintf(f, "#%d at %.2f s: %.1f ms (typical %.1f), swap %.1f ms, thread %.0f%%, process %.0f%%, computer %.0f%%, disk %u KB / %u reads, faults %u, before: %.1f %.1f %.1f ms\n",
            i + 1, h->frame.t_ms / 1000.0, h->frame.dt_ms, h->typical_ms, h->frame.swap_ms, h->frame.thread_cpu, h->frame.proc_cpu, h->frame.sys_cpu,
            h->frame.io_kb, h->frame.io_ops, h->frame.faults, h->before_ms[0], h->before_ms[1], h->before_ms[2]);
        fprintf(f, "    likely: %s\n", cause_text(h, cause, sizeof(cause)));
        fprintf(f, "    parts:");
        for (k = 0; k < ePerf_part_count; k++) {
            fprintf(f, "%s %s %.1f", k ? "," : "", part_names[k], h->frame.parts_ms[k]);
        }
        fprintf(f, " ms\n");
        if (h->context[0] != '\0') {
            fprintf(f, "    game: %s\n", h->context);
        }
        for (k = 0; k < h->event_count; k++) {
            fprintf(f, "    event %.2f s: %s (%.2f ms)\n", h->events[k].t_ms / 1000.0, h->events[k].text, h->events[k].dur_ms);
        }
    }
    fclose(f);
}
