#ifndef CARCAMERA_H
#define CARCAMERA_H

// dethrace-wide: the parts of the camera behind the car that are ours, for car.c

#include "dr_types.h"

// carcamera.c
void TurnBackForDrawing(tCar_spec* car, br_scalar pTime);
double CamHeading(double pX, double pZ);
double CamAngDiff(double pA, double pB);
void LimitCameraTurn(br_vector3* heading, const br_vector3* from, double max_rad);
void SteadyTravelDirection(tCar_spec* c, br_matrix34* pCar_mat, br_vector3* pDirection, tU32 pTime);
br_angle SignedYaw(const br_vector3* from, const br_vector3* to);

// car.c
void ChooseCarDetail(tCar_spec* the_car);

// car.c
extern double gCamera_slip; // the evened out angle, degrees

#endif
