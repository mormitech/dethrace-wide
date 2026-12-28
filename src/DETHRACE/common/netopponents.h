#ifndef NETOPPONENTS_H
#define NETOPPONENTS_H

// dethrace-wide: the computer's opponents and the cops in a game with several players. The original has them only in a game of one. The host drives
// them (opponent.c) and tells the others where they are; there they are cars like those of far players (netcars.c). docs/MULTIPLAYER.md

#include "dr_types.h"

void NetOpponents_Choose(void);                            // the host, when the places on the grid are given out
void NetOpponents_Tell(tNet_message_start_race* pMessage); // which ones, to the others
void NetOpponents_Told(const tNet_message_start_race* pMessage);
void NetOpponents_Load(void); // before InitOpponents
void NetOpponents_Dispose(void);
int NetOpponents_Count(void);
int NetOpponents_Index(int pOpponent); // in gOpponents
tCar_spec* NetOpponents_Car(int pOpponent);

// Where a message names a player, one of these cars can be meant too: a number below zero
tPlayer_ID NetOpponents_IDOfCar(tCar_spec* pCar);
tCar_spec* NetOpponents_CarFromID(tPlayer_ID pID); // NULL: none of them
const char* NetOpponents_Name(tPlayer_ID pID);

// Host: tells the others about all opponents and cops, once per step of the physics
void NetOpponents_Send(tU32 pTime);
// Client: puts such a car where the host has it. Old news is thrown away
void NetOpponents_Received(const tNet_message_cop_info* pInfo);
void NetOpponents_RaceBegins(void);                                 // all of them are as new
void NetOpponents_Renewed(tCar_spec* pCar);                         // a wreck has become another car
void NetOpponents_Wrecked(tCar_spec* pVictim, tCar_spec* pCulprit); // by a player, who gets the point

int NetOpponents_PlayerNear(const br_vector3* pPos, float pDistance_squared); // to see it

#endif
