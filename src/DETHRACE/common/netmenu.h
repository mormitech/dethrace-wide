#ifndef NETMENU_H
#define NETMENU_H

// dethrace-wide: our additions to the menus of a network game, for newgame.c

#include "dr_types.h"

#define INTERNET_Y 151 // of the line below the list of games

// netmenu.c
void DrawInternet(int pGames);
int InternetClick(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset);
int InternetChosen(int* pCurrent_choice, int* pCurrent_mode);
int TypesScroll(void);
int TypeOfChoice(int pChoice);
int ScrollToType(int pType);
void KeepDots(void);
void WriteTypes(int pChosen);
int NetChooseUp(int* pCurrent_choice, int* pCurrent_mode);
int NetChooseDown(int* pCurrent_choice, int* pCurrent_mode);
int NetChooseArrow(int* pCurrent_choice, int* pCurrent_mode, int pX_offset, int pY_offset);
int AnotherPassword(void);

// newgame.c
extern unsigned gInternet_down;
extern int gInternet_clicked;
extern int gType_top; // the type in the first line

#endif
