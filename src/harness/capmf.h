#ifndef CAPMF_H
#define CAPMF_H

/* dethrace-wide, for the recording on Windows only: H.264 mp4 without ffmpeg, by the system's Media Foundation. */

#ifdef _WIN32

#include "capimage.h"

#include <windows.h>

typedef struct {
    struct IMFSinkWriter* writer;
    int w;
    int h;
    int fps;
    int started;
    int sound; /* there is a sound track */
    DWORD video_stream;
    DWORD sound_stream;
    unsigned char* nv12;
} tMfVideo;

int MfLoad(void);
int MfOpen(tMfVideo* v, const char* path, int w, int h, int fps, int sound);
int MfWrite(tMfVideo* v, const tImg* img, LONGLONG time_100ns, LONGLONG duration_100ns);
int MfWriteSound(tMfVideo* v, const void* data, unsigned samples, unsigned long long first);
void MfClose(tMfVideo* v);

#endif

#endif
