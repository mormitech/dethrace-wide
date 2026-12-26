#ifndef SEAT_H
#define SEAT_H

#include "dr_types.h"
#include "harness/seat_var.h"

// dethrace-wide: a seat is everything that one player at this computer has: car, camera, controls, HUD, credits, messages (docs/MULTIPLAYER.md).
// Seat 0 is active unless the code is between Seat_Enter and Seat_Leave.

#define MAX_SEATS 4

extern int gSeat_count;  // players at this computer, 1..MAX_SEATS
extern int gSeat_active; // whose values the variables hold now

// How many players sit here. The new seats begin as a copy of seat 0, each with its own car. Returns 0 if that does not work.
int Seat_SetCount(int pCount);
// Everything until Seat_Leave is done for this player. Not one inside the other: that is refused, and logged.
int Seat_Enter(int pSeat);
void Seat_Leave(void);
// For a moment to another player from anywhere, also inside Seat_Enter. Returns who was active: go back with it.
int Seat_Switch(int pSeat);
// Where a SEAT_VAR of this seat is now, without entering it: *(int*)Seat_Var(1, &gLap). For gProgram_state only the fields of a seat are right.
void* Seat_Var(int pSeat, void* pVariable);
// The same as a variable: SEAT_VALUE(int, 1, gLap) = 3;
#define SEAT_VALUE(pType, pSeat, pName) (*(pType*)Seat_Var(pSeat, &(pName)))
// The seat that drives this car, -1 if it is nobody's at this computer
int Seat_OfCar(const void* pCar);
// gRace_finished says "this player is done"; the race is over when all players at this computer are
int RaceIsOver(void);

// Who leaves during a race (Net_PlayerLeaves) keeps the seat until the game ends, but it is empty: no view, no car, no device, nothing to wait for
void Seat_SetGone(int pSeat);
int Seat_IsGone(int pSeat);
int Seat_CountHere(void); // gSeat_count without them

// 1 if the exchange works in this build (also run by the automatic checks: DETHRACE_SEAT_TEST=1)
int Seat_Test(void);

#endif
