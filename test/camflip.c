#include "harness/camflip.h"
#include "harness/camtune.h"
#include "test.h"

#include <math.h>

// The camera's way to the other side of the car: it arrives, softly, and in the same way at every frame rate

// Where the camera is after so many ms, 180 degrees to go, the car drives. pDone_at: when it arrived
static double Flip(double pFrame_ms, double pLength_ms, double* pDone_at) {
    double turned = 0.0;
    double t;

    *pDone_at = -1.0;
    CamFlip_Cancel();
    CamFlip_Start(1, 180.0);
    for (t = pFrame_ms; t <= pLength_ms; t += pFrame_ms) {
        turned += CamFlip_Step(180.0 - turned, pFrame_ms, 20.0 * pFrame_ms / 1000.0, 50.0, 0);
        if (gCamFlip.stage == eCamFlip_off) {
            *pDone_at = t;
            break;
        }
    }
    return turned;
}

void Test_CamFlip(void) {
    double slow;
    double fast;
    double slow_done;
    double fast_done;
    double before;

    slow = Flip(20.0, 20000.0, &slow_done);
    fast = Flip(2.0, 20000.0, &fast_done);
    CHECK_NEAR(slow, 180.0, 0.5);
    CHECK_NEAR(fast, 180.0, 0.5);
    CHECK(slow_done > 0.0 && fast_done > 0.0);
    CHECK_NEAR(slow_done, fast_done, 100.0);

    // Off: it does nothing
    CamFlip_Cancel();
    CHECK(CamFlip_Step(90.0, 16.0, 1.0, 50.0, 0) == 0.0);

    // To the left as to the right
    CamFlip_Start(1, -120.0);
    CHECK(CamFlip_Step(-120.0, 50.0, 1.0, 50.0, 0) < 0.0);
    CamFlip_Cancel();

    // The car stops: the camera stops too, and waits
    CamFlip_Start(1, 180.0);
    before = CamFlip_Step(180.0, 100.0, 2.0, 50.0, 0);
    CHECK(before > 0.0);
    CamFlip_Step(180.0 - before, 5000.0, 0.0, 0.0, 1);
    CHECK(gCamFlip.stage != eCamFlip_off);
    CHECK_NEAR(gCamFlip.velocity, 0.0, 0.000001);
    CamFlip_Cancel();
}
