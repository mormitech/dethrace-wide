#ifndef SEATINPUT_H
#define SEATINPUT_H

#include "dr_types.h"
#include "harness/hooks.h"

// dethrace-wide: which player uses which keyboard or controller (docs/MULTIPLAYER.md).
// With one player nothing has to be given out: all keyboards and the first controller are theirs, as always.
// With several players each one has the device that was given to them, in the race. In menus every device works.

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
// The first seat whose device was pulled out, -1 = none. Call SeatInput_Rejoin every frame until it returns -1 again.
int SeatInput_Lost(void);
// A button on any free device gives it to the player who lost theirs. Returns that seat, or -1
int SeatInput_Rejoin(void);
// Was something pressed since the last call? For "press a button to join". pKeys says in which half of a keyboard
int SeatInput_Pressed(int* pDevice, int* pKeys);

// For the code that polls the devices (allsys.c, input.c); all for the active seat
int SeatInput_ReadPad(tHarness_gamepad* pPad);
// pOne_player: the state of all keyboards, as the key handler keeps it
void SeatInput_BeginKeys(const tU32* pOne_player);
int SeatInput_KeyDown(int pKey, const tU8* pScan_codes);
// The key for an action (index into gKey_mapping)
int SeatInput_KeyFor(int pAction);

// The player who drives this car feels it in their controller, if they use one. Any car may be given
void SeatInput_VibrateCrash(const void* pCar, double pMph);
void SeatInput_VibratePedestrian(const void* pCar);

// With made-up devices; part of Seat_Test
int SeatInput_Test(void);

#endif
