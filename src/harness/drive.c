#include "harness/drive.h"

#include "harness/camtune.h"
#include "harness/seat_var.h"

SEAT_VAR tDrive_command gDrive_command;
SEAT_VAR tDrive_telemetry gDrive_telemetry;

SEAT_VAR static int gRecover_pending;

static double Clamp(double v, double lo, double hi) {

    return v < lo ? lo : v > hi ? hi : v;
}

void Drive_Set(double pThrottle, double pBrake, double pSteer, int pRecover, double pSeconds) {

    gDrive_command.throttle = Clamp(pThrottle, 0.0, 1.0);
    gDrive_command.brake = Clamp(pBrake, 0.0, 1.0);
    gDrive_command.steer = Clamp(pSteer, -1.0, 1.0);
    gDrive_command.until_ms = CamTune_Now() + (unsigned)(Clamp(pSeconds, 0.05, 10.0) * 1000.0);
    gDrive_command.active = 1;
    if (pRecover) {
        gRecover_pending = 1;
    }
}

void Drive_Clear(void) {

    gDrive_command.active = 0;
    gDrive_command.throttle = 0.0;
    gDrive_command.brake = 0.0;
    gDrive_command.steer = 0.0;
}

int Drive_Active(void) {

    if (gDrive_command.active && (int)(CamTune_Now() - gDrive_command.until_ms) >= 0) {
        Drive_Clear();
    }
    return gDrive_command.active;
}

int Drive_TakeRecover(void) {
    int r = gRecover_pending;

    gRecover_pending = 0;
    return r;
}
