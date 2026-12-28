#ifndef SPLITHUD_H
#define SPLITHUD_H

// dethrace-wide: the instruments on a split screen, for displays.c

#include "dr_types.h"

// splithud.c
int Letter(const tDR_font* pFont, unsigned char pCh);
int PowerBarsShift(void);
int FancyWidth(void);
void DrawSplitDamage(tCar_spec* pPictures, tU32 pThe_time);

// displays.c
extern const tCar_spec* gInstruments_of;

#endif
