#ifndef JOINSCREEN_H
#define JOINSCREEN_H

#include "dr_types.h"

// dethrace-wide: setting up a game with several players at this computer (docs/MULTIPLAYER.md). Everybody presses a button on their keyboard or
// controller to join, then player 1 chooses the game, then everybody their car. The screens use the pictures of the original's menus.

enum {
    eJoin_cancelled = 0,
    eJoin_started = 1, // the game begins, as after DoMultiPlayerStart
    eJoin_later = 2,   // everything is chosen, but a game is running: end it, then call JoinScreen_StartPending
    eJoin_network = 3, // they want the original network game
};

// "New network game" in the main menu: the question which kind, and all the rest
int JoinScreen_Do(void);
// Several players here and others at other computers. The original's menus for network games ask for what differs:
int JoinScreen_Shared(void);
int JoinScreen_ChooseCars(tNet_game_options* pOptions, int pHost); // 0 = gone back
int JoinScreen_FirstCar(void);
char* JoinScreen_FirstName(void); // 32 characters; the list of games lets the first player change it
int JoinScreen_SeatAll(void);      // before the game is hosted or joined
void JoinScreen_AllSeated(void);   // after that
// Where to look for a game on the internet, and the password for joining and hosting
void JoinScreen_Internet(void);
const char* JoinScreen_InternetAddress(void); // what was typed there last
// A game wants a password. pWhy: a line for the player, or NULL. 0 = gone back
int JoinScreen_AskPassword(const char* pWhy);
int JoinScreen_NetworkPending(void); // chosen while a race was running: call DoMultiPlayerStart
// Starts what was chosen while another game was running. 0 = nothing was
int JoinScreen_StartPending(void);

// After a race with several players at this computer: the table, and what comes next. It sets the race (gProgram_state.current_race_index) or ends the
// game. 0 = this is another kind of game, nothing was shown
int JoinScreen_EndOfRace(void);
// In a race with several players at this computer: the menu of the one who paused.
// It sets gAbandon_game or gProgram_state.prog_status. Returns the seat of the player who leaves the race, -1 = nobody
int JoinScreen_Pause(int pSeat);
// The seat that holds Start or Escape now, pSeat if nobody does. Ask before the screen fades: the button is let go by then
int JoinScreen_WhoPaused(int pSeat);
// Which race that was; the game has chosen the next one by then
void JoinScreen_RacePlayed(int pRace);

// The way from the choices to the race, the same steps as a host takes in DoMultiPlayerStart. pNames may be NULL
int JoinScreen_StartGame(tNet_game_type pType, tNet_game_options* pOptions, int pRace, int pCount, const int* pCars, char (*pNames)[32], int pOnline);
// The game at that address, with so many players from this computer; the host chooses their cars. 0 if it does not work (see NetOnline_State)
int JoinScreen_JoinGame(const char* pAddress, int pCount, char (*pNames)[32]);

#endif
