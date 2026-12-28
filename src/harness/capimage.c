// dethrace-wide: pictures for the screenshots and recordings: from the game's screen to PNG and GIF, with our own compression, so no library is needed

#include "capimage.h"

#include <stdlib.h>
#include <string.h>

#ifndef __EMSCRIPTEN__

void Bytes_Add(tBytes* b, const void* p, size_t n) {

    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->n + n) {
            cap *= 2;
        }
        unsigned char* d = (unsigned char*)realloc(b->d, cap);
        if (d == NULL) {
            return; /* no memory: the picture or the sound misses a piece, the game goes on */
        }
        b->d = d;
        b->cap = cap;
    }
    memcpy(b->d + b->n, p, n);
    b->n += n;
}

static void BByte(tBytes* b, int v) {
    unsigned char c = (unsigned char)v;

    Bytes_Add(b, &c, 1);
}

static void BU32BE(tBytes* b, unsigned v) {

    BByte(b, (int)(v >> 24));
    BByte(b, (int)(v >> 16));
    BByte(b, (int)(v >> 8));
    BByte(b, (int)v);
}

/* A copy of the frame, optionally shrunk by an integer factor (nearest pixel) */
int Image_Make(tImg* img, const unsigned char* pixels, int width, int height, int row_bytes, int is_565, const unsigned int* palette, int scale) {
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

    if (head == NULL) {
        return;
    }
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
    Bytes_Add(&tmp, type, 4);
    if (n) {
        Bytes_Add(&tmp, data, n);
    }
    Bytes_Add(out, tmp.d, tmp.n);
    BU32BE(out, Crc32(tmp.d, tmp.n));
    free(tmp.d);
}

void Image_Png(const tImg* img, tBytes* out) {
    static const unsigned char sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    tBytes ihdr = { 0, 0, 0 };
    tBytes raw = { 0, 0, 0 };
    tBytes z = { 0, 0, 0 };
    size_t stride = (size_t)img->w * img->ch;
    int y;

    Bytes_Add(out, sig, 8);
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
    if (raw.d == NULL) {
        free(ihdr.d);
        return;
    }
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

void Image_GifBegin(FILE* f, int w, int h) {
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

void Image_GifFrame(FILE* f, const tImg* img, int delay_cs) {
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

    if (hkey == NULL || hval == NULL) {
        free(hkey);
        free(hval);
        return; /* the film misses this picture */
    }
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
        if (owned == NULL) {
            free(hkey);
            free(hval);
            return;
        }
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

void Image_Free(tImg* img) {

    free(img->px);
    img->px = NULL;
}

/* The frame in another size (nearest pixel) */
int Image_Fit(tImg* img, int w, int h) {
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

#endif
