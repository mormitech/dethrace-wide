#ifndef HARNESS_CAPTURE_H
#define HARNESS_CAPTURE_H

/*
 * dethrace-wide: screenshots and screen recordings of the running game (developer tools, used by the MCP server and the roster).
 *
 * The game calls Capture_Frame() with every finished frame, just before it is put on the screen. A screenshot is taken from the
 * next frame; a recording (GIF, or a video through ffmpeg when it is installed) adds frames at a steady rate until it is stopped,
 * its length is up, or the game ends. A video also has the sound of the game, a GIF has none. Files go to a "dethrace-captures" folder in the temp directory. Not in the web build.
 */

#include <stddef.h>

/* One finished frame: 8 bit pixels with a palette of 256 x 0x00RRGGBB entries, or 16 bit RGB 5-6-5 pixels (palette NULL) */
void Capture_Frame(const unsigned char* pPixels, int pWidth, int pHeight, int pRow_bytes, int pIs_565, const unsigned int* pPalette);

/* Screenshot: ask for one, then wait until Capture_ShotSerial() reaches the returned number. */
unsigned Capture_RequestShot(int pScale, int pSave); /* pSave 0: only for the caller, no file and no on-screen message */

/* The files this module saved (the game's dethrace-captures folder), for the MCP file tool. Plain file names only. */
typedef struct {
    char name[96];
    long size;
    long age_s; /* seconds since it was last written */
} tCapture_file;
/* A new file name with the time in it: in the folder of the captures, or for telemetry (csv) in the folder of the settings, which is kept */
void Capture_NewPath(char* pOut, size_t pSize, const char* pExt);
/* The full path of a saved file; 0 if there is none of that name */
int Capture_FindFile(const char* pName, char* pPath, size_t pSize);
int Capture_ListFiles(tCapture_file* pOut, int pMax); /* newest first; returns the count */
/* Reads up to pLength bytes at pOffset of the named file. Returns 1 and fills pGot / pTotal, or 0 and a message. */
int Capture_ReadFile(const char* pName, long pOffset, long pLength, unsigned char* pBuf, long* pGot, long* pTotal, char* pError, size_t pError_size);
unsigned Capture_ShotSerial(void);
/* The latest screenshot as a PNG in memory (valid until the next one), and the file it was saved to */
const unsigned char* Capture_ShotPng(size_t* pLength, const char** pPath, int* pWidth, int* pHeight);

/* Recording. pMedia is "gif" or "video"; pSeconds 0 = until stopped (a guard stops it after a while); pScale 1..4 shrinks the picture.
 * Both return 1 on success; the text says what happened (or what went wrong). */
int Capture_Start(const char* pMedia, double pSeconds, int pScale, char* pMessage, size_t pMessage_size);
int Capture_Stop(char* pMessage, size_t pMessage_size);
/* A short message to show on screen once something was finished in the background ("Video saved", "Screenshot saved"), else NULL */
const char* Capture_TakeNotice(void);
/* Work that takes long, in a thread of its own with low priority, so that neither the game nor a recording waits for it. One at a time:
 * returns 0 if the last one still runs. The game waits for it when it ends. */
int Capture_Task(void (*pWork)(void*), void* pArg);
/* Guards what such work shares with the game; for short moments only */
void Capture_TaskLock(void);
void Capture_TaskUnlock(void);
/* Leaves a message for Capture_TakeNotice, from any thread */
void Capture_SetNotice(const char* pText);
/* The sound for the videos. The audio code says when there is a sound device (before it starts) and when it is gone (after it has stopped), and
 * hands over everything that is played: two channels of 16 bits, pCount samples each. Capture_Sound may be called from any thread. */
#define CAPTURE_SOUND_RATE 48000
/* The audio layer says whether there is sound at all */
void Capture_SoundReady(int pReady);
/* What is played now. Called by the audio thread */
void Capture_Sound(const short* pFrames, unsigned pCount);
/* capturetest.c: a video with made-up pictures and sound; 0 if it was saved with sound (or videos cannot be made here), as an exit code */
int Capture_Test(void);
/* 1 while a recording runs */
int Capture_Active(void);
/* A line about the recording that runs or the last one that ended */
void Capture_Status(char* pMessage, size_t pMessage_size);

#endif
