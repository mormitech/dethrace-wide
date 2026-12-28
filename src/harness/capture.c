#include "harness/capture.h"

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

#ifdef _WIN32
#define COBJMACROS
#include <direct.h>
#include <windows.h>
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#define CAP_POPEN _popen
#define CAP_PCLOSE _pclose
#define CAP_POPEN_WRITE "wb"
#define CAP_POPEN_READ "r"
#else
#include <dirent.h>
#include <pthread.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#define CAP_POPEN popen
#define CAP_PCLOSE pclose
#define CAP_POPEN_WRITE "w"
#define CAP_POPEN_READ "r"
#endif

#define GIF_FPS 25
#define VIDEO_FPS 30
#define GIF_MAX_SECONDS 120
#define VIDEO_MAX_SECONDS 900

/* ---------------------------------------------------------------------------------------------------------------- */
/* bytes, pictures                                                                                                    */
/* ---------------------------------------------------------------------------------------------------------------- */

typedef struct {
    unsigned char* d;
    size_t n;
    size_t cap;
} tBytes;

static void BAdd(tBytes* b, const void* p, size_t n) {

    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->n + n) {
            cap *= 2;
        }
        b->d = (unsigned char*)realloc(b->d, cap);
        b->cap = cap;
    }
    memcpy(b->d + b->n, p, n);
    b->n += n;
}

static void BByte(tBytes* b, int v) {
    unsigned char c = (unsigned char)v;

    BAdd(b, &c, 1);
}

static void BU32BE(tBytes* b, unsigned v) {

    BByte(b, (int)(v >> 24));
    BByte(b, (int)(v >> 16));
    BByte(b, (int)(v >> 8));
    BByte(b, (int)v);
}

typedef struct {
    int w;
    int h;
    int ch; /* 1 = palette index, 3 = RGB */
    unsigned char* px;
    unsigned char pal[768];
} tImg;

/* A copy of the frame, optionally shrunk by an integer factor (nearest pixel) */
static int MakeImage(tImg* img, const unsigned char* pixels, int width, int height, int row_bytes, int is_565, const unsigned int* palette, int scale) {
    int x;
    int y;
    int i;

    if (scale < 1) {
        scale = 1;
    }
    if (scale > 4) {
        scale = 4;
    }
    img->w = width / scale;
    img->h = height / scale;
    img->ch = is_565 || palette == NULL ? 3 : 1;
    if (img->w < 1 || img->h < 1) {
        return 0;
    }
    img->px = (unsigned char*)malloc((size_t)img->w * img->h * img->ch);
    if (img->px == NULL) {
        return 0;
    }
    if (img->ch == 1) {
        for (i = 0; i < 256; i++) {
            img->pal[i * 3] = (unsigned char)(palette[i] >> 16);
            img->pal[i * 3 + 1] = (unsigned char)(palette[i] >> 8);
            img->pal[i * 3 + 2] = (unsigned char)palette[i];
        }
    }
    for (y = 0; y < img->h; y++) {
        const unsigned char* src = pixels + (size_t)y * scale * row_bytes;
        unsigned char* dst = img->px + (size_t)y * img->w * img->ch;

        for (x = 0; x < img->w; x++) {
            if (img->ch == 1) {
                dst[x] = src[x * scale];
            } else {
                unsigned v = ((const unsigned short*)src)[x * scale];
                unsigned r = (v >> 11) & 31;
                unsigned g = (v >> 5) & 63;
                unsigned b = v & 31;

                dst[x * 3] = (unsigned char)((r << 3) | (r >> 2));
                dst[x * 3 + 1] = (unsigned char)((g << 2) | (g >> 4));
                dst[x * 3 + 2] = (unsigned char)((b << 3) | (b >> 2));
            }
        }
    }
    return 1;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* PNG (a small deflate with fixed codes: enough to make flat game graphics small)                                    */
/* ---------------------------------------------------------------------------------------------------------------- */

typedef struct {
    tBytes* o;
    unsigned long acc;
    int nb;
} tBits;

static void PutBits(tBits* b, unsigned v, int n) {

    b->acc |= (unsigned long)v << b->nb;
    b->nb += n;
    while (b->nb >= 8) {
        BByte(b->o, (int)(b->acc & 255));
        b->acc >>= 8;
        b->nb -= 8;
    }
}

static unsigned Rev(unsigned v, int n) {
    unsigned r = 0;
    int i;

    for (i = 0; i < n; i++) {
        r = (r << 1) | (v & 1);
        v >>= 1;
    }
    return r;
}

static void PutSym(tBits* b, int sym) {

    if (sym < 144) {
        PutBits(b, Rev(0x30 + sym, 8), 8);
    } else if (sym < 256) {
        PutBits(b, Rev(0x190 + sym - 144, 9), 9);
    } else if (sym < 280) {
        PutBits(b, Rev(sym - 256, 7), 7);
    } else {
        PutBits(b, Rev(0xC0 + sym - 280, 8), 8);
    }
}

static const int kLenBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const int kLenExtra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const int kDistBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const int kDistExtra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

/* zlib stream */
static void Deflate(const unsigned char* src, size_t n, tBytes* out) {
    tBits bits = { out, 0, 0 };
    int* head = (int*)malloc(65536 * sizeof(int));
    size_t i = 0;
    unsigned a = 1;
    unsigned b = 0;
    size_t k;

    BByte(out, 0x78);
    BByte(out, 0x01);
    PutBits(&bits, 1, 1); /* last block */
    PutBits(&bits, 1, 2); /* fixed codes */
    memset(head, 0xff, 65536 * sizeof(int));
    while (i < n) {
        int len = 0;
        int dist = 0;

        if (i + 2 < n) {
            unsigned h = (((unsigned)src[i] << 8) ^ ((unsigned)src[i + 1] << 4) ^ src[i + 2] ^ ((unsigned)src[i] << 13)) & 0xffff;
            int cand = head[h];

            head[h] = (int)i;
            if (cand >= 0 && i - (size_t)cand <= 32768) {
                size_t max = n - i < 258 ? n - i : 258;

                while ((size_t)len < max && src[cand + len] == src[i + len]) {
                    len++;
                }
                dist = (int)(i - (size_t)cand);
            }
        }
        if (len >= 3) {
            int li;
            int di;

            for (li = 28; li > 0 && len < kLenBase[li]; li--) {
            }
            PutSym(&bits, 257 + li);
            if (kLenExtra[li]) {
                PutBits(&bits, (unsigned)(len - kLenBase[li]), kLenExtra[li]);
            }
            for (di = 29; di > 0 && dist < kDistBase[di]; di--) {
            }
            PutBits(&bits, Rev((unsigned)di, 5), 5);
            if (kDistExtra[di]) {
                PutBits(&bits, (unsigned)(dist - kDistBase[di]), kDistExtra[di]);
            }
            for (k = 1; k < (size_t)len; k++) {
                if (i + k + 2 < n) {
                    unsigned h = (((unsigned)src[i + k] << 8) ^ ((unsigned)src[i + k + 1] << 4) ^ src[i + k + 2] ^ ((unsigned)src[i + k] << 13)) & 0xffff;

                    head[h] = (int)(i + k);
                }
            }
            i += (size_t)len;
        } else {
            PutSym(&bits, src[i]);
            i++;
        }
    }
    PutSym(&bits, 256);
    if (bits.nb > 0) {
        PutBits(&bits, 0, 8 - bits.nb);
    }
    for (k = 0; k < n; k++) {
        a = (a + src[k]) % 65521;
        b = (b + a) % 65521;
    }
    BU32BE(out, (b << 16) | a);
    free(head);
}

static unsigned Crc32(const unsigned char* p, size_t n) {
    static unsigned table[256];
    static int ready = 0;
    unsigned c = 0xffffffffu;
    size_t i;

    if (!ready) {
        unsigned k;
        int j;

        for (k = 0; k < 256; k++) {
            unsigned v = k;
            for (j = 0; j < 8; j++) {
                v = (v & 1) ? 0xedb88320u ^ (v >> 1) : v >> 1;
            }
            table[k] = v;
        }
        ready = 1;
    }
    for (i = 0; i < n; i++) {
        c = table[(c ^ p[i]) & 255] ^ (c >> 8);
    }
    return c ^ 0xffffffffu;
}

static void PngChunk(tBytes* out, const char* type, const unsigned char* data, size_t n) {
    tBytes tmp = { 0, 0, 0 };

    BU32BE(out, (unsigned)n);
    BAdd(&tmp, type, 4);
    if (n) {
        BAdd(&tmp, data, n);
    }
    BAdd(out, tmp.d, tmp.n);
    BU32BE(out, Crc32(tmp.d, tmp.n));
    free(tmp.d);
}

static void PngEncode(const tImg* img, tBytes* out) {
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    tBytes ihdr = { 0, 0, 0 };
    tBytes raw = { 0, 0, 0 };
    tBytes z = { 0, 0, 0 };
    size_t stride = (size_t)img->w * img->ch;
    int y;

    BAdd(out, sig, 8);
    BU32BE(&ihdr, (unsigned)img->w);
    BU32BE(&ihdr, (unsigned)img->h);
    BByte(&ihdr, 8);
    BByte(&ihdr, img->ch == 1 ? 3 : 2);
    BByte(&ihdr, 0);
    BByte(&ihdr, 0);
    BByte(&ihdr, 0);
    PngChunk(out, "IHDR", ihdr.d, ihdr.n);
    if (img->ch == 1) {
        PngChunk(out, "PLTE", img->pal, 768);
    }
    raw.d = (unsigned char*)malloc((stride + 1) * img->h);
    raw.n = (stride + 1) * img->h;
    for (y = 0; y < img->h; y++) {
        raw.d[(stride + 1) * y] = 0;
        memcpy(raw.d + (stride + 1) * y + 1, img->px + stride * y, stride);
    }
    Deflate(raw.d, raw.n, &z);
    PngChunk(out, "IDAT", z.d, z.n);
    PngChunk(out, "IEND", NULL, 0);
    free(ihdr.d);
    free(raw.d);
    free(z.d);
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* GIF                                                                                                                */
/* ---------------------------------------------------------------------------------------------------------------- */

#define LZW_HSIZE 9973

typedef struct {
    FILE* f;
    unsigned char block[256];
    int block_n;
    unsigned long acc;
    int nb;
} tGifOut;

static void GifFlushBlock(tGifOut* g) {

    if (g->block_n > 0) {
        fputc(g->block_n, g->f);
        fwrite(g->block, 1, (size_t)g->block_n, g->f);
        g->block_n = 0;
    }
}

static void GifEmit(tGifOut* g, unsigned code, int bits) {

    g->acc |= (unsigned long)code << g->nb;
    g->nb += bits;
    while (g->nb >= 8) {
        g->block[g->block_n++] = (unsigned char)(g->acc & 255);
        g->acc >>= 8;
        g->nb -= 8;
        if (g->block_n == 255) {
            GifFlushBlock(g);
        }
    }
}

static void GifHeader(FILE* f, int w, int h) {
    static const unsigned char netscape[19] = { 0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 0x03, 0x01, 0x00, 0x00, 0x00 };

    fwrite("GIF89a", 1, 6, f);
    fputc(w & 255, f);
    fputc(w >> 8, f);
    fputc(h & 255, f);
    fputc(h >> 8, f);
    fputc(0, f);
    fputc(0, f);
    fputc(0, f);
    fwrite(netscape, 1, sizeof(netscape), f);
}

static void GifFrame(FILE* f, const tImg* img, int delay_cs) {
    tGifOut g;
    int* hkey = (int*)malloc(LZW_HSIZE * sizeof(int));
    int* hval = (int*)malloc(LZW_HSIZE * sizeof(int));
    unsigned char fixed_pal[768];
    const unsigned char* pal = img->pal;
    unsigned char* idx = img->px;
    unsigned char* owned = NULL;
    int n_bits = 9;
    int maxcode = 511;
    int free_ent = 258;
    size_t total = (size_t)img->w * img->h;
    size_t i;
    int prefix;

    if (img->ch == 3) {
        /* no palette: a fixed 3-3-2 palette */
        int p;

        for (p = 0; p < 256; p++) {
            fixed_pal[p * 3] = (unsigned char)(((p >> 5) & 7) * 255 / 7);
            fixed_pal[p * 3 + 1] = (unsigned char)(((p >> 2) & 7) * 255 / 7);
            fixed_pal[p * 3 + 2] = (unsigned char)((p & 3) * 255 / 3);
        }
        pal = fixed_pal;
        owned = (unsigned char*)malloc(total);
        for (i = 0; i < total; i++) {
            owned[i] = (unsigned char)((img->px[i * 3] & 0xe0) | ((img->px[i * 3 + 1] & 0xe0) >> 3) | (img->px[i * 3 + 2] >> 6));
        }
        idx = owned;
    }
    memset(&g, 0, sizeof(g));
    g.f = f;
    /* graphic control extension, then the image with its own palette */
    fputc(0x21, f);
    fputc(0xF9, f);
    fputc(4, f);
    fputc(0, f);
    fputc(delay_cs & 255, f);
    fputc(delay_cs >> 8, f);
    fputc(0, f);
    fputc(0, f);
    fputc(0x2C, f);
    fputc(0, f);
    fputc(0, f);
    fputc(0, f);
    fputc(0, f);
    fputc(img->w & 255, f);
    fputc(img->w >> 8, f);
    fputc(img->h & 255, f);
    fputc(img->h >> 8, f);
    fputc(0x87, f);
    fwrite(pal, 1, 768, f);
    fputc(8, f);

    memset(hkey, 0xff, LZW_HSIZE * sizeof(int));
    GifEmit(&g, 256, n_bits);
    prefix = idx[0];
    for (i = 1; i < total; i++) {
        int c = idx[i];
        int key = (prefix << 8) | c;
        unsigned h = ((unsigned)key * 2654435761u) % LZW_HSIZE;
        int found = -1;

        while (hkey[h] != -1) {
            if (hkey[h] == key) {
                found = hval[h];
                break;
            }
            h = (h + 1) % LZW_HSIZE;
        }
        if (found >= 0) {
            prefix = found;
            continue;
        }
        GifEmit(&g, (unsigned)prefix, n_bits);
        if (free_ent > maxcode) {
            n_bits++;
            maxcode = n_bits == 12 ? 4096 : (1 << n_bits) - 1;
        }
        if (free_ent < 4096) {
            hkey[h] = key;
            hval[h] = free_ent++;
        } else {
            GifEmit(&g, 256, n_bits);
            memset(hkey, 0xff, LZW_HSIZE * sizeof(int));
            n_bits = 9;
            maxcode = 511;
            free_ent = 258;
        }
        prefix = c;
    }
    GifEmit(&g, (unsigned)prefix, n_bits);
    GifEmit(&g, 257, n_bits);
    if (g.nb > 0) {
        GifEmit(&g, 0, 8 - g.nb);
    }
    GifFlushBlock(&g);
    fputc(0, f);
    free(hkey);
    free(hval);
    free(owned);
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* threads                                                                                                            */
/* ---------------------------------------------------------------------------------------------------------------- */

#ifdef _WIN32
typedef CRITICAL_SECTION tMutex;
typedef CONDITION_VARIABLE tCond;
typedef HANDLE tThread;
#define MUTEX_INIT(m) InitializeCriticalSection(m)
#define MUTEX_LOCK(m) EnterCriticalSection(m)
#define MUTEX_UNLOCK(m) LeaveCriticalSection(m)
#define COND_INIT(c) InitializeConditionVariable(c)
#define COND_WAIT(c, m) SleepConditionVariableCS(c, m, INFINITE)
#define COND_SIGNAL(c) WakeConditionVariable(c)
#else
typedef pthread_mutex_t tMutex;
typedef pthread_cond_t tCond;
typedef pthread_t tThread;
#define MUTEX_INIT(m) pthread_mutex_init(m, NULL)
#define MUTEX_LOCK(m) pthread_mutex_lock(m)
#define MUTEX_UNLOCK(m) pthread_mutex_unlock(m)
#define COND_INIT(c) pthread_cond_init(c, NULL)
#define COND_WAIT(c, m) pthread_cond_wait(c, m)
#define COND_SIGNAL(c) pthread_cond_signal(c)
#endif

static unsigned Now(void);

/* ---------------------------------------------------------------------------------------------------------------- */
/* the sound of a video: the audio thread adds what it plays, the worker takes it away                                */
/*                                                                                                                    */
/* The clock of the pictures leads. Sound is counted in samples from the first picture on; where it is missing (the   */
/* sound device was changed or stopped) silence fills the gap, so that sound and picture stay together.                */
/* ---------------------------------------------------------------------------------------------------------------- */

#define SOUND_RATE CAPTURE_SOUND_RATE
#define SOUND_FRAME 4                   /* bytes: two channels of 16 bits */
#define SOUND_SLACK (SOUND_RATE / 5)    /* the sound may be this much off the clock before it is put right */

typedef struct {
    tBytes data;         /* not yet taken by the worker */
    unsigned long long have; /* samples since the first picture, with those that were taken */
    int started;
    unsigned start_ms;
} tSound;

static tMutex gSound_lock;
static int gSound_lock_ready; /* made before the audio thread starts */
static int gSound_there;      /* the game has a sound device; game thread only */
static tSound* gSound;        /* of the recording that runs; guarded by gSound_lock */

static void SoundSilence(tSound* s, unsigned long long samples) {
    static const unsigned char zero[4096];

    s->have += samples;
    while (samples > 0) {
        unsigned n = samples > sizeof(zero) / SOUND_FRAME ? (unsigned)(sizeof(zero) / SOUND_FRAME) : (unsigned)samples;

        BAdd(&s->data, zero, (size_t)n * SOUND_FRAME);
        samples -= n;
    }
}

void Capture_SoundReady(int pReady) {

    if (!gSound_lock_ready) {
        MUTEX_INIT(&gSound_lock);
        gSound_lock_ready = 1;
    }
    gSound_there = pReady;
}

void Capture_Sound(const short* pFrames, unsigned pCount) {

    MUTEX_LOCK(&gSound_lock);
    if (gSound != NULL && gSound->started) {
        unsigned long long now = (unsigned long long)(Now() - gSound->start_ms) * SOUND_RATE / 1000u;

        if (gSound->have == 0 || gSound->have + SOUND_SLACK < now) {
            if (now > gSound->have) {
                SoundSilence(gSound, now - gSound->have);
            }
        }
        if (gSound->have <= now + SOUND_SLACK) {
            BAdd(&gSound->data, pFrames, (size_t)pCount * SOUND_FRAME);
            gSound->have += pCount;
        }
    }
    MUTEX_UNLOCK(&gSound_lock);
}

/* The first picture has come: from now on the sound counts */
static void SoundBegin(unsigned now) {

    if (gSound_lock_ready) {
        MUTEX_LOCK(&gSound_lock);
        if (gSound != NULL) {
            gSound->started = 1;
            gSound->start_ms = now;
        }
        MUTEX_UNLOCK(&gSound_lock);
    }
}

/* The recording that runs (NULL), or this one if it still does, gets no more sound; what there is belongs to the worker alone */
static void SoundEnd(const tSound* s) {

    if (gSound_lock_ready) {
        MUTEX_LOCK(&gSound_lock);
        if (s == NULL || s == gSound) {
            gSound = NULL;
        }
        MUTEX_UNLOCK(&gSound_lock);
    }
}

static void SoundFree(tSound* s) {

    if (s != NULL) {
        free(s->data.d);
        free(s);
    }
}

/* Moves the sound that has come to "out". Whatever happens there is sound up to sample "least" then. */
static void SoundTake(tSound* s, tBytes* out, unsigned long long least) {

    MUTEX_LOCK(&gSound_lock);
    if (s->have < least) {
        SoundSilence(s, least - s->have);
    }
    if (s->data.n > 0) {
        BAdd(out, s->data.d, s->data.n);
        s->data.n = 0;
    }
    MUTEX_UNLOCK(&gSound_lock);
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* files, ffmpeg                                                                                                      */
/* ---------------------------------------------------------------------------------------------------------------- */

static unsigned Now(void) {

    return gHarness_platform.GetTicks != NULL ? (unsigned)gHarness_platform.GetTicks() : 0u;
}

static const char* CaptureDir(void) {
    static char dir[256];

    if (dir[0] == 0) {
        const char* base = getenv("TMPDIR");

        if (base == NULL || base[0] == 0) {
            base = getenv("TEMP");
        }
        if (base == NULL || base[0] == 0) {
            base = "/tmp";
        }
        snprintf(dir, sizeof(dir), "%.200s%sdethrace-captures", base, (base[strlen(base) - 1] == '/' || base[strlen(base) - 1] == '\\') ? "" : "/");
#ifdef _WIN32
        _mkdir(dir);
#else
        mkdir(dir, 0755);
#endif
    }
    return dir;
}

/* Telemetry (csv) is to be kept: it goes to the folder of the settings and saved games, which nobody empties, not to the temp folder */
static const char* TelemetryDir(void) {
    static char dir[400];

    if (dir[0] == 0) {
        char base[1024] = "";
        size_t n;

        if (OS_GetPrefPath(base, "dethrace") != 0 || base[0] == 0 || (n = strlen(base)) > 300) {
            return CaptureDir();
        }
        snprintf(dir, sizeof(dir), "%.300s%stelemetry", base, (base[n - 1] == '/' || base[n - 1] == '\\') ? "" : "/");
#ifdef _WIN32
        _mkdir(dir);
#else
        mkdir(dir, 0755);
#endif
    }
    return dir;
}

void Capture_NewPath(char* out, size_t size, const char* ext) {
    time_t t = time(NULL);
    struct tm* tm = localtime(&t);
    char stamp[32] = "00000000-000000";
    static unsigned counter;

    if (tm != NULL) {
        strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm);
    }
    if (strcmp(ext, "csv") == 0) {
        snprintf(out, size, "%s/carma-telemetry-%s-%u.%s", TelemetryDir(), stamp, ++counter, ext);
    } else {
        snprintf(out, size, "%s/carma-%s-%u.%s", CaptureDir(), stamp, ++counter, ext);
    }
}

/* ffmpeg: the usual places, then the PATH (looked at without starting anything) */
static int FileExists(const char* p) {
#ifdef _WIN32
    DWORD a = GetFileAttributesA(p);

    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
    return access(p, X_OK) == 0;
#endif
}

static const char* FindFfmpeg(void) {
    static char found[400];
    static int searched = 0;

    if (!searched) {
        const char* path = getenv("PATH");
#ifdef _WIN32
        const char sep = ';';
        const char* exe = "ffmpeg.exe";
#else
        static const char* places[] = { "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg", NULL };
        const char sep = ':';
        const char* exe = "ffmpeg";
        int i;

        for (i = 0; places[i] && !found[0]; i++) {
            if (FileExists(places[i])) {
                snprintf(found, sizeof(found), "%s", places[i]);
            }
        }
#endif
        while (path != NULL && *path && !found[0]) {
            const char* end = strchr(path, sep);
            size_t n = end ? (size_t)(end - path) : strlen(path);
            char cand[400];

            if (n > 0 && n < 300) {
                snprintf(cand, sizeof(cand), "%.*s/%s", (int)n, path, exe);
                if (FileExists(cand)) {
                    snprintf(found, sizeof(found), "%s", cand);
                }
            }
            path = end ? end + 1 : NULL;
        }
        searched = 1;
    }
    return found[0] ? found : NULL;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* Media Foundation (Windows): H.264 mp4 without ffmpeg. The DLLs are loaded when needed, so the game also starts on a      */
/* Windows without the media pack.                                                                                      */
/* ---------------------------------------------------------------------------------------------------------------- */

#ifdef _WIN32

typedef struct {
    int ready;
    HMODULE mfplat;
    HMODULE mfrw;
    HRESULT(WINAPI* MFStartup)(ULONG, DWORD);
    HRESULT(WINAPI* MFShutdown)(void);
    HRESULT(WINAPI* MFCreateMediaType)(IMFMediaType**);
    HRESULT(WINAPI* MFCreateSample)(IMFSample**);
    HRESULT(WINAPI* MFCreateMemoryBuffer)(DWORD, IMFMediaBuffer**);
    HRESULT(WINAPI* MFCreateAttributes)(IMFAttributes**, UINT32);
    HRESULT(WINAPI* MFCreateSinkWriterFromURL)(LPCWSTR, IMFByteStream*, IMFAttributes*, IMFSinkWriter**);
    HRESULT(WINAPI* CoInitializeEx)(LPVOID, DWORD);
} tMfApi;

static tMfApi gMf;

static int MfLoad(void) {
    HMODULE ole;

    if (gMf.ready) {
        return gMf.ready > 0;
    }
    gMf.ready = -1;
    gMf.mfplat = LoadLibraryA("mfplat.dll");
    gMf.mfrw = LoadLibraryA("mfreadwrite.dll");
    ole = LoadLibraryA("ole32.dll");
    if (gMf.mfplat == NULL || gMf.mfrw == NULL || ole == NULL) {
        return 0;
    }
    *(FARPROC*)&gMf.MFStartup = GetProcAddress(gMf.mfplat, "MFStartup");
    *(FARPROC*)&gMf.MFShutdown = GetProcAddress(gMf.mfplat, "MFShutdown");
    *(FARPROC*)&gMf.MFCreateMediaType = GetProcAddress(gMf.mfplat, "MFCreateMediaType");
    *(FARPROC*)&gMf.MFCreateSample = GetProcAddress(gMf.mfplat, "MFCreateSample");
    *(FARPROC*)&gMf.MFCreateMemoryBuffer = GetProcAddress(gMf.mfplat, "MFCreateMemoryBuffer");
    *(FARPROC*)&gMf.MFCreateAttributes = GetProcAddress(gMf.mfplat, "MFCreateAttributes");
    *(FARPROC*)&gMf.MFCreateSinkWriterFromURL = GetProcAddress(gMf.mfrw, "MFCreateSinkWriterFromURL");
    *(FARPROC*)&gMf.CoInitializeEx = GetProcAddress(ole, "CoInitializeEx");
    if (!gMf.MFStartup || !gMf.MFShutdown || !gMf.MFCreateMediaType || !gMf.MFCreateSample || !gMf.MFCreateMemoryBuffer || !gMf.MFCreateAttributes
        || !gMf.MFCreateSinkWriterFromURL || !gMf.CoInitializeEx) {
        return 0;
    }
    gMf.ready = 1;
    return 1;
}

typedef struct {
    IMFSinkWriter* writer;
    int w;
    int h;
    int fps;
    int started;
    int sound; /* there is a sound track */
    DWORD video_stream;
    DWORD sound_stream;
    unsigned char* nv12;
} tMfVideo;

/* The sound track: AAC, from two channels of 16 bits */
static HRESULT MfAddSound(tMfVideo* v) {
    IMFMediaType* out = NULL;
    IMFMediaType* in = NULL;
    HRESULT hr = gMf.MFCreateMediaType(&out);

    if (SUCCEEDED(hr)) {
        IMFMediaType_SetGUID(out, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
        IMFMediaType_SetGUID(out, &MF_MT_SUBTYPE, &MFAudioFormat_AAC);
        IMFMediaType_SetUINT32(out, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        IMFMediaType_SetUINT32(out, &MF_MT_AUDIO_SAMPLES_PER_SECOND, SOUND_RATE);
        IMFMediaType_SetUINT32(out, &MF_MT_AUDIO_NUM_CHANNELS, 2);
        IMFMediaType_SetUINT32(out, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000); /* 192 kbit/s */
        hr = IMFSinkWriter_AddStream(v->writer, (IMFMediaType*)out, &v->sound_stream);
    }
    if (SUCCEEDED(hr)) {
        hr = gMf.MFCreateMediaType(&in);
    }
    if (SUCCEEDED(hr)) {
        IMFMediaType_SetGUID(in, &MF_MT_MAJOR_TYPE, &MFMediaType_Audio);
        IMFMediaType_SetGUID(in, &MF_MT_SUBTYPE, &MFAudioFormat_PCM);
        IMFMediaType_SetUINT32(in, &MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
        IMFMediaType_SetUINT32(in, &MF_MT_AUDIO_SAMPLES_PER_SECOND, SOUND_RATE);
        IMFMediaType_SetUINT32(in, &MF_MT_AUDIO_NUM_CHANNELS, 2);
        IMFMediaType_SetUINT32(in, &MF_MT_AUDIO_BLOCK_ALIGNMENT, SOUND_FRAME);
        IMFMediaType_SetUINT32(in, &MF_MT_AUDIO_AVG_BYTES_PER_SECOND, SOUND_RATE * SOUND_FRAME);
        IMFMediaType_SetUINT32(in, &MF_MT_ALL_SAMPLES_INDEPENDENT, 1);
        hr = IMFSinkWriter_SetInputMediaType(v->writer, v->sound_stream, (IMFMediaType*)in, NULL);
    }
    if (out != NULL) {
        IMFMediaType_Release(out);
    }
    if (in != NULL) {
        IMFMediaType_Release(in);
    }
    return hr;
}

static int MfTryOpen(tMfVideo* v, const WCHAR* wpath, int hardware, int sound) {
    IMFAttributes* attrs = NULL;
    IMFMediaType* out = NULL;
    IMFMediaType* in = NULL;
    HRESULT hr;
    DWORD stream = 0;
    UINT32 bitrate = (UINT32)((double)v->w * v->h * v->fps * 0.15);

    if (bitrate < 1000000) {
        bitrate = 1000000;
    }
    if (bitrate > 40000000) {
        bitrate = 40000000;
    }
    if (hardware && SUCCEEDED(gMf.MFCreateAttributes(&attrs, 1))) {
        IMFAttributes_SetUINT32(attrs, &MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, 1);
    }
    hr = gMf.MFCreateSinkWriterFromURL(wpath, NULL, attrs, &v->writer);
    if (attrs != NULL) {
        IMFAttributes_Release(attrs);
    }
    if (FAILED(hr) || v->writer == NULL) {
        v->writer = NULL;
        return 0;
    }
    hr = gMf.MFCreateMediaType(&out);
    if (SUCCEEDED(hr)) {
        IMFMediaType_SetGUID(out, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
        IMFMediaType_SetGUID(out, &MF_MT_SUBTYPE, &MFVideoFormat_H264);
        IMFMediaType_SetUINT32(out, &MF_MT_AVG_BITRATE, bitrate);
        IMFMediaType_SetUINT32(out, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        IMFMediaType_SetUINT64(out, &MF_MT_FRAME_SIZE, ((UINT64)v->w << 32) | (UINT32)v->h);
        IMFMediaType_SetUINT64(out, &MF_MT_FRAME_RATE, ((UINT64)v->fps << 32) | 1u);
        IMFMediaType_SetUINT64(out, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1u);
        hr = IMFSinkWriter_AddStream(v->writer, (IMFMediaType*)out, &stream);
    }
    if (SUCCEEDED(hr)) {
        hr = gMf.MFCreateMediaType(&in);
    }
    if (SUCCEEDED(hr)) {
        IMFMediaType_SetGUID(in, &MF_MT_MAJOR_TYPE, &MFMediaType_Video);
        IMFMediaType_SetGUID(in, &MF_MT_SUBTYPE, &MFVideoFormat_NV12);
        IMFMediaType_SetUINT32(in, &MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        IMFMediaType_SetUINT64(in, &MF_MT_FRAME_SIZE, ((UINT64)v->w << 32) | (UINT32)v->h);
        IMFMediaType_SetUINT64(in, &MF_MT_FRAME_RATE, ((UINT64)v->fps << 32) | 1u);
        IMFMediaType_SetUINT64(in, &MF_MT_PIXEL_ASPECT_RATIO, ((UINT64)1 << 32) | 1u);
        hr = IMFSinkWriter_SetInputMediaType(v->writer, stream, (IMFMediaType*)in, NULL);
    }
    v->video_stream = stream;
    if (SUCCEEDED(hr) && sound) {
        hr = MfAddSound(v);
    }
    if (SUCCEEDED(hr)) {
        hr = IMFSinkWriter_BeginWriting(v->writer);
    }
    if (out != NULL) {
        IMFMediaType_Release(out);
    }
    if (in != NULL) {
        IMFMediaType_Release(in);
    }
    if (FAILED(hr)) {
        IMFSinkWriter_Release(v->writer);
        v->writer = NULL;
        return 0;
    }
    v->sound = sound;
    return 1;
}

static int MfOpen(tMfVideo* v, const char* path, int w, int h, int fps, int sound) {
    WCHAR wpath[1024];

    memset(v, 0, sizeof(*v));
    if (!MfLoad()) {
        return 0;
    }
    gMf.CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(gMf.MFStartup(MF_VERSION, 0))) {
        return 0;
    }
    v->started = 1;
    v->w = w & ~1;
    v->h = h & ~1;
    v->fps = fps;
    if (MultiByteToWideChar(CP_ACP /* as TEMP has it: a user name can have accents */, 0, path, -1, wpath, 1024) == 0) {
        return 0;
    }
    /* a hardware encoder first, then the software one; rather without sound than no video at all */
    if (!(sound && (MfTryOpen(v, wpath, 1, 1) || MfTryOpen(v, wpath, 0, 1))) && !MfTryOpen(v, wpath, 1, 0) && !MfTryOpen(v, wpath, 0, 0)) {
        return 0;
    }
    v->nv12 = (unsigned char*)malloc((size_t)v->w * v->h * 3 / 2);
    return v->nv12 != NULL;
}

static unsigned char ClampByte(int v) {

    return (unsigned char)(v < 0 ? 0 : v > 255 ? 255 : v);
}

/* The frame (any size, it is cropped to the video size) to NV12 */
static void ToNv12(const tImg* img, tMfVideo* v) {
    int y_lut[256];
    int u_lut[256];
    int v_lut[256];
    unsigned char* yp = v->nv12;
    unsigned char* uv = v->nv12 + (size_t)v->w * v->h;
    int x;
    int y;

    if (img->ch == 1) {
        int i;

        for (i = 0; i < 256; i++) {
            int r = img->pal[i * 3];
            int g = img->pal[i * 3 + 1];
            int b = img->pal[i * 3 + 2];

            y_lut[i] = 16 + ((66 * r + 129 * g + 25 * b + 128) >> 8);
            u_lut[i] = 128 + ((-38 * r - 74 * g + 112 * b + 128) >> 8);
            v_lut[i] = 128 + ((112 * r - 94 * g - 18 * b + 128) >> 8);
        }
    }
    for (y = 0; y < v->h; y++) {
        for (x = 0; x < v->w; x++) {
            if (img->ch == 1) {
                yp[(size_t)y * v->w + x] = (unsigned char)y_lut[img->px[(size_t)y * img->w + x]];
            } else {
                const unsigned char* p = img->px + ((size_t)y * img->w + x) * 3;

                yp[(size_t)y * v->w + x] = ClampByte(16 + ((66 * p[0] + 129 * p[1] + 25 * p[2] + 128) >> 8));
            }
        }
    }
    for (y = 0; y < v->h; y += 2) {
        for (x = 0; x < v->w; x += 2) {
            int su = 0;
            int sv = 0;
            int k;

            for (k = 0; k < 4; k++) {
                int px = x + (k & 1);
                int py = y + (k >> 1);

                if (img->ch == 1) {
                    unsigned char c = img->px[(size_t)py * img->w + px];

                    su += u_lut[c];
                    sv += v_lut[c];
                } else {
                    const unsigned char* p = img->px + ((size_t)py * img->w + px) * 3;

                    su += 128 + ((-38 * p[0] - 74 * p[1] + 112 * p[2] + 128) >> 8);
                    sv += 128 + ((112 * p[0] - 94 * p[1] - 18 * p[2] + 128) >> 8);
                }
            }
            uv[(size_t)(y / 2) * v->w + x] = ClampByte(su / 4);
            uv[(size_t)(y / 2) * v->w + x + 1] = ClampByte(sv / 4);
        }
    }
}

static int MfWriteBytes(tMfVideo* v, DWORD stream, const void* bytes, DWORD size, LONGLONG time_100ns, LONGLONG duration_100ns) {
    IMFSample* sample = NULL;
    IMFMediaBuffer* buffer = NULL;
    BYTE* data = NULL;
    HRESULT hr;

    hr = gMf.MFCreateMemoryBuffer(size, &buffer);
    if (FAILED(hr)) {
        return 0;
    }
    hr = IMFMediaBuffer_Lock(buffer, &data, NULL, NULL);
    if (SUCCEEDED(hr)) {
        memcpy(data, bytes, size);
        IMFMediaBuffer_Unlock(buffer);
        IMFMediaBuffer_SetCurrentLength(buffer, size);
        hr = gMf.MFCreateSample(&sample);
    }
    if (SUCCEEDED(hr)) {
        IMFSample_AddBuffer(sample, buffer);
        IMFSample_SetSampleTime(sample, time_100ns);
        IMFSample_SetSampleDuration(sample, duration_100ns);
        hr = IMFSinkWriter_WriteSample(v->writer, stream, sample);
    }
    if (sample != NULL) {
        IMFSample_Release(sample);
    }
    IMFMediaBuffer_Release(buffer);
    return SUCCEEDED(hr);
}

static int MfWrite(tMfVideo* v, const tImg* img, LONGLONG time_100ns, LONGLONG duration_100ns) {

    ToNv12(img, v);
    return MfWriteBytes(v, v->video_stream, v->nv12, (DWORD)((size_t)v->w * v->h * 3 / 2), time_100ns, duration_100ns);
}

static int MfWriteSound(tMfVideo* v, const void* data, unsigned samples, unsigned long long first) {

    return MfWriteBytes(v, v->sound_stream, data, (DWORD)(samples * SOUND_FRAME), (LONGLONG)(first * 10000000ull / SOUND_RATE),
        (LONGLONG)(samples * 10000000ull / SOUND_RATE));
}

static void MfClose(tMfVideo* v) {

    if (v->writer != NULL) {
        IMFSinkWriter_Finalize(v->writer);
        IMFSinkWriter_Release(v->writer);
        v->writer = NULL;
    }
    if (v->started) {
        gMf.MFShutdown();
        v->started = 0;
    }
    free(v->nv12);
    v->nv12 = NULL;
}

#endif /* _WIN32 */

/* ---------------------------------------------------------------------------------------------------------------- */
/* the worker: all encoding and file writing happens here, so the game never waits for it                             */
/* ---------------------------------------------------------------------------------------------------------------- */

enum { KIND_GIF, KIND_FFMPEG, KIND_MF };
enum { JOB_START, JOB_FRAME, JOB_SHOT, JOB_STOP, JOB_QUIT };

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

static void FreeImg(tImg* img) {

    free(img->px);
    img->px = NULL;
}

/* The frame in another size (nearest pixel) */
static int FitImage(tImg* img, int w, int h) {
    tImg out;
    int x;
    int y;

    if (img->w == w && img->h == h) {
        return 1;
    }
    out = *img;
    out.w = w;
    out.h = h;
    out.px = (unsigned char*)malloc((size_t)w * h * img->ch);
    if (out.px == NULL) {
        return 0;
    }
    for (y = 0; y < h; y++) {
        int sy = y * img->h / h;

        for (x = 0; x < w; x++) {
            int sx = x * img->w / w;

            memcpy(out.px + ((size_t)y * w + x) * img->ch, img->px + ((size_t)sy * img->w + sx) * img->ch, (size_t)img->ch);
        }
    }
    free(img->px);
    *img = out;
    return 1;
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
    SoundTake(W.sound, &W.pcm, last ? to : to > SOUND_SLACK * 2 ? to - SOUND_SLACK * 2 : 0);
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

    SoundEnd(W.sound);
    SoundFree(W.sound);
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
        GifHeader(W.f, W.w, W.h);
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

            GifFrame(W.f, p, 4);
        } else {
            WriteVideoFrame(&W.prev, W.frames);
            WriteSound(1);
        }
    }
    if (W.has_prev) {
        FreeImg(&W.prev);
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
    SoundFree(W.sound);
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
            W.kind == KIND_GIF ? "gif" : "video", W.kind == KIND_GIF ? "" : sound ? " with sound" : " without sound", W.w, W.h, W.frames, W.last_pts / 1000.0, size > 0 ? size / 1024 : 0);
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
        FreeImg(&job->img);
        return;
    }
    if (!W.opened) {
        OpenOutput(&job->img);
        if (W.failed) {
            FreeImg(&job->img);
            return;
        }
    }
    FitImage(&job->img, W.kind == KIND_GIF ? W.w : W.w, W.h);
    W.last_pts = job->pts_ms;
    if (W.kind == KIND_GIF) {
        if (W.has_prev) {
            int cs = (int)((job->pts_ms - W.prev_pts) / 10);

            GifFrame(W.f, &W.prev, cs < 2 ? 2 : cs);
            W.frames++;
            FreeImg(&W.prev);
        }
        W.prev = job->img;
        W.has_prev = 1;
        W.prev_pts = job->pts_ms;
    } else {
        /* constant frame rate: a frame the game could not deliver in time is the previous picture again */
        unsigned target = (unsigned)((unsigned long long)job->pts_ms * W.fps / 1000u);

        if (W.has_prev) {
            if (W.frames > target) {
                FreeImg(&job->img);
                return;
            }
            while (W.frames < target && !W.failed) {
                WriteVideoFrame(&W.prev, W.frames);
            }
            FreeImg(&W.prev);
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

    PngEncode(&job->img, &png);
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
    FreeImg(&job->img);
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
        FreeImg(&job->img);
        free(job);
    }
    return ok;
}

static tJob* NewJob(int type) {
    tJob* j = (tJob*)calloc(1, sizeof(tJob));

    j->type = type;
    return j;
}

static void StopRecording(int game_ending) {
    tJob* job;

    if (!gRec.active) {
        return;
    }
    gRec.active = 0;
    SoundEnd(NULL);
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

    if (!MakeImage(&job->img, pixels, width, height, row_bytes, is_565, palette, scale)) {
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
        unsigned now = Now();
        unsigned elapsed;
        unsigned index;
        unsigned max_ms = (gRec.kind == KIND_GIF ? GIF_MAX_SECONDS : VIDEO_MAX_SECONDS) * 1000u;

        if (!gRec.started) {
            gRec.started = 1;
            gRec.start_ms = now; /* the clock starts with the first frame */
            SoundBegin(now);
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

            if (MakeImage(&job->img, pPixels, pWidth, pHeight, pRow_bytes, pIs_565, pPalette, gRec.scale)) {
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
    gShot_scale = pScale < 1 ? 1 : pScale > 4 ? 4 : pScale;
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
    BAdd(&copy, gShot_png.d, gShot_png.n);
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
            if ((ff = FindFfmpeg()) != NULL) {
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
    gRec.scale = pScale < 1 ? (video ? 1 : 2) : pScale > 4 ? 4 : pScale;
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
    if (video && gSound_there) {
        job->sound = (tSound*)calloc(1, sizeof(tSound));
        MUTEX_LOCK(&gSound_lock);
        gSound = job->sound;
        MUTEX_UNLOCK(&gSound_lock);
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

/* ---------------------------------------------------------------------------------------------------------------- */
/* handing the saved files to the MCP client                                                                          */
/* ---------------------------------------------------------------------------------------------------------------- */

/* Only a plain name of the kind this module makes: carma-<stamp>[-n].png|gif|mp4, carma-telemetry-<stamp>-n.csv. Nothing with a path, "..", a drive or a stream. */
static int ValidCaptureName(const char* n) {
    size_t len = strlen(n);
    size_t i;

    if (len < 10 || len >= 96 || strncmp(n, "carma-", 6) != 0) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        char c = n[i];

        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.')) {
            return 0;
        }
    }
    if (strstr(n, "..") != NULL) {
        return 0;
    }
    return strcmp(n + len - 4, ".png") == 0 || strcmp(n + len - 4, ".gif") == 0 || strcmp(n + len - 4, ".mp4") == 0 || strcmp(n + len - 4, ".csv") == 0;
}

/* Size and age of a regular file that is not a link; 0 if it is anything else */
static int StatCaptureFile(const char* path, long* size, long* age_s) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA d;
    FILETIME now_ft;
    ULARGE_INTEGER a;
    ULARGE_INTEGER b;

    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &d) || (d.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        return 0;
    }
    GetSystemTimeAsFileTime(&now_ft);
    a.LowPart = now_ft.dwLowDateTime;
    a.HighPart = now_ft.dwHighDateTime;
    b.LowPart = d.ftLastWriteTime.dwLowDateTime;
    b.HighPart = d.ftLastWriteTime.dwHighDateTime;
    *size = (long)d.nFileSizeLow;
    *age_s = a.QuadPart > b.QuadPart ? (long)((a.QuadPart - b.QuadPart) / 10000000ULL) : 0;
    return 1;
#else
    struct stat st;

    if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) {
        return 0;
    }
    *size = (long)st.st_size;
    *age_s = (long)(time(NULL) - st.st_mtime);
    if (*age_s < 0) {
        *age_s = 0;
    }
    return 1;
#endif
}

/* Adds the files of one folder to the list, newest first; returns the new count */
static int ListDir(const char* pDir, tCapture_file* pOut, int pMax, int count) {
    char path[600];
    char name[96];
    int i;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;

    snprintf(path, sizeof(path), "%s\\*", pDir);
    h = FindFirstFileA(path, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return count;
    }
    do {
        snprintf(name, sizeof(name), "%s", fd.cFileName);
#else
    DIR* d = opendir(pDir);
    struct dirent* e;

    if (d == NULL) {
        return count;
    }
    while ((e = readdir(d)) != NULL) {
        size_t n = strlen(e->d_name);

        if (n >= sizeof(name)) {
            continue;
        }
        memcpy(name, e->d_name, n + 1);
#endif
        if (ValidCaptureName(name)) {
            long size;
            long age;

            snprintf(path, sizeof(path), "%s/%s", pDir, name);
            if (StatCaptureFile(path, &size, &age)) {
                tCapture_file f;

                snprintf(f.name, sizeof(f.name), "%s", name);
                f.size = size;
                f.age_s = age;
                /* newest first (insertion sort); the list stays at pMax entries */
                for (i = count; i > 0 && pOut[i - 1].age_s > f.age_s; i--) {
                    if (i < pMax) {
                        pOut[i] = pOut[i - 1];
                    }
                }
                if (i < pMax) {
                    pOut[i] = f;
                    if (count < pMax) {
                        count++;
                    }
                }
            }
        }
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(d);
#endif
    return count;
}

int Capture_ListFiles(tCapture_file* pOut, int pMax) {
    int count = ListDir(CaptureDir(), pOut, pMax, 0);

    /* the same folder when there is no settings folder */
    return strcmp(TelemetryDir(), CaptureDir()) == 0 ? count : ListDir(TelemetryDir(), pOut, pMax, count);
}

int Capture_FindFile(const char* pName, char* pPath, size_t pSize) {
    long size;
    long age;

    if (!ValidCaptureName(pName)) {
        return 0;
    }
    snprintf(pPath, pSize, "%s/%s", TelemetryDir(), pName);
    if (StatCaptureFile(pPath, &size, &age)) {
        return 1;
    }
    snprintf(pPath, pSize, "%s/%s", CaptureDir(), pName);
    return StatCaptureFile(pPath, &size, &age);
}

int Capture_ReadFile(const char* pName, long pOffset, long pLength, unsigned char* pBuf, long* pGot, long* pTotal, char* pError, size_t pError_size) {
    char path[600];
    long size;
    long age;
    FILE* f;

    if (!ValidCaptureName(pName)) {
        snprintf(pError, pError_size, "Not a capture file name. Use a name from the list (carma-....png, .gif, .mp4 or .csv), no folders.");
        return 0;
    }
    if (!Capture_FindFile(pName, path, sizeof(path)) || !StatCaptureFile(path, &size, &age)) {
        snprintf(pError, pError_size, "No such capture file.");
        return 0;
    }
    if (gThread_started) {
        int busy;

        MUTEX_LOCK(&gLock);
        busy = (gRec.active || gSaving > 0) && strstr(gRec.path, pName) != NULL;
        MUTEX_UNLOCK(&gLock);
        if (busy) {
            snprintf(pError, pError_size, "That file is still being written (the recording runs or is being saved). Try again in a moment.");
            return 0;
        }
    }
    if (age < 1) {
        snprintf(pError, pError_size, "That file was written a moment ago and may still be in progress. Try again in a second.");
        return 0;
    }
    if (pOffset < 0 || pOffset > size) {
        snprintf(pError, pError_size, "offset %ld is outside the file (size %ld).", pOffset, size);
        return 0;
    }
    f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(pError, pError_size, "The file could not be opened.");
        return 0;
    }
    fseek(f, pOffset, SEEK_SET);
    *pGot = (long)fread(pBuf, 1, (size_t)pLength, f);
    fclose(f);
    *pTotal = size;
    return 1;
}

#endif /* __EMSCRIPTEN__ */
