#ifndef CARCAMERA_H
#define CARCAMERA_H

// dethrace-wide: the parts of the camera behind the car that are ours, for car.c

#include "dr_types.h"

// The view in one frame, in degrees
typedef struct {
    double began;
    double view;      // after it has followed the car
    float stick;      // turned by the player
    float correction; // by the gentle drift back
    int look_back;
    int turn_capped;
} tCam_now;

// carcamera.c
void TurnBackForDrawing(tCar_spec* car, br_scalar pTime);
double CamHeading(double pX, double pZ);
double CamAngDiff(double pA, double pB);
void LimitCameraTurn(br_vector3* heading, const br_vector3* from, double max_rad);
void SteadyTravelDirection(tCar_spec* c, br_matrix34* pCar_mat, br_vector3* pDirection, tU32 pTime);
br_angle SignedYaw(const br_vector3* from, const br_vector3* to);
void CamView_Begin(tCam_now* n);
int CamView_LookBack(tCam_now* n, br_matrix34* m2, int swoop);
void CamView_Limit(tCam_now* n, br_vector3* vn, tU32 pTime);
void CamView_Moved(tCam_now* n);
void CamView_Tilt(tCar_spec* c, br_matrix34* m2);
void CamView_FromOtherSide(tCar_spec* c, br_matrix34* m1, br_matrix34* m2);
void CamView_End(tCam_now* n, tCar_spec* c, br_matrix34* m2);

// car.c
void ChooseCarDetail(tCar_spec* the_car);
extern double gCamera_slip; // the evened out angle, degrees

#endif
