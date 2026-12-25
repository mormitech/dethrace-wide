#include "harness/vibrate.h"

#include "harness/camtune.h"
#include "harness/hooks.h"
#include "harness/seat_var.h"

SEAT_VAR static double gStrength; /* of the vibration that runs now */
SEAT_VAR static unsigned gUntil_ms;

static void Vibrate(double pLow, double pHigh, double pMs) {
    double strength = pLow > pHigh ? pLow : pHigh;
    unsigned now = CamTune_Now();

    if (gHarness_platform.VibrateGamepad == NULL || strength <= 0.0 || pMs < 1.0) {
        return;
    }
    if ((int)(gUntil_ms - now) > 0 && (int)(gUntil_ms - now) <= 2000 && strength < gStrength) {
        return;
    }
    gStrength = strength;
    gUntil_ms = now + (unsigned)pMs;
    gHarness_platform.VibrateGamepad((float)pLow, (float)pHigh, (unsigned)pMs);
}

void Vibrate_Pedestrian(void) {

    Vibrate(gCamTune.vibrate_ped_low, gCamTune.vibrate_ped_high, gCamTune.vibrate_ped_ms);
}

void Vibrate_Crash(double pMph) {
    double range = gCamTune.vibrate_crash_full_mph - gCamTune.vibrate_crash_from_mph;
    double hard; /* 0 = the lightest crash that is felt, 1 = full */
    double strength;

    if (!(pMph >= gCamTune.vibrate_crash_from_mph)) { /* also a value that is not a number */
        return;
    }
    hard = range > 0.0 ? (pMph - gCamTune.vibrate_crash_from_mph) / range : 1.0;
    if (hard > 1.0) {
        hard = 1.0;
    }
    strength = gCamTune.vibrate_crash_weakest + (gCamTune.vibrate_crash_strongest - gCamTune.vibrate_crash_weakest) * hard;
    Vibrate(strength, strength * gCamTune.vibrate_crash_light_share, gCamTune.vibrate_crash_ms * (0.4 + 0.6 * hard));
}
