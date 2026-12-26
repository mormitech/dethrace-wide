#ifndef _DEVROSTER_H_
#define _DEVROSTER_H_

#include "dr_types.h"

// Developer roster: hold the controller's left bumper (LB) for half a second in a race to fade in a translucent wheel of developer
// items (a shorter press does nothing here). Releasing LB fades it out again. The right stick moves a pointer (the hand) around the wheel; releasing LB with the pointer on an item runs it. RB changes an item's option.

// 1 while the wheel is open (the pad poll uses it to keep LB, RB and the right stick away from the car and camera)
extern int gDev_roster_seat; // the player whose it is
extern int gDev_roster_open;

// Called once per frame by the pad poll while racing. pLB / pRB are the raw button states, pStick_x / pStick_y the right stick.
void DevRosterInput(int pLB, int pRB, float pStick_x, float pStick_y);

// Called when the pad is not driving the race (menus, no pad): closes the wheel.
void DevRosterClose(void);

// Draws the wheel on top of the finished frame.
void DevRosterDraw(void);

// What the keys F, V and T do (Shortcuts in controls.c); the wheel has them too
void Dev_ToggleFps(void);
void Dev_ToggleVsync(void);
void Dev_NextWeather(void); // snow, rain, none

// -quickstart: skips the intro, menus and the grid screen, see DoProgram and DoGame
extern int gQuickstart_pending; // the next idle state starts the quick game
extern int gQuickstart_active;  // the game that is being set up is a quick game
extern int gQuickstart_instant; // start the race without the countdown

// Sets up a new single-player game with a random car (all upgrades at maximum) and picks a random race.
// Returns 0 if it could not (the normal menu is shown then).
int QuickStartNewGame(void);

// The grid screen without the screen: puts the player on the last slot of the grid.
void QuickStartGrid(void);

#endif
