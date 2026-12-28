#ifndef READYSCREEN_H
#define READYSCREEN_H

// dethrace-wide: the part of the screen before a network race that is ours, for racestrt.c

#include "dr_types.h"
#include "seat.h"

// readyscreen.c
int PlayersSayReady(void);
int ThrowIndex(void);
void AskOrThrow(void);
unsigned ReadyButtons(int pSeat);
void PollReady(int pCurrent_choice);
void DrawWayIn(void);
void DrawReadyHelp(void);
int ReadyScreen(const tInterface_spec* pSpec);

// racestrt.c
extern unsigned gReady_down[MAX_SEATS];
extern int gThrow_sure;

#endif
