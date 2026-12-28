// dethrace-wide: the right stick of the controller as a camera movement: how it speeds up, runs and comes to rest (camstick.h)

#include "harness/camstick.h"

#include "harness/camtune.h"

#include "harness/seat_var.h"
#include <math.h>
#include <string.h>

SEAT_VAR tCamStick_state gCamStick;

/* The movement goes from the speed it had (from) to the wanted speed along the chosen easing; t_ms counts since that began */
typedef struct {
    double from;
    double t_ms;
    int dir;    /* what the stick asked for last: -1, 0 (released), 1 */
    int moving; /* the stick is held, or an ease-out is still running */
} tAxis;

SEAT_VAR static tAxis gAxis[eCamStick_count];

static struct {
    int active;
    double x, y;
    unsigned until_ms;
} gCommand;

typedef struct {
    double deadzone, full_at, curve, curve_amount, min_speed, speed, ease_in, ease_in_ms, ease_out, ease_out_ms, max_accel, invert;
} tSettings;

#define SETTINGS(axis)                                                                                                                         \
    { gCamTune.stick_##axis##_deadzone, gCamTune.stick_##axis##_full_at, gCamTune.stick_##axis##_curve, gCamTune.stick_##axis##_curve_amount,  \
        gCamTune.stick_##axis##_min_speed, gCamTune.stick_##axis##_speed, gCamTune.stick_##axis##_ease_in, gCamTune.stick_##axis##_ease_in_ms, \
        gCamTune.stick_##axis##_ease_out, gCamTune.stick_##axis##_ease_out_ms, gCamTune.stick_##axis##_max_accel, gCamTune.stick_##axis##_invert }

static tSettings Settings(int pAxis) {
    tSettings yaw = SETTINGS(yaw);
    tSettings pitch = SETTINGS(pitch);

    return pAxis == eCamStick_yaw ? yaw : pitch;
}

/* 0 at the dead zone, 1 from full_at on */
static double Travel(double pA, double pDead, double pFull) {

    if (pA <= pDead) {
        return 0.0;
    }
    if (pFull <= pDead || pA >= pFull) {
        return 1.0;
    }
    return (pA - pDead) / (pFull - pDead);
}

void CamStick_Filter(double pX, double pY, float* pYaw, float* pPitch) {
    double ax = fabs(pX);
    double ay = fabs(pY);
    double x, y;

    gCamStick.raw[eCamStick_yaw] = pX;
    gCamStick.raw[eCamStick_pitch] = pY;
    if (gCamTune.stick_deadzone_shape >= 0.5) {
        /* round: only how far the stick is from the middle counts, so a diagonal push has no dead stripes along the axes */
        double r = sqrt(ax * ax + ay * ay);

        x = r > 0.0 ? ax / r * Travel(r, gCamTune.stick_yaw_deadzone, gCamTune.stick_yaw_full_at) : 0.0;
        y = r > 0.0 ? ay / r * Travel(r, gCamTune.stick_pitch_deadzone, gCamTune.stick_pitch_full_at) : 0.0;
    } else {
        x = Travel(ax, gCamTune.stick_yaw_deadzone, gCamTune.stick_yaw_full_at);
        y = Travel(ay, gCamTune.stick_pitch_deadzone, gCamTune.stick_pitch_full_at);
    }
    /* axis lock: a push that is mostly along one axis moves only that one */
    if (x < y * gCamTune.stick_axis_lock) {
        x = 0.0;
    } else if (y < x * gCamTune.stick_axis_lock) {
        y = 0.0;
    }
    *pYaw = (float)(pX < 0.0 ? -x : x);
    *pPitch = (float)(pY < 0.0 ? -y : y);
    gCamStick.input[eCamStick_yaw] = *pYaw;
    gCamStick.input[eCamStick_pitch] = *pPitch;
}

/* the response curve: how much of the speed a stick travel of 0..1 gives */
static double Curve(double pA, double pMethod, double pAmount) {

    switch ((int)(pMethod + 0.5)) {
    case 1:
        return pow(pA, pAmount);
    case 2:
        return pA * pA * (3.0 - 2.0 * pA);
    case 3:
        return (exp(pAmount * pA) - 1.0) / (exp(pAmount) - 1.0);
    default:
        return pA;
    }
}

/* how far an easing has got (0..1) after the share x (0..1) of its time */
static double Ease(double pX, double pMethod) {

    switch ((int)(pMethod + 0.5)) {
    case 1:
        return pX;
    case 2:
        return pX * pX;
    case 3:
        return pX * pX * pX;
    case 4:
        return 1.0 - (1.0 - pX) * (1.0 - pX);
    case 5:
        return pX * pX * (3.0 - 2.0 * pX);
    case 6:
        return (1.0 - exp(-5.0 * pX)) / (1.0 - exp(-5.0));
    default:
        return 1.0;
    }
}

static double StepOnce(int pAxis, double pInput, double pMs) {
    tSettings s = Settings(pAxis);
    tAxis* ax = &gAxis[pAxis];
    double before = gCamStick.speed[pAxis];
    double a = fabs(pInput);
    double wanted = 0.0;
    double method, time, speed, limit;
    int dir = pInput > 0.0 ? 1 : pInput < 0.0 ? -1
                                              : 0;

    if (dir != 0) {
        wanted = s.min_speed + (s.speed - s.min_speed) * Curve(a > 1.0 ? 1.0 : a, s.curve, s.curve_amount);
        if ((dir < 0) != (s.invert >= 0.5)) {
            wanted = -wanted;
        }
    }
    gCamStick.wanted[pAxis] = wanted;
    if (pMs <= 0.0) {
        return 0.0;
    }
    if (dir != ax->dir) {
        /* pushed, let go or pushed the other way: a new easing starts from the speed the camera has now */
        ax->dir = dir;
        ax->from = before;
        ax->t_ms = 0.0;
    }
    ax->t_ms += pMs;
    method = dir != 0 ? s.ease_in : s.ease_out;
    time = dir != 0 ? s.ease_in_ms : s.ease_out_ms;
    if (method < 0.5 || time <= 0.0 || ax->t_ms >= time) {
        speed = wanted;
    } else {
        speed = ax->from + (wanted - ax->from) * Ease(ax->t_ms / time, method);
    }
    limit = s.max_accel * pMs / 1000.0;
    if (s.max_accel > 0.0) {
        if (speed > before + limit) {
            speed = before + limit;
        } else if (speed < before - limit) {
            speed = before - limit;
        }
    }
    gCamStick.speed[pAxis] = speed;
    ax->moving = dir != 0 || speed != 0.0;
    return speed * pMs / 1000.0;
}

/* always in steps of 1 ms, so the camera makes the same movement at every frame rate */
double CamStick_Step(int pAxis, double pInput, double pMs) {
    double moved = 0.0;

    do {
        moved += StepOnce(pAxis, pInput, pMs > 1.0 ? 1.0 : pMs);
        pMs -= 1.0;
    } while (pMs > 0.0);
    return moved;
}

int CamStick_Moving(int pAxis) {

    return gAxis[pAxis].moving;
}

void CamStick_Stop(void) {

    memset(gAxis, 0, sizeof(gAxis));
    memset(gCamStick.wanted, 0, sizeof(gCamStick.wanted));
    memset(gCamStick.speed, 0, sizeof(gCamStick.speed));
}

static double Clamp(double v, double lo, double hi) {

    return v < lo ? lo : v > hi ? hi
                                : v;
}

void CamStick_Command(double pX, double pY, double pSeconds) {

    gCommand.x = Clamp(pX, -1.0, 1.0);
    gCommand.y = Clamp(pY, -1.0, 1.0);
    gCommand.until_ms = CamTune_Now() + (unsigned)(Clamp(pSeconds, 0.05, 10.0) * 1000.0);
    gCommand.active = 1;
}

int CamStick_CommandActive(void) {

    if (gCommand.active && (int)(CamTune_Now() - gCommand.until_ms) >= 0) {
        gCommand.active = 0;
    }
    return gCommand.active;
}

void CamStick_ApplyCommand(float* pX, float* pY) {

    if (!CamStick_CommandActive()) {
        return;
    }
    if (fabs(*pX) > gCamTune.stick_yaw_deadzone || fabs(*pY) > gCamTune.stick_pitch_deadzone) {
        gCommand.active = 0; /* the player took the stick */
        return;
    }
    *pX = (float)gCommand.x;
    *pY = (float)gCommand.y;
}
