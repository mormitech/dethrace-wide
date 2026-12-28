#ifndef COPSNET_H
#define COPSNET_H

// dethrace-wide: the police in a game with several players, for opponent.c

#include "globvars.h"

// copsnet.c
int ActsAsCop(const tOpponent_spec* pOpponent_spec);
int SeenByOthers(const br_vector3* pPlace);
void ChoosePrey(tOpponent_spec* pOpponent_spec, tCar_spec** pPrey);
void RecordTrails(void);
void CopsOfGameType(void);

// opponent.c
extern tCar_spec* gPrey; // in a game of one always the car of the player
extern tCar_spec* gOpponents_prey[COUNT_OF(gProgram_state.AI_vehicles.opponents)];
extern tCar_spec* gCops_prey[COUNT_OF(gProgram_state.AI_vehicles.cops)];
// Cop i begins anew, in the car it has: nothing done, nothing seen, asleep for the first ten seconds
void InitCop(int i);

#endif
