// dethrace-wide: the sound of the lab. Nothing is heard; with LAB_SOUND=<file> every start, stop and change is written down with the simulated time,
// so that a script can check who hears what. Without it there is no sound, as in audio/null.c. See docs/LAB.md.
#include "harness/audio.h"
#include "brender.h"
#include "harness/hooks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct tLab_sample {
    int number; // of the channel
    int playing;
    int loop;
    unsigned int end;
    int new_rate;
    int left;
    int right;
} tLab_sample;

static FILE* gLab_sound;

// Set by whoever knows the number of the sound that starts next
int gLab_sound_id;

static unsigned int Now(void) {
    return gHarness_platform.GetTicks();
}

static void Write(const char* pWhat, const tLab_sample* pSample, int pId) {
    fprintf(gLab_sound, "%u,%s,%d,%d,%d,%d,%d,%d\n", Now(), pWhat, pSample->number, pId, pSample->left, pSample->right, pSample->new_rate, pSample->loop);
}

tAudioBackend_error_code AudioBackend_Init(void) {
    const char* name = getenv("LAB_SOUND");

    if (name == NULL || *name == '\0') {
        return eAB_error;
    }
    gLab_sound = fopen(name, "w");
    if (gLab_sound == NULL) {
        fprintf(stderr, "LAB_SOUND: cannot write %s\n", name);
        exit(4);
    }
    fprintf(gLab_sound, "ms,what,channel,sound,left,right,rate,loop\n");
    return eAB_success;
}

void AudioBackend_UnInit(void) {
}

tAudioBackend_error_code AudioBackend_InitCDA(void) {
    return eAB_error;
}

void AudioBackend_UnInitCDA(void) {
}

void* AudioBackend_AllocateSampleTypeStruct(void) {
    static int number;
    tLab_sample* sample = BrMemAllocate(sizeof(tLab_sample), BR_MEMORY_APPLICATION);

    memset(sample, 0, sizeof(tLab_sample));
    sample->number = ++number;
    return sample;
}

tAudioBackend_error_code AudioBackend_PlaySample(void* type_struct_sample, int channels, void* data, int size, int rate, int loop) {
    tLab_sample* sample = type_struct_sample;

    if (sample->new_rate <= 0) {
        sample->new_rate = rate;
    }
    sample->playing = 1;
    sample->loop = loop;
    sample->end = Now() + (unsigned int)(1000.0 * size / channels / sample->new_rate);
    Write("start", sample, gLab_sound_id);
    return eAB_success;
}

int AudioBackend_SoundIsPlaying(void* type_struct_sample) {
    tLab_sample* sample = type_struct_sample;

    if (sample->playing && !sample->loop && Now() >= sample->end) {
        sample->playing = 0;
        Write("end", sample, 0);
    }
    return sample->playing;
}

tAudioBackend_error_code AudioBackend_StopSample(void* type_struct_sample) {
    tLab_sample* sample = type_struct_sample;

    if (sample->playing) {
        sample->playing = 0;
        Write("stop", sample, 0);
    }
    return eAB_success;
}

tAudioBackend_error_code AudioBackend_SetVolume(void* type_struct_sample, int volume) {
    return eAB_error;
}

tAudioBackend_error_code AudioBackend_SetPan(void* type_struct_sample, int pan) {
    return eAB_error;
}

tAudioBackend_error_code AudioBackend_SetFrequency(void* type_struct_sample, int original_rate, int new_rate) {
    tLab_sample* sample = type_struct_sample;

    sample->new_rate = new_rate;
    return eAB_success;
}

tAudioBackend_error_code AudioBackend_SetVolumeSeparate(void* type_struct_sample, int left_volume, int right_volume) {
    tLab_sample* sample = type_struct_sample;

    sample->left = left_volume;
    sample->right = right_volume;
    if (sample->playing) {
        Write("at", sample, 0);
    }
    return eAB_success;
}

tAudioBackend_error_code AudioBackend_PlayCDA(int track) {
    return eAB_error;
}

tAudioBackend_error_code AudioBackend_StopCDA(void) {
    return eAB_error;
}

int AudioBackend_CDAIsPlaying(void) {
    return 0;
}

tAudioBackend_error_code AudioBackend_SetCDAVolume(int volume) {
    return eAB_error;
}

tAudioBackend_stream* AudioBackend_StreamOpen(int bitdepth, int channels, unsigned int sample_rate) {
    return NULL;
}

tAudioBackend_error_code AudioBackend_StreamWrite(tAudioBackend_stream* stream_handle, const unsigned char* data, unsigned long size) {
    return eAB_error;
}

tAudioBackend_error_code AudioBackend_StreamClose(tAudioBackend_stream* stream_handle) {
    return eAB_error;
}
