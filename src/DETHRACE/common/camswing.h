#ifndef CAMSWING_H
#define CAMSWING_H

// dethrace-wide: how the camera behind the car swings when a controller drives, for SwingCamera (car.c)

#include "dr_types.h"

// Of one call of SwingCamera
typedef struct {
    int two_stage;  // the camera goes to the other side of the car in two stages (harness/camtune.h)
    double metres;  // that the car went in this frame
    int spin_hold;  // the car spins or slides, and the camera holds its heading
    int dir_waits;  // the car goes, or points, the other way and the change of side has not begun
    int had_offset; // the player's offset before a flip rewrites it
    double swing_scale;
    double entry_h;
    double align; // 1 when the car goes where its nose points, -1 in reverse
} tSwing_now;

// The controller has its own numbers (live tuning), the keyboard the original's
typedef struct {
    double start; // degrees per ms
    double accel;
    double max;
    double deadzone;
    double turn;
    double stationary;
} tSwing_speeds;

// The player stopped a swing with the stick: this much of it is in their own offset
extern int gCamera_swing_cut;
// The crash camera ended (car.c)
extern int gCamera_rebase;

// SwingCamera calls these in this order. vn is the way the camera looks, pTime the ms since the last frame, pOmega how fast it swings. Fills n
void Swing_Begin(tSwing_now* n, tCar_spec* c, const br_vector3* vn, tU32 pTime);
// 1 while the car spins, slides or has crashed: the camera then holds its heading. May take back pOther_way (the car goes the other way) and pOmega
int Swing_Guard(tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_scalar ts, int* pOther_way, br_angle* pOmega);
// The car goes the other way: changes the side, but only after the time and the metres of the settings
void Swing_WaitForFlip(tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_angle* pOmega);
// It does not, or not any more: the waiting begins anew
void Swing_SameWay(void);
// Ends the swing when the player takes the stick or the car stops. What was turned so far becomes the player's own offset
void Swing_Stop(tSwing_now* n, tCar_spec* c, br_vector3* vn, int pOther_way, br_angle* pOmega);
// The heading behind the car has jumped: changes the player's offset so that the picture does not jump with it
void Swing_KeepView(tSwing_now* n, br_vector3* vn, br_angle* pOmega);
// Changes nothing: writes down what the camera did, for the wheel, the recorded drive and the MCP server
void Swing_Tell(const tSwing_now* n, tCar_spec* c, const br_vector3* vn, tU32 pTime, br_scalar sin_dtheta, br_scalar cos_dtheta, br_angle pOmega);
// One step of a change of side in two stages. 0 = there is none, use Swing_Turn. Else vn and pOmega are done
int Swing_FlipStep(const tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_angle* pOmega);
// One step of a usual swing. 0 = the camera is there
int Swing_Turn(const tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_scalar ts, br_scalar sin_dtheta, br_scalar cos_dtheta, const tSwing_speeds* t, int manual_swing, br_angle* pOmega);
// The camera is where it should be
void Swing_Done(void);
// The camera sets off for the side of pTravel, where the car goes now. pAlign: 1 = forwards, -1 = in reverse
void StartTwoStageFlip(tCar_spec* c, const br_vector3* pTravel, double pAlign);

#endif
