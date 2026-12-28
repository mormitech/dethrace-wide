// dethrace-wide: driving by command, for the MCP tools: gas, brake and steering for some seconds, and what the car does meanwhile

#include "harness/drive.h"

#include "harness/camtune.h"
#include "harness/seat_var.h"

SEAT_VAR tDrive_command gDrive_command;
SEAT_VAR tDrive_telemetry gDrive_telemetry;

SEAT_VAR static int gRecover_pending;

static double Clamp(double v, double lo, double hi) {

    return v < lo ? lo : v > hi ? hi
                                : v;
}

#ifdef DETHRACE_FIX_BUGS
/* common/seat.c */
extern int gSeat_count;
extern void* Seat_Var(int pSeat, void* pVariable);
#define OF(pSeat, pVariable) Seat_Var(pSeat, pVariable)
#else
#define gSeat_count 1
#define OF(pSeat, pVariable) (pVariable)
#endif

int Drive_Players(void) {

    return gSeat_count;
}

const tDrive_telemetry* Drive_Telemetry(int pSeat) {

    return OF(pSeat, &gDrive_telemetry);
}

void Drive_Set(int pSeat, double pThrottle, double pBrake, double pSteer, int pRecover, double pSeconds) {
    tDrive_command* c = OF(pSeat, &gDrive_command);

    c->throttle = Clamp(pThrottle, 0.0, 1.0);
    c->brake = Clamp(pBrake, 0.0, 1.0);
    c->steer = Clamp(pSteer, -1.0, 1.0);
    c->until_ms = CamTune_Now() + (unsigned)(Clamp(pSeconds, 0.05, 10.0) * 1000.0);
    c->active = 1;
    if (pRecover) {
        *(int*)OF(pSeat, &gRecover_pending) = 1;
    }
}

static int Active(tDrive_command* c) {

    if (c->active && (int)(CamTune_Now() - c->until_ms) >= 0) {
        c->active = 0;
        c->throttle = c->brake = c->steer = 0.0;
    }
    return c->active;
}

void Drive_Clear(void) {

    gDrive_command.active = 0;
    gDrive_command.throttle = 0.0;
    gDrive_command.brake = 0.0;
    gDrive_command.steer = 0.0;
}

int Drive_Active(void) {

    return Active(&gDrive_command);
}

int Drive_ActiveFor(int pSeat) {

    return Active(OF(pSeat, &gDrive_command));
}

int Drive_TakeRecover(void) {
    int r = gRecover_pending;

    gRecover_pending = 0;
    return r;
}
