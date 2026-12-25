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
// Starts what was chosen while another game was running. 0 = nothing was
int JoinScreen_StartPending(void);

// After a race with several players at this computer: the table, and what comes next. It sets the race (gProgram_state.current_race_index) or ends the
// game. 0 = this is another kind of game, nothing was shown
int JoinScreen_EndOfRace(void);
// Which race that was; the game has chosen the next one by then
void JoinScreen_RacePlayed(int pRace);

// The way from the choices to the race, the same steps as a host takes in DoMultiPlayerStart. pNames may be NULL
int JoinScreen_StartGame(tNet_game_type pType, tNet_game_options* pOptions, int pRace, int pCount, const int* pCars, char (*pNames)[32]);

#endif
