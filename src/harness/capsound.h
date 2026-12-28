#ifndef CAPSOUND_H
#define CAPSOUND_H

/* dethrace-wide, for the recording only: the sound of a video, kept in step with the pictures. */

#include "capimage.h"
#include "harness/capture.h"

#define SOUND_RATE CAPTURE_SOUND_RATE
#define SOUND_FRAME 4                /* bytes: two channels of 16 bits */
#define SOUND_SLACK (SOUND_RATE / 5) /* the sound may be this much off the clock before it is put right */

typedef struct {
    tBytes data;             /* not yet taken by the worker */
    unsigned long long have; /* samples since the first picture, with those that were taken */
    int started;
    unsigned start_ms;
} tSound;

/* Ms, the same clock for picture and sound */
unsigned Capture_Now(void);
/* With the first picture: from now on the sound is kept */
void CapSound_Begin(unsigned now);
/* No more sound for s. What it has can still be taken */
void CapSound_End(const tSound* s);
/* After CapSound_End: the audio thread must not know it any more */
void CapSound_Free(tSound* s);
/* Moves what has come since the last call into out, with silence up to sample number least */
void CapSound_Take(tSound* s, tBytes* out, unsigned long long least);
tSound* CapSound_New(void); /* NULL when the game has no sound device */

#endif
