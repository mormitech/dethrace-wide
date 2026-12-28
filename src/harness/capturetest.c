#include "harness/capture.h"
#include "harness/hooks.h"
#include "harness/perf.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

// dethrace-wide: a video with made-up pictures and sound, without the game's files: DETHRACE_CAPTURE_TEST=1, also in CI. In every second there is one white
// picture and at the same moment a short beep, so sound and picture can be compared in the file. On the way the pictures stop for a while, as when a
// race is loaded, and the sound stops for a while, as when the sound device is changed: the beeps after that must still be in their places.

#define TEST_SECONDS 8
#define TEST_WIDTH 640
#define TEST_HEIGHT 480

static uint32_t TestTicks(void) {
    static double first;

    if (first == 0.0) {
        first = Perf_NowMs();
    }
    return (uint32_t)(Perf_NowMs() - first);
}

static void TestSleep(int pMs) {
#ifdef _WIN32
    Sleep(pMs);
#else
    usleep(pMs * 1000);
#endif
}

// The folder of the videos gets an accent, as with a user name like that
static void UseAccentedFolder(void) {
#ifdef _WIN32
    WCHAR wide[MAX_PATH + 32];
    char dir[2 * MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, wide);

    if (n == 0 || n > MAX_PATH) {
        return;
    }
    wcscat(wide, L"dethrace-test-\u00e9");
    CreateDirectoryW(wide, NULL);
    if (WideCharToMultiByte(CP_ACP, 0, wide, -1, dir, sizeof(dir), NULL, NULL) > 0) {
        _putenv_s("TMPDIR", "");
        _putenv_s("TEMP", dir);
    }
#endif
}

int Capture_Test(void) {
    static unsigned char pixels[TEST_WIDTH * TEST_HEIGHT];
    static unsigned int palette[256];
    static short sound[CAPTURE_SOUND_RATE * 2];
    char text[1500];
    unsigned long long samples = 0;
    unsigned start;
    unsigned next_picture = 0;
    int i;

    gHarness_platform.GetTicks = TestTicks;
    for (i = 0; i < 256; i++) {
        palette[i] = i * 0x010101u;
    }
    UseAccentedFolder();
    Capture_SoundReady(1);
    if (!Capture_Start("video", 0.0, 1, text, sizeof(text))) {
        printf("capture test: %s\n", text); // no ffmpeg and no Media Foundation: nothing to test here
        return 0;
    }
    printf("capture test: %s\n", text);
    start = TestTicks();
    for (;;) {
        unsigned now = TestTicks() - start;
        unsigned count;

        if (now >= TEST_SECONDS * 1000u) {
            break;
        }
        // about 60 pictures per second, none between 2.2 and 2.8 seconds
        if (now >= next_picture && !(now > 2200 && now < 2800)) {
            memset(pixels, now >= 1000 && now % 1000 < 100 ? 255 : 40, sizeof(pixels));
            memset(pixels + TEST_WIDTH * (now / 20 % TEST_HEIGHT), 128, TEST_WIDTH);
            Capture_Frame(pixels, TEST_WIDTH, TEST_HEIGHT, TEST_WIDTH, 0, palette);
            next_picture = now + 16;
        }
        // the sound up to now, none between 4.2 and 4.8 seconds
        count = (unsigned)((unsigned long long)now * CAPTURE_SOUND_RATE / 1000u - samples);
        for (i = 0; i < (int)count; i++) {
            unsigned long long at = samples + i;
            int beep = at >= CAPTURE_SOUND_RATE && at % CAPTURE_SOUND_RATE < CAPTURE_SOUND_RATE / 10;

            sound[i * 2] = sound[i * 2 + 1] = beep ? (short)(12000.0 * sin(at * 2.0 * 3.14159265 * 1000.0 / CAPTURE_SOUND_RATE)) : 0;
        }
        samples += count;
        if (count > 0 && !(now > 4200 && now < 4800)) {
            Capture_Sound(sound, count);
        }
        TestSleep(5);
    }
    Capture_Stop(text, sizeof(text));
    for (i = 0; i < 600; i++) {
        Capture_Status(text, sizeof(text));
        if (strncmp(text, "Recording ", 10) == 0) {
            break;
        }
        TestSleep(100);
    }
    printf("capture test: %s\n", text);
    return strstr(text, "with sound") != NULL ? 0 : 1;
}
