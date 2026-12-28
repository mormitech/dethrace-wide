#ifndef NETPLAYERS_H
#define NETPLAYERS_H

// dethrace-wide: our additions to a network game, for netgame.c

#include "dr_types.h"

// dethrace-wide: every dent is decided at one computer, and all the others make the same one. Between two cars that is the host, like the damage; for
// a wall, the computer where the car is driven. The original's clients bent the cars near them by what they saw themselves, which was something else.
#define DENT_OF_DRIVER 0x8000 // a wall
#define DENT_MODEL_SHIFT 10   // a car has several models: near, far, from inside
#define DENT_POINT 0x3ff

// netplayers.c
int Level(unsigned int pBits);
int PlayerGone(int pIndex);
int LastPlace(void);
int PedestriansKilled(void);
void SendDent(tPlayer_ID pID, int pWhich, br_vector3* pEnergy_vector);

// netgame.c
extern int gRace_winner;
extern int gScores_before[6]; // the points everybody had when the race began

#endif
