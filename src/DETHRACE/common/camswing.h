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

void Swing_Begin(tSwing_now* n, tCar_spec* c, const br_vector3* vn, tU32 pTime);
int Swing_Guard(tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_scalar ts, int* pOther_way, br_angle* pOmega);
void Swing_WaitForFlip(tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_angle* pOmega);
void Swing_SameWay(void);
void Swing_Stop(tSwing_now* n, tCar_spec* c, br_vector3* vn, int pOther_way, br_angle* pOmega);
void Swing_KeepView(tSwing_now* n, br_vector3* vn, br_angle* pOmega);
void Swing_Tell(const tSwing_now* n, tCar_spec* c, const br_vector3* vn, tU32 pTime, br_scalar sin_dtheta, br_scalar cos_dtheta, br_angle pOmega);
int Swing_FlipStep(const tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_angle* pOmega);
int Swing_Turn(const tSwing_now* n, tCar_spec* c, br_vector3* vn, tU32 pTime, br_scalar ts, br_scalar sin_dtheta, br_scalar cos_dtheta, const tSwing_speeds* t, int manual_swing, br_angle* pOmega);
void Swing_Done(void);
void StartTwoStageFlip(tCar_spec* c, const br_vector3* pTravel, double pAlign);

#endif
