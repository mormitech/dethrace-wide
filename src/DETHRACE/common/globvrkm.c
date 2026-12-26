#include "globvrkm.h"
#include "globvars.h"
#include <stdlib.h>

// GLOBAL: CARM95 0x0050d380
SEAT_VAR br_scalar gCamera_zoom = 0.2f;

// GLOBAL: CARM95 0x0050d384
SEAT_VAR br_angle gCamera_yaw;
SEAT_VAR float gGamepad_camera_tilt;
SEAT_VAR float gCamera_pitch;

// GLOBAL: CARM95 0x0050d388
SEAT_VAR br_vector3 gView_direction = { { 0.0, 0.0, -1.0 } };

// GLOBAL: CARM95 0x0050d394
SEAT_VAR int gCamera_sign;

// GLOBAL: CARM95 0x0050d398
SEAT_VAR int gCar_flying;

// GLOBAL: CARM95 0x0050d39c
SEAT_VAR int gCamera_reset;

// GLOBAL: CARM95 0x0050d3a0
#ifdef DETHRACE_FIX_BUGS
SEAT_VAR tCar_spec* gCar_to_view = &gSeat_cars[0];
#else
tCar_spec* gCar_to_view = &gProgram_state.current_car;
#endif

// GLOBAL: CARM95 0x00551438
SEAT_VAR br_actor* gCamera_list[2];

// GLOBAL: CARM95 0x00551450
tCar_spec* gActive_car_list[25 + 50]; // dethrace-wide: GetNonCars puts all of gActive_non_car_list behind the cars

// GLOBAL: CARM95 0x005514cc
int gNum_active_cars;

// GLOBAL: CARM95 0x005514c0
float gRecovery_cost[3];

// GLOBAL: CARM95 0x005514d0
SEAT_VAR br_scalar gCamera_height;

// GLOBAL: CARM95 0x00551440
br_scalar gMin_camera_car_distance;
