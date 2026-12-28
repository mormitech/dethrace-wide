#ifndef NETCARS_H
#define NETCARS_H

// dethrace-wide: cars and things that somebody else's computer decides about. What it says is old when it arrives: this puts it right for now.
// docs/NETWORK.md, "Late news"

#include "dr_types.h"

void NetCars_Reset(void); // a race begins
// Before every step of the physics, for everything that can move: remembers where it is, and works in what has arrived about it
void NetCars_BeforeStep(tCollision_info* pCar);
void NetCars_Forget(tCollision_info* pCar); // it was put somewhere else on purpose
// While a frame is drawn: the picture glides to where the car really is
void NetCars_Draw(tCollision_info* pCar, tU32 pTime);

typedef struct tNet_car_stats {
    int news;        // how many states were worked in
    int age;         // ms, of the last one when it was
    float corrected; // metres: by how much the last one differed from here
    float average;   // metres
    float worst;     // metres, in this race
    int jumps;       // corrections too big to glide
    float offset;    // metres between the picture and the car
} tNet_car_stats;

// How far the news about this car was off, for the tests and the developer's display. All 0 for a car driven here
void NetCars_Stats(const tCollision_info* pCar, tNet_car_stats* pStats);

#endif
