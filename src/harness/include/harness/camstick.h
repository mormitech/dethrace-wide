#ifndef HARNESS_CAMSTICK_H
#define HARNESS_CAMSTICK_H

/*
 * dethrace-wide: the manual camera, from the right stick to degrees. Every number is in gCamTune (groups stick, stick_yaw and stick_pitch),
 * one set for sideways (yaw) and one for up/down (pitch).
 *
 *   raw stick -> CamStick_Filter (dead zones, axis lock) -> CamStick_Step (curve, speed, easing, acceleration limit) -> degrees this poll
 */

enum { eCamStick_yaw,
    eCamStick_pitch,
    eCamStick_count };

/* What the stick did last, for the MCP server. Speeds are degrees a second, + = stick right / stick down (after invert) */
typedef struct tCamStick_state {
    double raw[eCamStick_count];    /* as it came from the controller (or from the MCP command), -1..1 */
    double input[eCamStick_count];  /* after the dead zones, -1..1 */
    double wanted[eCamStick_count]; /* the speed the stick asks for */
    double speed[eCamStick_count];  /* the speed the camera really turns with, after easing */
} tCamStick_state;

extern tCamStick_state gCamStick;

/* Dead zones, full-travel point, dead zone shape and axis lock. Raw values in, -1..1 out. */
void CamStick_Filter(double pX, double pY, float* pYaw, float* pPitch);
/* One poll of one axis: how many degrees the camera moves now. Keeps moving after a release while an ease-out is set. */
double CamStick_Step(int pAxis, double pInput, double pMs);
/* 1 while the axis still turns the camera (held, or easing out) */
int CamStick_Moving(int pAxis);
/* The stick has no say now (cockpit, map, keyboard): forget the movement */
void CamStick_Stop(void);

/* The stick held by the MCP server for a moment. The player's own stick wins. */
void CamStick_Command(double pX, double pY, double pSeconds);
int CamStick_CommandActive(void);
void CamStick_ApplyCommand(float* pX, float* pY);

#endif
