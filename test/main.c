#include "test.h"
#include "brender.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

// dethrace-wide: runs the groups named on the command line, or all of them. CTest runs each group by itself (test/CMakeLists.txt).

static const struct {
    const char* name;
    void (*run)(void);
} gGroups[] = {
    { "camflip", Test_CamFlip },
    { "camstick", Test_CamStick },
    { "camtune", Test_CamTune },
    { "collision", Test_Collision },
    { "crashreports", Test_CrashReports },
    { "devices", Test_Devices },
    { "features", Test_Features },
    { "gametype", Test_GameType },
    { "mcp", Test_Mcp },
    { "memory", Test_Memory },
    { "netopponents", Test_NetOpponents },
    { "text", Test_Text },
};

#define GROUPS ((int)(sizeof(gGroups) / sizeof(gGroups[0])))

static int gChecks;
static int gFailed;

void Test_Check(int pOk, const char* pWhat, const char* pFile, int pLine) {
    gChecks++;
    if (!pOk) {
        gFailed++;
        printf("%s:%d: FAIL: %s\n", pFile, pLine, pWhat);
    }
}

void Test_Near(double pValue, double pWanted, double pBy, const char* pWhat, const char* pFile, int pLine) {
    gChecks++;
    if (!(fabs(pValue - pWanted) <= pBy)) { // written like this, not-a-number fails too
        gFailed++;
        printf("%s:%d: FAIL: %s is %g, not %g\n", pFile, pLine, pWhat, pValue, pWanted);
    }
}

// The game's own are in its main.c, which is not part of this program. Nothing is drawn here
void BR_CALLBACK _BrBeginHook(void) {
}

void BR_CALLBACK _BrEndHook(void) {
}

int main(int argc, char* argv[]) {
    int i;
    int k;
    int known;

    for (k = 1; k < argc; k++) {
        known = 0;
        for (i = 0; i < GROUPS; i++) {
            known |= strcmp(argv[k], gGroups[i].name) == 0;
        }
        if (!known) {
            printf("no test group \"%s\"\n", argv[k]);
            return 2;
        }
    }
    for (i = 0; i < GROUPS; i++) {
        int wanted = argc == 1;
        int checks = gChecks;
        int failed = gFailed;

        for (k = 1; k < argc; k++) {
            wanted |= strcmp(argv[k], gGroups[i].name) == 0;
        }
        if (wanted) {
            gGroups[i].run();
            if (gChecks == checks) {
                gFailed++; // a group that checks nothing must not look like a good one
            }
            printf("%s: %d checks, %d failed\n", gGroups[i].name, gChecks - checks, gFailed - failed);
        }
    }
    return gFailed == 0 ? 0 : 1;
}
