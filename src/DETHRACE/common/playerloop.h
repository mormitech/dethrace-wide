#ifndef PLAYERLOOP_H
#define PLAYERLOOP_H

// dethrace-wide: the players at this computer, for mainloop.c

#include "dr_types.h"

// playerloop.c
void UpdateTick(void);
tU32 CameraPeriod(tU32 pPeriod);
void PlayerKeys(tU32 pUnused);
void PlayerControls(tU32 pCamera_period);
void PlayersPause(void);
void PlayerRecovery(tU32 pEnd_frame_time);
void PlayerPicture(tU32 pCamera_period);
void CheckPlayersDevices(void);
void OtherPlayers(void (*pDo)(tU32), tU32 pPeriod);

// mainloop.c
extern int gMenu_wanted; // Start on the controller of another player than the first: their seat

#endif
