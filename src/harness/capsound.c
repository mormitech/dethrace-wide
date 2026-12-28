// dethrace-wide: the sound of a video: the audio thread adds what it plays, the thread that writes the video takes it away

#include "capsound.h"

#include "capthread.h"
#include "harness/hooks.h"

#include <stdlib.h>
#include <string.h>

#ifndef __EMSCRIPTEN__

/* ---------------------------------------------------------------------------------------------------------------- */
/* the sound of a video: the audio thread adds what it plays, the worker takes it away                                */
/*                                                                                                                    */
/* The clock of the pictures leads. Sound is counted in samples from the first picture on; where it is missing (the   */
/* sound device was changed or stopped) silence fills the gap, so that sound and picture stay together.                */
/* ---------------------------------------------------------------------------------------------------------------- */

static tMutex gSound_lock;
static int gSound_lock_ready; /* made before the audio thread starts */
static int gSound_there;      /* the game has a sound device; game thread only */
static tSound* gSound;        /* of the recording that runs; guarded by gSound_lock */

static void SoundSilence(tSound* s, unsigned long long samples) {
    static const unsigned char zero[4096];

    s->have += samples;
    while (samples > 0) {
        unsigned n = samples > sizeof(zero) / SOUND_FRAME ? (unsigned)(sizeof(zero) / SOUND_FRAME) : (unsigned)samples;

        Bytes_Add(&s->data, zero, (size_t)n * SOUND_FRAME);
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
        unsigned long long now = (unsigned long long)(Capture_Now() - gSound->start_ms) * SOUND_RATE / 1000u;

        if (gSound->have == 0 || gSound->have + SOUND_SLACK < now) {
            if (now > gSound->have) {
                SoundSilence(gSound, now - gSound->have);
            }
        }
        if (gSound->have <= now + SOUND_SLACK) {
            Bytes_Add(&gSound->data, pFrames, (size_t)pCount * SOUND_FRAME);
            gSound->have += pCount;
        }
    }
    MUTEX_UNLOCK(&gSound_lock);
}

/* The first picture has come: from now on the sound counts */
void CapSound_Begin(unsigned now) {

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
void CapSound_End(const tSound* s) {

    if (gSound_lock_ready) {
        MUTEX_LOCK(&gSound_lock);
        if (s == NULL || s == gSound) {
            gSound = NULL;
        }
        MUTEX_UNLOCK(&gSound_lock);
    }
}

void CapSound_Free(tSound* s) {

    if (s != NULL) {
        free(s->data.d);
        free(s);
    }
}

/* Moves the sound that has come to "out". Whatever happens there is sound up to sample "least" then. */
void CapSound_Take(tSound* s, tBytes* out, unsigned long long least) {

    MUTEX_LOCK(&gSound_lock);
    if (s->have < least) {
        SoundSilence(s, least - s->have);
    }
    if (s->data.n > 0) {
        Bytes_Add(out, s->data.d, s->data.n);
        s->data.n = 0;
    }
    MUTEX_UNLOCK(&gSound_lock);
}

/* The clock of the pictures and the sound, ms */
unsigned Capture_Now(void) {

    return gHarness_platform.GetTicks != NULL ? (unsigned)gHarness_platform.GetTicks() : 0u;
}

/* The sound of a new recording; NULL when the game has no sound device */
tSound* CapSound_New(void) {
    tSound* s;

    if (!gSound_there) {
        return NULL;
    }
    s = (tSound*)calloc(1, sizeof(tSound));
    MUTEX_LOCK(&gSound_lock);
    gSound = s;
    MUTEX_UNLOCK(&gSound_lock);
    return s;
}

#endif
