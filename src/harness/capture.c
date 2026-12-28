// dethrace-wide: screenshots and recordings (capture.h). The game only copies its picture; a thread of its own writes the files

#include "harness/capture.h"
#include "capfiles.h"
#include "capmf.h"
#include "capsound.h"
#include "capthread.h"

#include "harness/hooks.h"
#include "harness/os.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __EMSCRIPTEN__

void Capture_Frame(const unsigned char* pPixels, int pWidth, int pHeight, int pRow_bytes, int pIs_565, const unsigned int* pPalette) {
}

unsigned Capture_RequestShot(int pScale, int pSave) {
    return 0;
}

unsigned Capture_ShotSerial(void) {
    return 0;
}

const unsigned char* Capture_ShotPng(size_t* pLength, const char** pPath, int* pWidth, int* pHeight) {
    return NULL;
}

const char* Capture_TakeNotice(void) {
    return NULL;
}

void Capture_NewPath(char* pOut, size_t pSize, const char* pExt) {

    if (pSize > 0) {
        pOut[0] = 0; // no files in the web build
    }
}

int Capture_ListFiles(tCapture_file* pOut, int pMax) {
    return 0;
}

int Capture_FindFile(const char* pName, char* pPath, size_t pSize) {
    return 0;
}

int Capture_ReadFile(const char* pName, long pOffset, long pLength, unsigned char* pBuf, long* pGot, long* pTotal, char* pError, size_t pError_size) {
    snprintf(pError, pError_size, "Files are not available in the web build.");
    return 0;
}

int Capture_Start(const char* pMedia, double pSeconds, int pScale, char* pMessage, size_t pMessage_size) {
    snprintf(pMessage, pMessage_size, "Recording is not available in the web build.");
    return 0;
}

int Capture_Stop(char* pMessage, size_t pMessage_size) {
    snprintf(pMessage, pMessage_size, "No recording is running.");
    return 0;
}

int Capture_Active(void) {
    return 0;
}

int Capture_Task(void (*pWork)(void*), void* pArg) {
    return 0;
}

void Capture_TaskLock(void) {
}

void Capture_TaskUnlock(void) {
}

void Capture_SetNotice(const char* pText) {
}

void Capture_SoundReady(int pReady) {
}

void Capture_Sound(const short* pFrames, unsigned pCount) {
}

void Capture_Status(char* pMessage, size_t pMessage_size) {
    snprintf(pMessage, pMessage_size, "Capturing is not available in the web build.");
}

#else

#ifndef _WIN32
#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>
#endif

#define GIF_FPS 25
#define VIDEO_FPS 30
#define GIF_MAX_SECONDS 120
#define VIDEO_MAX_SECONDS 900

/* ---------------------------------------------------------------------------------------------------------------- */
/* the worker: all encoding and file writing happens here, so the game never waits for it                             */
/* ---------------------------------------------------------------------------------------------------------------- */

enum { KIND_GIF,
    KIND_FFMPEG,
    KIND_MF };
enum { JOB_START,
    JOB_FRAME,
    JOB_SHOT,
    JOB_STOP,
    JOB_QUIT };

typedef struct tJob {
    struct tJob* next;
    int type;
    tImg img;
    unsigned pts_ms;
    int kind;
    int fps;
    char path[512];
    char ffmpeg[400];
    tSound* sound; /* JOB_START: belongs to the worker from then on */
    size_t bytes;
    int save;
} tJob;

static tMutex gLock;
static tCond gWake;
static tThread gThread;
static int gThread_started;
static tJob* gQueue_head;
static tJob* gQueue_tail;
static int gQueue_frames;
static size_t gQueue_bytes;

/* results, guarded by gLock */
static tBytes gShot_png;
static char gShot_path[512];
static int gShot_w;
static int gShot_h;
static unsigned gShot_serial;
static char gLast_text[1400] = "No recording yet.";
static char gNotice[80];
static int gSaving; /* jobs of a recording still to finish */

/* the game thread's side */
static int gShot_wanted;
static int gShot_scale = 1;
static int gShot_save = 1;

typedef struct {
    int active;
    int kind;
    int started; /* the first frame has come */
    char path[512];
    unsigned start_ms;
    unsigned next_index;
    unsigned limit_ms;
    int fps;
    int scale;
} tRec;

static tRec gRec;
static int gExit_hooked;

/* worker-only state of the recording that is written */
typedef struct {
    int on;
    int kind;
    int fps;
    int opened;
    int failed;
    char path[512];
    char ffmpeg[400];
    FILE* f;
    int w;
    int h;
    unsigned frames;
    unsigned last_pts;
    unsigned char* rgb;
    tImg prev;
    int has_prev;
    unsigned prev_pts;
    tSound* sound;                    /* NULL: a video without sound */
    tBytes pcm;                       /* taken, not written yet */
    unsigned long long sound_written; /* samples */
    FILE* sound_f;                    /* ffmpeg: the sound goes to a file of its own first */
#ifdef _WIN32
    tMfVideo mf;
#endif
} tWork;

static tWork W;

static void SetNotice(const char* text) {

    snprintf(gNotice, sizeof(gNotice), "%s", text);
}

static void WriteRgb(const tImg* img) {
    int x;
    int y;

    for (y = 0; y < W.h; y++) {
        for (x = 0; x < W.w; x++) {
            if (img->ch == 1) {
                const unsigned char* c = img->pal + img->px[(size_t)y * img->w + x] * 3;

                W.rgb[x * 3] = c[0];
                W.rgb[x * 3 + 1] = c[1];
                W.rgb[x * 3 + 2] = c[2];
            } else {
                memcpy(W.rgb + x * 3, img->px + ((size_t)y * img->w + x) * 3, 3);
            }
        }
        if (fwrite(W.rgb, 1, (size_t)W.w * 3, W.f) != (size_t)W.w * 3) {
            W.failed = 1;
            return;
        }
    }
}

/* The sound of a video, up to the end of the last picture that was written. The newest bit may still be on its way: it comes with the next
 * picture. At the end there is sound (or silence) up to the last picture. */
static void WriteSound(int last) {
    unsigned long long to = (unsigned long long)W.frames * SOUND_RATE / W.fps;
    unsigned long long n;

    if (W.sound == NULL || W.failed) {
        return;
    }
    CapSound_Take(W.sound, &W.pcm, last ? to : to > SOUND_SLACK * 2 ? to - SOUND_SLACK * 2
                                                                    : 0);
    n = W.pcm.n / SOUND_FRAME;
    if (W.sound_written + n > to) {
        n = to > W.sound_written ? to - W.sound_written : 0;
    }
    if (n == 0) {
        return;
    }
#ifdef _WIN32
    if (W.kind == KIND_MF && !MfWriteSound(&W.mf, W.pcm.d, (unsigned)n, W.sound_written)) {
        W.failed = 1;
    }
#endif
    if (W.sound_f != NULL) {
        fwrite(W.pcm.d, SOUND_FRAME, (size_t)n, W.sound_f); /* an error shows when the file is closed */
    }
    W.sound_written += n;
    W.pcm.n -= (size_t)n * SOUND_FRAME;
    memmove(W.pcm.d, W.pcm.d + (size_t)n * SOUND_FRAME, W.pcm.n);
}

/* No sound for this video (any more) */
static void DropSound(void) {

    CapSound_End(W.sound);
    CapSound_Free(W.sound);
    W.sound = NULL;
}

/* The names of the two halves of a video that ffmpeg makes: the pictures and the sound */
static void PartName(char* out, size_t size, const char* ext) {

    snprintf(out, size, "%s.%s", W.path, ext);
}

/* one picture of a video, as frame number "index" */
static void WriteVideoFrame(const tImg* img, unsigned index) {

    if (W.failed) {
        return;
    }
#ifdef _WIN32
    if (W.kind == KIND_MF) {
        LONGLONG step = 10000000LL / W.fps;

        if (!MfWrite(&W.mf, img, (LONGLONG)index * 10000000LL / W.fps, step)) {
            W.failed = 1;
        }
        W.frames++;
        WriteSound(0);
        return;
    }
#endif
    WriteRgb(img);
    W.frames++;
    WriteSound(0);
}

static FILE* OpenPipe(const char* command) {
#ifdef _WIN32
    char quoted[2600];

    snprintf(quoted, sizeof(quoted), "\"%s\"", command); /* cmd takes the outermost quotes away */
    command = quoted;
#endif
    return CAP_POPEN(command, CAP_POPEN_WRITE);
}

/* ffmpeg: puts the pictures and the sound together. Without success the pictures alone are the video. Returns 1 if there is sound. */
static int JoinSound(void) {
    char pictures[540];
    char sound[540];
    char cmd[2560];
    FILE* f;
    int ok = 0;

    PartName(pictures, sizeof(pictures), "part");
    PartName(sound, sizeof(sound), "pcm");
    if (W.sound_f != NULL) {
        ok = !ferror(W.sound_f);
        ok = fclose(W.sound_f) == 0 && ok;
        W.sound_f = NULL;
    }
    if (ok && !W.failed && W.frames > 0) {
        snprintf(cmd, sizeof(cmd), "\"%s\" -y -loglevel error -i \"%s\" -f s16le -ar %d -ac 2 -i \"%s\" -map 0:v -map 1:a -c:v copy -c:a aac -b:a 192k -movflags +faststart \"%s\"",
            W.ffmpeg, pictures, SOUND_RATE, sound, W.path);
        f = OpenPipe(cmd);
        ok = f != NULL && CAP_PCLOSE(f) == 0;
    } else {
        ok = 0;
    }
    if (ok) {
        remove(pictures);
    } else {
        remove(W.path);
        rename(pictures, W.path);
    }
    remove(sound);
    return ok;
}

static void OpenOutput(const tImg* img) {

    W.opened = 1;
    if (W.kind == KIND_GIF) {
        W.w = img->w;
        W.h = img->h;
        W.f = fopen(W.path, "wb");
        if (W.f == NULL) {
            W.failed = 1;
            return;
        }
        Image_GifBegin(W.f, W.w, W.h);
    } else if (W.kind == KIND_FFMPEG) {
        char cmd[1400];
        char pictures[540];

        W.w = img->w & ~1;
        W.h = img->h & ~1;
        snprintf(pictures, sizeof(pictures), "%s", W.path);
        if (W.sound != NULL) {
            char sound[540];

            PartName(sound, sizeof(sound), "pcm");
            W.sound_f = fopen(sound, "wb");
            if (W.sound_f == NULL) {
                DropSound();
            } else {
                PartName(pictures, sizeof(pictures), "part");
            }
        }
        snprintf(cmd, sizeof(cmd), "\"%s\" -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i - -c:v libx264 -pix_fmt yuv420p -preset veryfast -crf 23 -f mp4 \"%s\"",
            W.ffmpeg, W.w, W.h, W.fps, pictures);
#ifndef _WIN32
        signal(SIGPIPE, SIG_IGN); /* ffmpeg going away must not kill the game */
#endif
        W.f = OpenPipe(cmd);
        W.rgb = (unsigned char*)malloc((size_t)W.w * 3);
        if (W.f == NULL || W.rgb == NULL) {
            W.failed = 1;
        }
    } else {
#ifdef _WIN32
        W.w = img->w & ~1;
        W.h = img->h & ~1;
        if (!MfOpen(&W.mf, W.path, W.w, W.h, W.fps, W.sound != NULL)) {
            W.failed = 1;
        } else if (!W.mf.sound) {
            DropSound();
        }
#else
        W.failed = 1;
#endif
    }
}

static void FinishWork(const char* why) {
    long size = -1;
    int sound = 0;

    if (!W.on) {
        return;
    }
    if (W.opened && !W.failed && W.has_prev) {
        /* the picture that was last seen stays for one more frame */
        if (W.kind == KIND_GIF) {
            tImg* p = &W.prev;

            Image_GifFrame(W.f, p, 4);
        } else {
            WriteVideoFrame(&W.prev, W.frames);
            WriteSound(1);
        }
    }
    if (W.has_prev) {
        Image_Free(&W.prev);
        W.has_prev = 0;
    }
    if (W.kind == KIND_GIF) {
        if (W.f != NULL) {
            fputc(0x3B, W.f);
            fclose(W.f);
        }
    } else if (W.kind == KIND_FFMPEG) {
        if (W.f != NULL) {
            CAP_PCLOSE(W.f);
        }
        if (W.sound_f != NULL) {
            sound = JoinSound();
        }
    }
#ifdef _WIN32
    if (W.kind == KIND_MF) {
        sound = W.mf.sound;
        MfClose(&W.mf);
    }
#endif
    W.f = NULL;
    free(W.rgb);
    W.rgb = NULL;
    CapSound_Free(W.sound);
    free(W.pcm.d);
    if (W.opened) {
        FILE* t = fopen(W.path, "rb");

        if (t != NULL) {
            fseek(t, 0, SEEK_END);
            size = ftell(t);
            fclose(t);
        }
    }
    MUTEX_LOCK(&gLock);
    if (!W.opened || W.frames == 0 || W.failed) {
        snprintf(gLast_text, sizeof(gLast_text), "Recording ended (%s) but %s.", why, W.failed ? "the file could not be written" : "no frame came, nothing saved");
        SetNotice("Recording failed");
    } else {
        snprintf(gLast_text, sizeof(gLast_text), "Recording saved (%s): %s (%s%s, %dx%d, %u frames, %.1f s, %ld KB)", why, W.path,
            W.kind == KIND_GIF ? "gif" : "video", W.kind == KIND_GIF ? "" : sound ? " with sound"
                                                                                  : " without sound",
            W.w, W.h, W.frames, W.last_pts / 1000.0, size > 0 ? size / 1024 : 0);
        SetNotice(W.kind == KIND_GIF ? "Gif saved" : "Video saved");
    }
    if (gSaving > 0) {
        gSaving--;
    }
    MUTEX_UNLOCK(&gLock);
    memset(&W, 0, sizeof(W));
}

static void WorkFrame(tJob* job) {

    if (!W.on || W.failed) {
        Image_Free(&job->img);
        return;
    }
    if (!W.opened) {
        OpenOutput(&job->img);
        if (W.failed) {
            Image_Free(&job->img);
            return;
        }
    }
    Image_Fit(&job->img, W.kind == KIND_GIF ? W.w : W.w, W.h);
    W.last_pts = job->pts_ms;
    if (W.kind == KIND_GIF) {
        if (W.has_prev) {
            int cs = (int)((job->pts_ms - W.prev_pts) / 10);

            Image_GifFrame(W.f, &W.prev, cs < 2 ? 2 : cs);
            W.frames++;
            Image_Free(&W.prev);
        }
        W.prev = job->img;
        W.has_prev = 1;
        W.prev_pts = job->pts_ms;
    } else {
        /* constant frame rate: a frame the game could not deliver in time is the previous picture again */
        unsigned target = (unsigned)((unsigned long long)job->pts_ms * W.fps / 1000u);

        if (W.has_prev) {
            if (W.frames > target) {
                Image_Free(&job->img);
                return;
            }
            while (W.frames < target && !W.failed) {
                WriteVideoFrame(&W.prev, W.frames);
            }
            Image_Free(&W.prev);
        }
        WriteVideoFrame(&job->img, W.frames);
        W.prev = job->img;
        W.has_prev = 1;
        W.prev_pts = job->pts_ms;
    }
}

static void WorkShot(tJob* job) {
    tBytes png = { 0, 0, 0 };
    char path[512];
    FILE* f;

    Image_Png(&job->img, &png);
    path[0] = 0;
    if (job->save) {
        Capture_NewPath(path, sizeof(path), "png");
        f = fopen(path, "wb");
        if (f != NULL) {
            fwrite(png.d, 1, png.n, f);
            fclose(f);
        } else {
            path[0] = 0;
        }
    }
    MUTEX_LOCK(&gLock);
    free(gShot_png.d);
    gShot_png = png;
    snprintf(gShot_path, sizeof(gShot_path), "%s", path);
    gShot_w = job->img.w;
    gShot_h = job->img.h;
    gShot_serial++;
    if (job->save) {
        SetNotice("Screenshot saved");
    }
    MUTEX_UNLOCK(&gLock);
    Image_Free(&job->img);
}

#ifdef _WIN32
static DWORD WINAPI WorkerMain(LPVOID arg)
#else
static void* WorkerMain(void* arg)
#endif
{
    (void)arg;
    for (;;) {
        tJob* job;

        MUTEX_LOCK(&gLock);
        while (gQueue_head == NULL) {
            COND_WAIT(&gWake, &gLock);
        }
        job = gQueue_head;
        gQueue_head = job->next;
        if (gQueue_head == NULL) {
            gQueue_tail = NULL;
        }
        if (job->type == JOB_FRAME) {
            gQueue_frames--;
        }
        gQueue_bytes -= job->bytes;
        MUTEX_UNLOCK(&gLock);

        switch (job->type) {
        case JOB_START:
            memset(&W, 0, sizeof(W));
            W.on = 1;
            W.kind = job->kind;
            W.fps = job->fps;
            snprintf(W.path, sizeof(W.path), "%s", job->path);
            W.sound = job->sound;
            snprintf(W.ffmpeg, sizeof(W.ffmpeg), "%s", job->ffmpeg);
            break;
        case JOB_FRAME:
            WorkFrame(job);
            break;
        case JOB_SHOT:
            WorkShot(job);
            break;
        case JOB_STOP:
            FinishWork(job->kind == 1 ? "the game ended" : "stopped");
            break;
        case JOB_QUIT:
            free(job);
#ifdef _WIN32
            return 0;
#else
            return NULL;
#endif
        }
        free(job);
    }
}

static void StartWorker(void) {

    if (gThread_started) {
        return;
    }
    MUTEX_INIT(&gLock);
    COND_INIT(&gWake);
#ifdef _WIN32
    gThread = CreateThread(NULL, 0, WorkerMain, NULL, 0, NULL);
    gThread_started = gThread != NULL;
#else
    gThread_started = pthread_create(&gThread, NULL, WorkerMain, NULL) == 0;
#endif
}

#define QUEUE_MAX_FRAMES 30
#define QUEUE_MAX_BYTES ((size_t)200 * 1024 * 1024)

/* Hands a job to the worker. Frames are dropped (not waited for) when the worker is behind; returns 0 then. */
static int Enqueue(tJob* job) {
    int ok = 1;

    MUTEX_LOCK(&gLock);
    if (job->type == JOB_FRAME && (gQueue_frames >= QUEUE_MAX_FRAMES || gQueue_bytes + job->bytes > QUEUE_MAX_BYTES)) {
        ok = 0;
    } else {
        job->next = NULL;
        if (gQueue_tail != NULL) {
            gQueue_tail->next = job;
        } else {
            gQueue_head = job;
        }
        gQueue_tail = job;
        if (job->type == JOB_FRAME) {
            gQueue_frames++;
        }
        gQueue_bytes += job->bytes;
        COND_SIGNAL(&gWake);
    }
    MUTEX_UNLOCK(&gLock);
    if (!ok) {
        Image_Free(&job->img);
        free(job);
    }
    return ok;
}

/* Never NULL: without the few bytes for a job nothing else in the game would work either */
static tJob* NewJob(int type) {
    tJob* j = (tJob*)calloc(1, sizeof(tJob));

    if (j == NULL) {
        fprintf(stderr, "No memory left\n");
        abort();
    }
    j->type = type;
    return j;
}

static void StopRecording(int game_ending) {
    tJob* job;

    if (!gRec.active) {
        return;
    }
    gRec.active = 0;
    CapSound_End(NULL);
    job = NewJob(JOB_STOP);
    job->kind = game_ending;
    Enqueue(job);
}

/* one long piece of work beside the recordings (saving telemetry) */
static tMutex gTask_lock;
static tThread gTask_thread;
static int gTask_ready;   /* the lock exists; game thread only */
static int gTask_started; /* the thread is to be joined; game thread only */
static int gTask_done;    /* guarded by gTask_lock */
static void (*gTask_work)(void*);
static void* gTask_arg;

#ifdef _WIN32
static DWORD WINAPI TaskMain(LPVOID arg)
#else
static void* TaskMain(void* arg)
#endif
{
    (void)arg;
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#elif defined(__linux__)
    setpriority(PRIO_PROCESS, 0, 10); /* on Linux this is the calling thread only */
#endif
    gTask_work(gTask_arg);
    MUTEX_LOCK(&gTask_lock);
    gTask_done = 1;
    MUTEX_UNLOCK(&gTask_lock);
#ifdef _WIN32
    return 0;
#else
    return NULL;
#endif
}

static void JoinTask(void) {

    if (gTask_started) {
#ifdef _WIN32
        WaitForSingleObject(gTask_thread, 60000);
        CloseHandle(gTask_thread);
#else
        pthread_join(gTask_thread, NULL);
#endif
        gTask_started = 0;
    }
}

static void ExitHook(void) {
    tJob* job;

    JoinTask();

    StopRecording(1);
    if (gThread_started) {
        /* the worker finishes everything that is queued (the recording is closed properly), then ends */
        job = NewJob(JOB_QUIT);
        Enqueue(job);
#ifdef _WIN32
        WaitForSingleObject(gThread, 60000);
#else
        pthread_join(gThread, NULL);
#endif
        gThread_started = 0;
    }
}

static int QueueShot(const unsigned char* pixels, int width, int height, int row_bytes, int is_565, const unsigned int* palette, int scale, int save) {
    tJob* job = NewJob(JOB_SHOT);

    job->save = save;

    if (!Image_Make(&job->img, pixels, width, height, row_bytes, is_565, palette, scale)) {
        free(job);
        return 0;
    }
    job->bytes = (size_t)job->img.w * job->img.h * job->img.ch;
    Enqueue(job);
    return 1;
}

void Capture_Frame(const unsigned char* pPixels, int pWidth, int pHeight, int pRow_bytes, int pIs_565, const unsigned int* pPalette) {

    if (pPixels == NULL || (!gShot_wanted && !gRec.active)) {
        return;
    }
    if (gShot_wanted) {
        gShot_wanted = 0;
        if (!QueueShot(pPixels, pWidth, pHeight, pRow_bytes, pIs_565, pPalette, gShot_scale, gShot_save)) {
            MUTEX_LOCK(&gLock);
            gShot_serial++; /* nothing to show, but nobody waits for ever */
            MUTEX_UNLOCK(&gLock);
        }
    }
    if (gRec.active) {
        unsigned now = Capture_Now();
        unsigned elapsed;
        unsigned index;
        unsigned max_ms = (gRec.kind == KIND_GIF ? GIF_MAX_SECONDS : VIDEO_MAX_SECONDS) * 1000u;

        if (!gRec.started) {
            gRec.started = 1;
            gRec.start_ms = now; /* the clock starts with the first frame */
            CapSound_Begin(now);
        }
        elapsed = now - gRec.start_ms;
        if (gRec.limit_ms && elapsed >= gRec.limit_ms) {
            StopRecording(0);
            return;
        }
        if (elapsed >= max_ms) {
            StopRecording(0);
            return;
        }
        index = (unsigned)((unsigned long long)elapsed * gRec.fps / 1000u);
        if (index >= gRec.next_index) {
            tJob* job = NewJob(JOB_FRAME);

            if (Image_Make(&job->img, pPixels, pWidth, pHeight, pRow_bytes, pIs_565, pPalette, gRec.scale)) {
                job->pts_ms = elapsed;
                job->bytes = (size_t)job->img.w * job->img.h * job->img.ch;
                Enqueue(job);
            } else {
                free(job);
            }
            gRec.next_index = index + 1;
        }
    }
}

unsigned Capture_RequestShot(int pScale, int pSave) {
    unsigned serial;

    StartWorker();
    gShot_scale = pScale < 1 ? 1 : pScale > 4 ? 4
                                              : pScale;
    gShot_save = pSave;
    gShot_wanted = 1;
    if (!gExit_hooked) {
        atexit(ExitHook);
        gExit_hooked = 1;
    }
    MUTEX_LOCK(&gLock);
    serial = gShot_serial + 1;
    MUTEX_UNLOCK(&gLock);
    return serial;
}

unsigned Capture_ShotSerial(void) {
    unsigned serial;

    if (!gThread_started) {
        return 0;
    }
    MUTEX_LOCK(&gLock);
    serial = gShot_serial;
    MUTEX_UNLOCK(&gLock);
    return serial;
}

const unsigned char* Capture_ShotPng(size_t* pLength, const char** pPath, int* pWidth, int* pHeight) {
    static tBytes copy;
    static char path[512];

    if (!gThread_started) {
        return NULL;
    }
    MUTEX_LOCK(&gLock);
    if (gShot_png.n == 0) {
        MUTEX_UNLOCK(&gLock);
        return NULL;
    }
    copy.n = 0;
    Bytes_Add(&copy, gShot_png.d, gShot_png.n);
    snprintf(path, sizeof(path), "%s", gShot_path);
    *pWidth = gShot_w;
    *pHeight = gShot_h;
    MUTEX_UNLOCK(&gLock);
    *pLength = copy.n;
    *pPath = path;
    return copy.d;
}

int Capture_Start(const char* pMedia, double pSeconds, int pScale, char* pMessage, size_t pMessage_size) {
    int video = pMedia != NULL && strcmp(pMedia, "video") == 0;
    const char* how = "";
    tJob* job;

    if (gRec.active) {
        snprintf(pMessage, pMessage_size, "A recording is already running (%s). Stop it first.", gRec.path);
        return 0;
    }
    if (!video && !(pMedia != NULL && strcmp(pMedia, "gif") == 0)) {
        snprintf(pMessage, pMessage_size, "Unknown media \"%s\": use gif or video.", pMedia ? pMedia : "");
        return 0;
    }
    job = NewJob(JOB_START);
    if (video) {
        const char* ff;

#ifdef _WIN32
        if (MfLoad()) {
            job->kind = KIND_MF;
            how = " (Windows Media Foundation)";
        } else
#endif
            if ((ff = CapFiles_Ffmpeg()) != NULL) {
            job->kind = KIND_FFMPEG;
            snprintf(job->ffmpeg, sizeof(job->ffmpeg), "%s", ff);
            how = " (ffmpeg)";
        } else {
            free(job);
            snprintf(pMessage, pMessage_size, "Video needs the Windows media components or ffmpeg, and neither was found. Record a gif instead.");
            return 0;
        }
    } else {
        job->kind = KIND_GIF;
    }
    memset(&gRec, 0, sizeof(gRec));
    gRec.kind = job->kind;
    gRec.fps = video ? VIDEO_FPS : GIF_FPS;
    gRec.scale = pScale < 1 ? (video ? 1 : 2) : pScale > 4 ? 4
                                                           : pScale;
    gRec.limit_ms = pSeconds > 0 ? (unsigned)(pSeconds * 1000) : 0;
    Capture_NewPath(gRec.path, sizeof(gRec.path), video ? "mp4" : "gif");
    job->fps = gRec.fps;
    snprintf(job->path, sizeof(job->path), "%s", gRec.path);
    StartWorker();
    if (!gThread_started) {
        free(job);
        snprintf(pMessage, pMessage_size, "The recording thread could not be started.");
        return 0;
    }
    MUTEX_LOCK(&gLock);
    gSaving++;
    MUTEX_UNLOCK(&gLock);
    if (video) {
        job->sound = CapSound_New();
    }
    Enqueue(job);
    gRec.active = 1;
    if (!gExit_hooked) {
        atexit(ExitHook);
        gExit_hooked = 1;
    }
    if (gRec.limit_ms) {
        snprintf(pMessage, pMessage_size, "Recording %s%s for %.1f s into %s", video ? "video" : "gif", how, pSeconds, gRec.path);
    } else {
        snprintf(pMessage, pMessage_size, "Recording %s%s into %s until it is stopped (at the latest after %d s, or when the game ends).", video ? "video" : "gif", how,
            gRec.path, video ? VIDEO_MAX_SECONDS : GIF_MAX_SECONDS);
    }
    return 1;
}

int Capture_Stop(char* pMessage, size_t pMessage_size) {

    if (!gRec.active) {
        snprintf(pMessage, pMessage_size, "No recording is running. ");
        Capture_Status(pMessage + strlen(pMessage), pMessage_size - strlen(pMessage));
        return 0;
    }
    StopRecording(0);
    snprintf(pMessage, pMessage_size, "Stopped. The file is being finished in the background: %s (ask for the status to see when it is saved).", gRec.path);
    return 1;
}

int Capture_Active(void) {

    return gRec.active;
}

int Capture_Task(void (*pWork)(void*), void* pArg) {

    StartWorker(); /* for the messages */
    if (!gExit_hooked) {
        atexit(ExitHook);
        gExit_hooked = 1;
    }
    if (!gTask_ready) {
        MUTEX_INIT(&gTask_lock);
        gTask_ready = 1;
    }
    if (gTask_started) {
        int done;

        MUTEX_LOCK(&gTask_lock);
        done = gTask_done;
        MUTEX_UNLOCK(&gTask_lock);
        if (!done) {
            return 0;
        }
        JoinTask();
    }
    gTask_done = 0;
    gTask_work = pWork;
    gTask_arg = pArg;
#ifdef _WIN32
    gTask_thread = CreateThread(NULL, 0, TaskMain, NULL, 0, NULL);
    gTask_started = gTask_thread != NULL;
#else
    gTask_started = pthread_create(&gTask_thread, NULL, TaskMain, NULL) == 0;
#endif
    return gTask_started;
}

void Capture_TaskLock(void) {

    if (gTask_ready) {
        MUTEX_LOCK(&gTask_lock);
    }
}

void Capture_TaskUnlock(void) {

    if (gTask_ready) {
        MUTEX_UNLOCK(&gTask_lock);
    }
}

void Capture_SetNotice(const char* pText) {

    if (gThread_started) {
        MUTEX_LOCK(&gLock);
        SetNotice(pText);
        MUTEX_UNLOCK(&gLock);
    }
}

int Capture_IsWriting(const char* pName) {
    int writing;

    if (!gThread_started) {
        return 0;
    }
    MUTEX_LOCK(&gLock);
    writing = (gRec.active || gSaving > 0) && strstr(gRec.path, pName) != NULL;
    MUTEX_UNLOCK(&gLock);
    return writing;
}

void Capture_Status(char* pMessage, size_t pMessage_size) {

    if (gRec.active) {
        snprintf(pMessage, pMessage_size, "Recording %s into %s.", gRec.kind == KIND_GIF ? "gif" : "video", gRec.path);
    } else if (gThread_started) {
        MUTEX_LOCK(&gLock);
        if (gSaving > 0) {
            snprintf(pMessage, pMessage_size, "Saving %s ...", gRec.path);
        } else {
            snprintf(pMessage, pMessage_size, "%s", gLast_text);
        }
        MUTEX_UNLOCK(&gLock);
    } else {
        snprintf(pMessage, pMessage_size, "%s", gLast_text);
    }
}

const char* Capture_TakeNotice(void) {
    static char text[80];

    if (!gThread_started) {
        return NULL;
    }
    MUTEX_LOCK(&gLock);
    snprintf(text, sizeof(text), "%s", gNotice);
    gNotice[0] = 0;
    MUTEX_UNLOCK(&gLock);
    return text[0] ? text : NULL;
}

#endif /* __EMSCRIPTEN__ */
