// dethrace-wide: writes a video with the encoder that Windows has (Media Foundation). On other systems ffmpeg does it, see capture.c

#define COBJMACROS
#include "capmf.h"

#ifdef _WIN32

#include "capsound.h"

#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The DLLs are loaded when needed, so the game also starts on a Windows without the media pack */

typedef struct {
    int ready;
    HMODULE mfplat;
    HMODULE mfrw;
    HRESULT(WINAPI* MFStartup)
    (ULONG, DWORD);
    HRESULT(WINAPI* MFShutdown)
    (void);
    HRESULT(WINAPI* MFCreateMediaType)
    (IMFMediaType**);
    HRESULT(WINAPI* MFCreateSample)
    (IMFSample**);
    HRESULT(WINAPI* MFCreateMemoryBuffer)
    (DWORD, IMFMediaBuffer**);
    HRESULT(WINAPI* MFCreateAttributes)
    (IMFAttributes**, UINT32);
    HRESULT(WINAPI* MFCreateSinkWriterFromURL)
    (LPCWSTR, IMFByteStream*, IMFAttributes*, IMFSinkWriter**);
    HRESULT(WINAPI* CoInitializeEx)
    (LPVOID, DWORD);
} tMfApi;

static tMfApi gMf;

int MfLoad(void) {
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

int MfOpen(tMfVideo* v, const char* path, int w, int h, int fps, int sound) {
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

    return (unsigned char)(v < 0 ? 0 : v > 255 ? 255
                                               : v);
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

int MfWrite(tMfVideo* v, const tImg* img, LONGLONG time_100ns, LONGLONG duration_100ns) {

    ToNv12(img, v);
    return MfWriteBytes(v, v->video_stream, v->nv12, (DWORD)((size_t)v->w * v->h * 3 / 2), time_100ns, duration_100ns);
}

int MfWriteSound(tMfVideo* v, const void* data, unsigned samples, unsigned long long first) {

    return MfWriteBytes(v, v->sound_stream, data, (DWORD)(samples * SOUND_FRAME), (LONGLONG)(first * 10000000ull / SOUND_RATE),
        (LONGLONG)(samples * 10000000ull / SOUND_RATE));
}

void MfClose(tMfVideo* v) {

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

#endif
