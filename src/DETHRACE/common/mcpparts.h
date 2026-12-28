#ifndef MCPPARTS_H
#define MCPPARTS_H

// dethrace-wide: what the parts of the tools for the game over MCP (mcpgame.c and the files below) share

#include "dr_types.h"
#include "globvars.h"
#include "harness/gamestate.h"
#include "harness/gametools.h"

typedef struct {
    char* d;
    size_t n;
    size_t cap;
} tText;

#define MAX_CARS_IN_ANSWER 64

#define MPH_FACTOR 15525.0       // speedo_speed to mph

#define ME (&gProgram_state.current_car)

// The cars of a multiplayer game have a number of their own: this plus the number of the player
#define PLAYERS 1000

// mcptext.c
void McpGame_Put(tText* t, const char* pFormat, ...);
void McpGame_PutString(tText* t, const char* s);
void McpGame_PutNumber(tText* t, double v);
const char* McpGame_Bool(int b);
int McpGame_SameText(const char* a, const char* b);
int McpGame_HasText(const char* pText, const char* pPart);
void McpGame_Slug(char* pOut, size_t pSize, const char* pText);
int McpGame_CarCount(void);
tOpponent_spec* McpGame_CarAi(int pIndex);
int McpGame_PlayerCount(void);
tCar_spec* McpGame_CarAt(int pIndex);
void McpGame_CarLabel(int pIndex, char* pOut, size_t pSize);
int McpGame_FindCar(const char* pName);
void McpGame_PutCarError(tText* t, const char* pName, int pFound);

// mcpcars.c
double McpGame_Clamp(double v, double lo, double hi);
void McpGame_PutCarState(tText* t, int pIndex);
int McpToolCarGet(tText* t, const tGame_tool_args* a);
int McpToolCarSet(tText* t, const tGame_tool_args* a);
int McpToolCarCompare(tText* t, const tGame_tool_args* a);

// mcpcheats.c
void McpGame_PowerupSlug(int pIndex, char* pOut, size_t pSize);
int McpGame_PowerupUsable(int pIndex);
void McpGame_PutRunningPowerups(tText* t);
int McpToolCheatList(tText* t, const tGame_tool_args* a);
int McpToolCheat(tText* t, const tGame_tool_args* a);

// mcprace.c
int McpToolRaceInfo(tText* t, const tGame_tool_args* a);
int McpToolOpponents(tText* t, const tGame_tool_args* a);
int McpToolNetwork(tText* t, const tGame_tool_args* a);
void McpGame_WatchRepairs(void);
int McpToolPlayers(tText* t, const tGame_tool_args* a);
int McpToolPlayersBrief(tText* t, const tGame_tool_args* a);
int McpToolMapInfo(tText* t, const tGame_tool_args* a);

// mcpgame.c
void McpGame_Phase(tGame_phase* p);

#endif
