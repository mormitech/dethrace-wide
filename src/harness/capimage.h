#ifndef CAPIMAGE_H
#define CAPIMAGE_H

/* dethrace-wide, for the recording only: pictures, and writing them as png and gif. */

#include <stddef.h>
#include <stdio.h>

typedef struct {
    unsigned char* d;
    size_t n;
    size_t cap;
} tBytes;

typedef struct {
    int w;
    int h;
    int ch; /* 1 = palette index, 3 = RGB */
    unsigned char* px;
    unsigned char pal[768];
} tImg;

/* B grows as needed. Without memory the piece is left out */
void Bytes_Add(tBytes* b, const void* p, size_t n);
/* Copies the game's picture, every scale-th pixel (1 to 4). 0 = no memory. Image_Free has to follow */
int Image_Make(tImg* img, const unsigned char* pixels, int width, int height, int row_bytes, int is_565, const unsigned int* palette, int scale);
/* Can be called twice */
void Image_Free(tImg* img);
/* To w x h pixels, without smoothing. 0 = no memory, img is as it was */
int Image_Fit(tImg* img, int w, int h);
/* Adds the whole file to out */
void Image_Png(const tImg* img, tBytes* out);
/* The head of a file that repeats for ever. f stays open */
void Image_GifBegin(FILE* f, int w, int h);
/* One picture, shown for so many hundredths of a second */
void Image_GifFrame(FILE* f, const tImg* img, int delay_cs);

#endif
