// dethrace-wide: the controller vibrates when the car hits a pedestrian or something hard; a weak one does not cut off a strong one

#include "harness/vibrate.h"

#include "harness/camtune.h"
#include "harness/devices.h"

static double gStrength[4]; /* per player: of the vibration that runs now */
static unsigned gUntil_ms[4];

static void Vibrate(int pSeat, int pDevice, double pLow, double pHigh, double pMs) {
    double strength = pLow > pHigh ? pLow : pHigh;
    unsigned now = CamTune_Now();

    if (pSeat < 0 || pSeat > 3 || strength <= 0.0 || pMs < 1.0) {
        return;
    }
    if ((int)(gUntil_ms[pSeat] - now) > 0 && (int)(gUntil_ms[pSeat] - now) <= 2000 && strength < gStrength[pSeat]) {
        return;
    }
    gStrength[pSeat] = strength;
    gUntil_ms[pSeat] = now + (unsigned)pMs;
    Devices_Vibrate(pDevice, (float)pLow, (float)pHigh, (unsigned)pMs);
}

void Vibrate_Pedestrian(int pSeat, int pDevice) {

    Vibrate(pSeat, pDevice, gCamTune.vibrate_ped_low, gCamTune.vibrate_ped_high, gCamTune.vibrate_ped_ms);
}

void Vibrate_Crash(int pSeat, int pDevice, double pMph) {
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
    Vibrate(pSeat, pDevice, strength, strength * gCamTune.vibrate_crash_light_share, gCamTune.vibrate_crash_ms * (0.4 + 0.6 * hard));
}
