#ifndef GAMETYPE_H
#define GAMETYPE_H

// dethrace-wide: game types the original does not have. The original's seven are looked up by their number in many tables (texts, race lists, costs);
// a new one takes from there what belongs to the type it is most like, and the rest is here. docs/MULTIPLAYER.md, "New game types"

#include "dr_types.h"

int GameType_Count(void); // how many there are to choose from: the new ones are a feature (features.h)
const char* GameType_Name(tNet_game_type pType);
const char* GameType_Description(tNet_game_type pType);
tNet_game_type GameType_Original(tNet_game_type pType); // the original's type with the race list, the costs and the settings of this one
void GameType_FillTables(void);                         // after the original's have been read

// Of the game of now; 0 without one
int GameType_Is(tNet_game_type pType);
int GameType_InOrder(void);       // the checkpoints have to be passed one after the other; a player's score counts them
int GameType_IsTeam(void);        // all players together: they win or lose as one
int GameType_WithOpponents(void); // the computer's opponents take part
int GameType_WithCops(void);      // how many cops at a time
int GameType_Hunt(void);          // the computer's cars are after the players from the beginning to the end
int GameType_ScoreForWrecks(void);

// The police king
#define KINGS_FORCE 1.5f // the damage it does, times that of another cop
// Is this the police king's truck?
int GameType_IsKing(const tCar_spec* pCar);
int GameType_KingsArmour(int pUnit, float pDamage); // what is left of it, or 0 and it is kept for the next time
int GameType_KingsStrength(void);                   // 0 to 100

// The race with laps
void GameType_ChooseLaps(int pLaps); // 0: as many as the track has
int GameType_ChosenLaps(void);
int GameType_Laps(void);
void GameType_PassedCheckpoint(int pPlayer);             // remembers where, for a new car
const br_matrix34* GameType_PlaceForNewCar(int pPlayer); // NULL: at the start

// The team
#define TEAM_LIVES 3           // new cars for each player
extern int gTeam_left;         // to be run over or wrecked
extern int gTeam_lives;        // new cars the team still has, -1: any number
int GameType_TeamStatus(void); // both in one number, for the other computers
void GameType_SetTeamStatus(int pStatus);
float GameType_FriendlyFire(void); // what is left of the damage the players do to each other

// Forgets everything about the race before
void GameType_RaceBegins(void);
void GameType_Rules(void);                                     // at the computer that decides, every frame
int GameType_NewCar(void);                                     // a player is wrecked: 1 if they get another one
void GameType_Headups(char* pText, size_t pSize);              // for the player of now: the line under the credits
int GameType_ScoreText(int pIndex, char* pText, size_t pSize); // 0: as the original does it

#endif
