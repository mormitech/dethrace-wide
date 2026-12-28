#ifndef CARGAS_H
#define CARGAS_H

// dethrace-wide: driving with the controller, for car.c

#include "dr_types.h"

// cargas.c
int GentleGas(tCar_spec* c);
void GentleGasForce(tCar_spec* c);
void StartTwoStageFlip(tCar_spec* c, const br_vector3* pTravel, double pAlign);

// car.c
extern int gCamera_swing_cut;

#endif
