#include "harness/capture.h"

#include "harness/hooks.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __EMSCRIPTEN__

void Capture_Frame(const unsigned char* pPixels, int pWidth, int pHeight, int pRow_bytes, int pIs_565, const unsigned int* pPalette) {
}

unsigned Capture_RequestShot(int pScale) {
    return 0;
}

unsigned Capture_ShotSerial(void) {
    return 0;
}

const unsigned char* Capture_ShotPng(size_t* pLength, const char** pPath, int* pWidth, int* pHeight) {
    return NULL;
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

void Capture_Status(char* pMessage, size_t pMessage_size) {
    snprintf(pMessage, pMessage_size, "Capturing is not available in the web build.");
}

#else

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#define CAP_POPEN _popen
#define CAP_PCLOSE _pclose
#define CAP_POPEN_WRITE "wb"
#define CAP_POPEN_READ "r"
#else
#include <signal.h>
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

static void NewPath(char* out, size_t size, const char* ext) {
    time_t t = time(NULL);
    struct tm* tm = localtime(&t);
    char stamp[32] = "00000000-000000";

    if (tm != NULL) {
        strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", tm);
    }
    snprintf(out, size, "%s/carma-%s.%s", CaptureDir(), stamp, ext);
}

static const char* FindFfmpeg(void) {
    static char found[300];
#ifndef _WIN32
    static const char* places[] = { "/opt/homebrew/bin/ffmpeg", "/usr/local/bin/ffmpeg", "/usr/bin/ffmpeg", NULL };
    int i;

    for (i = 0; places[i]; i++) {
        if (access(places[i], X_OK) == 0) {
            snprintf(found, sizeof(found), "%s", places[i]);
            return found;
        }
    }
#endif
    {
        /* maybe it is on the PATH */
        FILE* p = CAP_POPEN("ffmpeg -version 2>&1", CAP_POPEN_READ);
        char line[128];
        int ok = 0;

        if (p != NULL) {
            if (fgets(line, sizeof(line), p) != NULL && strstr(line, "ffmpeg version") != NULL) {
                ok = 1;
            }
            CAP_PCLOSE(p);
        }
        if (ok) {
            snprintf(found, sizeof(found), "ffmpeg");
            return found;
        }
    }
    return NULL;
}

/* ---------------------------------------------------------------------------------------------------------------- */
/* state                                                                                                              */
/* ---------------------------------------------------------------------------------------------------------------- */

static tBytes gShot_png;
static char gShot_path[512];
static int gShot_w;
static int gShot_h;
static unsigned gShot_serial;
static int gShot_wanted;
static int gShot_scale = 1;

typedef struct {
    int active;
    int is_video;
    int opened;
    FILE* f;
    char path[512];
    char ffmpeg[300];
    unsigned start_ms;
    unsigned next_ms;
    unsigned interval_ms;
    unsigned limit_ms; /* 0 = none (a guard still applies) */
    unsigned frames;
    int scale;
    int w;
    int h;
} tRec;

static tRec gRec;
static char gLast_text[1400] = "No recording yet.";
static int gExit_hooked;

static void Finish(const char* why) {
    unsigned ms = Now() - gRec.start_ms;
    long size = -1;

    if (!gRec.active) {
        return;
    }
    if (gRec.f != NULL) {
        if (!gRec.is_video) {
            fputc(0x3B, gRec.f);
            fclose(gRec.f);
        } else {
            CAP_PCLOSE(gRec.f);
        }
        gRec.f = NULL;
    }
    if (gRec.opened) {
        FILE* t = fopen(gRec.path, "rb");

        if (t != NULL) {
            fseek(t, 0, SEEK_END);
            size = ftell(t);
            fclose(t);
        }
    }
    if (!gRec.opened || gRec.frames == 0) {
        snprintf(gLast_text, sizeof(gLast_text), "Recording ended (%s) without a single frame, nothing saved.", why);
    } else {
        snprintf(gLast_text, sizeof(gLast_text), "Recording saved (%s): %s (%s, %dx%d, %.1f s, %u frames, %ld KB)", why, gRec.path, gRec.is_video ? "video" : "gif",
            gRec.w, gRec.h, ms / 1000.0, gRec.frames, size > 0 ? size / 1024 : 0);
    }
    gRec.active = 0;
}

static void ExitHook(void) {

    Finish("the game ended");
}

static void WriteFrame(const tImg* img) {

    if (!gRec.opened) {
        if (gRec.is_video) {
            char cmd[1400];

            gRec.w = img->w & ~1;
            gRec.h = img->h & ~1;
            snprintf(cmd, sizeof(cmd),
                "\"%s\" -y -loglevel error -f rawvideo -pix_fmt rgb24 -s %dx%d -r %d -i - -c:v libx264 -pix_fmt yuv420p -preset veryfast -crf 23 \"%s\"", gRec.ffmpeg,
                gRec.w, gRec.h, VIDEO_FPS, gRec.path);
#ifndef _WIN32
            signal(SIGPIPE, SIG_IGN); /* ffmpeg going away must not kill the game */
#endif
            gRec.f = CAP_POPEN(cmd, CAP_POPEN_WRITE);
        } else {
            gRec.w = img->w;
            gRec.h = img->h;
            gRec.f = fopen(gRec.path, "wb");
            if (gRec.f != NULL) {
                GifHeader(gRec.f, gRec.w, gRec.h);
            }
        }
        gRec.opened = 1;
        if (gRec.f == NULL) {
            Finish("the file could not be opened");
            return;
        }
    }
    if (gRec.is_video) {
        unsigned char* row = (unsigned char*)malloc((size_t)gRec.w * 3);
        int x;
        int y;

        for (y = 0; y < gRec.h; y++) {
            for (x = 0; x < gRec.w; x++) {
                if (img->ch == 1) {
                    const unsigned char* c = img->pal + img->px[(size_t)y * img->w + x] * 3;

                    row[x * 3] = c[0];
                    row[x * 3 + 1] = c[1];
                    row[x * 3 + 2] = c[2];
                } else {
                    memcpy(row + x * 3, img->px + ((size_t)y * img->w + x) * 3, 3);
                }
            }
            if (fwrite(row, 1, (size_t)gRec.w * 3, gRec.f) != (size_t)gRec.w * 3) {
                free(row);
                Finish("ffmpeg stopped accepting frames");
                return;
            }
        }
        free(row);
    } else {
        GifFrame(gRec.f, img, 100 / GIF_FPS);
    }
    gRec.frames++;
}

void Capture_Frame(const unsigned char* pPixels, int pWidth, int pHeight, int pRow_bytes, int pIs_565, const unsigned int* pPalette) {
    tImg img;

    if (pPixels == NULL || (!gShot_wanted && !gRec.active)) {
        return;
    }
    if (gShot_wanted) {
        gShot_wanted = 0;
        if (MakeImage(&img, pPixels, pWidth, pHeight, pRow_bytes, pIs_565, pPalette, gShot_scale)) {
            FILE* f;

            gShot_png.n = 0;
            PngEncode(&img, &gShot_png);
            gShot_w = img.w;
            gShot_h = img.h;
            NewPath(gShot_path, sizeof(gShot_path), "png");
            f = fopen(gShot_path, "wb");
            if (f != NULL) {
                fwrite(gShot_png.d, 1, gShot_png.n, f);
                fclose(f);
            } else {
                gShot_path[0] = 0;
            }
            free(img.px);
        } else {
            gShot_png.n = 0;
        }
        gShot_serial++;
    }
    if (gRec.active) {
        unsigned now = Now();
        unsigned max_ms = (gRec.is_video ? VIDEO_MAX_SECONDS : GIF_MAX_SECONDS) * 1000u;
        int made = 0;
        int guard = 0;

        if (gRec.limit_ms && now - gRec.start_ms >= gRec.limit_ms) {
            Finish("its length was up");
            return;
        }
        if (now - gRec.start_ms >= max_ms) {
            Finish("the longest allowed recording was reached");
            return;
        }
        while (gRec.active && (int)(now - gRec.next_ms) >= 0 && guard < 3) {
            if (!made) {
                if (!MakeImage(&img, pPixels, pWidth, pHeight, pRow_bytes, pIs_565, pPalette, gRec.scale)) {
                    Finish("out of memory");
                    return;
                }
                made = 1;
            }
            WriteFrame(&img); /* the same picture again if the game is slower than the frame rate */
            gRec.next_ms += gRec.interval_ms;
            guard++;
        }
        if (gRec.active && (int)(now - gRec.next_ms) >= 0) {
            gRec.next_ms = now + gRec.interval_ms; /* far behind: do not catch up */
        }
        if (made) {
            free(img.px);
        }
    }
}

unsigned Capture_RequestShot(int pScale) {

    gShot_scale = pScale < 1 ? 1 : pScale > 4 ? 4 : pScale;
    gShot_wanted = 1;
    return gShot_serial + 1;
}

unsigned Capture_ShotSerial(void) {

    return gShot_serial;
}

const unsigned char* Capture_ShotPng(size_t* pLength, const char** pPath, int* pWidth, int* pHeight) {

    if (gShot_png.n == 0) {
        return NULL;
    }
    *pLength = gShot_png.n;
    *pPath = gShot_path;
    *pWidth = gShot_w;
    *pHeight = gShot_h;
    return gShot_png.d;
}

int Capture_Start(const char* pMedia, double pSeconds, int pScale, char* pMessage, size_t pMessage_size) {
    int video = pMedia != NULL && strcmp(pMedia, "video") == 0;

    if (gRec.active) {
        snprintf(pMessage, pMessage_size, "A recording is already running (%s). Stop it first.", gRec.path);
        return 0;
    }
    if (!video && !(pMedia != NULL && strcmp(pMedia, "gif") == 0)) {
        snprintf(pMessage, pMessage_size, "Unknown media \"%s\": use gif or video.", pMedia ? pMedia : "");
        return 0;
    }
    memset(&gRec, 0, sizeof(gRec));
    if (video) {
        const char* ff = FindFfmpeg();

        if (ff == NULL) {
            snprintf(pMessage, pMessage_size, "Video needs ffmpeg and none was found (looked in the usual places and on the PATH). Install it, or record a gif instead.");
            return 0;
        }
        snprintf(gRec.ffmpeg, sizeof(gRec.ffmpeg), "%s", ff);
    }
    gRec.is_video = video;
    gRec.scale = pScale < 1 ? (video ? 1 : 2) : pScale > 4 ? 4 : pScale;
    gRec.interval_ms = 1000u / (video ? VIDEO_FPS : GIF_FPS);
    gRec.limit_ms = pSeconds > 0 ? (unsigned)(pSeconds * 1000) : 0;
    NewPath(gRec.path, sizeof(gRec.path), video ? "mp4" : "gif");
    gRec.start_ms = Now();
    gRec.next_ms = gRec.start_ms;
    gRec.active = 1;
    if (!gExit_hooked) {
        atexit(ExitHook);
        gExit_hooked = 1;
    }
    if (gRec.limit_ms) {
        snprintf(pMessage, pMessage_size, "Recording %s for %.1f s into %s", video ? "video" : "gif", pSeconds, gRec.path);
    } else {
        snprintf(pMessage, pMessage_size, "Recording %s into %s until it is stopped (at the latest after %d s, or when the game ends).", video ? "video" : "gif", gRec.path,
            video ? VIDEO_MAX_SECONDS : GIF_MAX_SECONDS);
    }
    return 1;
}

int Capture_Stop(char* pMessage, size_t pMessage_size) {

    if (!gRec.active) {
        snprintf(pMessage, pMessage_size, "No recording is running. %s", gLast_text);
        return 0;
    }
    Finish("stopped");
    snprintf(pMessage, pMessage_size, "%s", gLast_text);
    return 1;
}

int Capture_Active(void) {

    return gRec.active;
}

void Capture_Status(char* pMessage, size_t pMessage_size) {

    if (gRec.active) {
        snprintf(pMessage, pMessage_size, "Recording %s into %s, %.1f s so far, %u frames.", gRec.is_video ? "video" : "gif", gRec.path, (Now() - gRec.start_ms) / 1000.0, gRec.frames);
    } else {
        snprintf(pMessage, pMessage_size, "%s", gLast_text);
    }
}

#endif /* __EMSCRIPTEN__ */
