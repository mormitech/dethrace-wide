#ifndef CAPSOUND_H
#define CAPSOUND_H

/* dethrace-wide, for the recording only: the sound of a video, kept in step with the pictures. */

#include "capimage.h"
#include "harness/capture.h"

#define SOUND_RATE CAPTURE_SOUND_RATE
#define SOUND_FRAME 4                   /* bytes: two channels of 16 bits */
#define SOUND_SLACK (SOUND_RATE / 5)    /* the sound may be this much off the clock before it is put right */

typedef struct {
    tBytes data;         /* not yet taken by the worker */
    unsigned long long have; /* samples since the first picture, with those that were taken */
    int started;
    unsigned start_ms;
} tSound;

unsigned Capture_Now(void);
void CapSound_Begin(unsigned now);
void CapSound_End(const tSound* s);
void CapSound_Free(tSound* s);
void CapSound_Take(tSound* s, tBytes* out, unsigned long long least);
tSound* CapSound_New(void); /* NULL when the game has no sound device */

#endif
