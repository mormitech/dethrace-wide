#ifndef SEATINPUT_H
#define SEATINPUT_H

// dethrace-wide: which player uses which keyboard or controller (docs/MULTIPLAYER.md).
// With one player nothing has to be given out: all keyboards and the first controller are theirs, as always.
// With several players each one has the device that was given to them, in the race. In menus every device works.

#include "dr_types.h"
#include "harness/hooks.h"
#include <stddef.h>

enum {
    eKeys_all = 0,   // the whole keyboard, with the player's own keys (options menu); the only choice for a controller
    eKeys_left = 1,  // two players at one keyboard: ready-made keys around W A S D
    eKeys_right = 2, // and around the arrow keys
};

// 0 if there is no such device or somebody has it (or that part of it) already. The seat lets go of what it had.
int SeatInput_Give(int pSeat, int pDevice, int pKeys);
void SeatInput_Release(int pSeat);
// The seat that has it, -1 = free. pKeys: with eKeys_all it is free only if both halves are
int SeatInput_Owner(int pDevice, int pKeys);
// 0 = none
int SeatInput_Device(int pSeat, int* pKeys);
// What this seat plays with, as a name for a settings file: controller, controller2, keyboard, keyboard_left, keyboard2_right ...
// Empty with one player, or if the seat has no device: then everything works together. 0 if the device is pulled out: nobody knows yet
int SeatInput_MethodName(int pSeat, char* pName, size_t pSize);
// The first seat whose device was pulled out, -1 = none. Call SeatInput_Rejoin every frame until it returns -1 again.
int SeatInput_Lost(void);
// A button on any free device gives it to the player who lost theirs. Returns that seat, or -1
int SeatInput_Rejoin(void);
// Was something pressed since the last call? For "press a button to join". pKeys says in which half of a keyboard
int SeatInput_Pressed(int* pDevice, int* pKeys);

// The menus with several players (joinscreen.c) read every device for itself. What is down now:
enum {
    eMenu_up = 1,
    eMenu_down = 2,
    eMenu_left = 4,
    eMenu_right = 8,
    eMenu_ok = 16,      // A, Start; space for the left half of a keyboard, Enter for the right one
    eMenu_back = 32,    // B, Q, Backspace
    eMenu_other = 64,   // X, Tab
    eMenu_escape = 128, // on any keyboard
    eMenu_start = 256   // on a controller; it is eMenu_ok too
};
// The eMenu_... that are down on a device now. pKeys: which half of a keyboard
unsigned SeatInput_MenuButtons(int pDevice, int pKeys);
// The original's menus follow this controller, and all keyboards. 0 = the first one, as usual
void SeatInput_MenuDevice(int pDevice);

// For the code that polls the devices (allsys.c, input.c); all for the active seat
int SeatInput_ReadPad(tHarness_gamepad* pPad);
// pOne_player: the state of all keyboards, as the key handler keeps it
void SeatInput_BeginKeys(const tU32* pOne_player);
int SeatInput_KeyDown(int pKey, const tU8* pScan_codes);
// Two players share the keyboard and this seat has a part of it: only the ready-made keys count
int SeatInput_HasHalf(void);
// A key that belongs to the game and not to a player, on any keyboard; not while two players share one, who need all keys
int SeatInput_GameKeyDown(int pKey);
// The key for an action (index into gKey_mapping)
int SeatInput_KeyFor(int pAction);

// The player who drives this car feels it in their controller, if they use one. Any car may be given
void SeatInput_VibrateCrash(const void* pCar, double pMph);
void SeatInput_VibratePedestrian(const void* pCar);

// With made-up devices; part of Seat_Test
int SeatInput_Test(void);

#endif
