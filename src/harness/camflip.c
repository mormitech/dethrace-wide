// dethrace-wide: the camera's way to the other side of the car when it changes between driving and reversing (camflip.h)

#include "harness/camflip.h"

#include "harness/camtune.h"

#include "harness/seat_var.h"
#include <math.h>

#define ARRIVED_DEG 0.3 /* closer than this counts as there */
#define SUBSTEP_MS 1.0  /* the movement is worked out in steps of at most this, so it is the same at every frame rate */

SEAT_VAR tCam_flip gCamFlip;

/* the setting for the way the camera goes now */
#define SET(name) (gCamFlip.forward ? gCamTune.flip_forward_##name : gCamTune.flip_reverse_##name)

static double Wrap(double pA) {

    pA = fmod(pA, 360.0);
    return pA > 180.0 ? pA - 360.0 : pA < -180.0 ? pA + 360.0
                                                 : pA;
}

static double Clamp(double pV, double pLow, double pHigh) {

    return pV < pLow ? pLow : pV > pHigh ? pHigh
                                         : pV;
}

/* the angle that stage 1 leaves for stage 2 */
static double Rest(void) {

    return 180.0 * (1.0 - Clamp(SET(stage1_share), 0.0, 1.0));
}

void CamFlip_Start(int pForward, double pGap) {

    gCamFlip.forward = pForward;
    /* Straight opposite both ways round are the same: go on the way the camera is moving already */
    gCamFlip.side = pGap < 0.0 ? -1 : 1;
    if (fabs(pGap) > 170.0 && gCamFlip.velocity != 0.0) {
        gCamFlip.side = gCamFlip.velocity < 0.0 ? -1 : 1;
    }
    gCamFlip.left = pGap * gCamFlip.side;
    if (gCamFlip.left < 0.0) {
        gCamFlip.left += 360.0;
    }
    gCamFlip.metres = 0.0;
    gCamFlip.waited_ms = 0.0;
    gCamFlip.paused = 0;
    gCamFlip.stage = eCamFlip_stage1;
}

void CamFlip_Cancel(void) {

    gCamFlip.stage = eCamFlip_off;
    gCamFlip.velocity = 0.0;
    gCamFlip.paused = 0;
}

double CamFlip_Step(double pGap, double pMs, double pMetres, double pSpeed, int pPaused) {
    double turned = 0.0;
    double top;
    double per_ms_in;
    double per_ms_out;
    double per_ms_stop;
    double left;

    if (gCamFlip.stage == eCamFlip_off) {
        return 0.0;
    }
    /* The car turns while the camera is on its way, so what is left changes by itself. It is followed without a jump at 180 degrees. */
    gCamFlip.left += Wrap(pGap * gCamFlip.side - gCamFlip.left);
    if (gCamFlip.left > 225.0) {
        gCamFlip.side = -gCamFlip.side;
        gCamFlip.left = 360.0 - gCamFlip.left;
    }
    gCamFlip.paused = pPaused;
    if (gCamFlip.stage == eCamFlip_waiting && !pPaused) {
        gCamFlip.metres += pMetres;
        gCamFlip.waited_ms += pMs;
        if (gCamFlip.metres >= SET(stage2_after_m) && gCamFlip.waited_ms >= SET(stage2_after_ms) && pSpeed >= gCamTune.flip_stage2_min_speed) {
            gCamFlip.stage = eCamFlip_stage2;
        }
    }
    if (gCamFlip.stage == eCamFlip_stage2) {
        top = SET(stage2_deg_per_s) / 1000.0;
    } else if (SET(stage1_deg_per_s) > 0.0) {
        top = SET(stage1_deg_per_s) / 1000.0;
    } else {
        top = gCamTune.swing_max_deg_per_ms * gCamTune.flip_swing_scale;
    }
    per_ms_in = top / Clamp(SET(ease_in_ms), 1.0, 1e6);
    per_ms_out = top / Clamp(SET(ease_out_ms), 1.0, 1e6);
    per_ms_stop = top / Clamp(SET(stop_ms), 1.0, 1e6);
    left = gCamFlip.left;
    while (pMs > 0.0) {
        double dt = pMs > SUBSTEP_MS ? SUBSTEP_MS : pMs;
        double v = gCamFlip.velocity * gCamFlip.side;
        double togo = left - (gCamFlip.stage == eCamFlip_stage2 ? 0.0 : Rest());
        double wanted = 0.0;
        double step;

        pMs -= dt;
        if (!pPaused && togo > 0.0) {
            wanted = sqrt(2.0 * per_ms_out * togo); /* the speed from which it can just stop softly in time */
            if (wanted > top) {
                wanted = top;
            }
        }
        if (v < wanted) {
            v += (v < 0.0 ? per_ms_out : per_ms_in) * dt;
            v = v > wanted ? wanted : v;
        } else {
            v -= (pPaused ? per_ms_stop : 1.5 * per_ms_out) * dt;
            v = v < wanted ? wanted : v;
        }
        step = v * dt;
        if (togo > 0.0 && step > togo) {
            step = togo;
        }
        left -= step;
        turned += step;
        gCamFlip.velocity = v * gCamFlip.side;
    }
    gCamFlip.left = left;
    if (left <= ARRIVED_DEG && gCamFlip.velocity * gCamFlip.side >= 0.0) {
        CamFlip_Cancel();
    } else if (gCamFlip.stage == eCamFlip_stage1 && left - Rest() <= ARRIVED_DEG) {
        gCamFlip.stage = eCamFlip_waiting;
        gCamFlip.metres = 0.0;
        gCamFlip.waited_ms = 0.0;
    }
    return turned * gCamFlip.side;
}
