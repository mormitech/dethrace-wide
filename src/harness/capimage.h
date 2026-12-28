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

void Bytes_Add(tBytes* b, const void* p, size_t n);
int Image_Make(tImg* img, const unsigned char* pixels, int width, int height, int row_bytes, int is_565, const unsigned int* palette, int scale);
void Image_Free(tImg* img);
int Image_Fit(tImg* img, int w, int h);
void Image_Png(const tImg* img, tBytes* out);
void Image_GifBegin(FILE* f, int w, int h);
void Image_GifFrame(FILE* f, const tImg* img, int delay_cs);

#endif
