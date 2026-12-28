#include "mcpgame.h"
#include "displays.h"
#include "globvrpb.h"
#include "mcpparts.h"
#include "netgame.h"
#include "session.h"
#include <string.h>

// dethrace-wide: the game's side of the MCP tools for cheats, cars, race, opponents and map. The MCP server runs inside the
// game loop, so everything here is on the game thread. Changes are only made from ServiceGameInRace, the place where the
// game handles its own cheat keys (CheckKevKeys).

static int gMcp_in_race;

static int RaceRuns(void) {

    return gProgram_state.racing && ME->car_master_actor != NULL;
}

void McpGame_Phase(tGame_phase* p) {
    static const char* types[] = { "fight to death", "car crusher", "carnage", "checkpoint stampede", "sudden death", "tag", "foxy", "race", "clean the streets" };

    p->race = RaceRuns();
    p->stopped = gInterface_within_race_mode ? "menu" : gAction_replay_mode ? "action replay"
        : gHost_has_paused                                                  ? "host"
                                                                            : NULL;
    p->goes_on = p->stopped != NULL && gNet_mode == eNet_mode_client && !gHost_has_paused; // only the host stops the others
    p->game = !Session_IsMultiplayer() ? "single player" : Session_IsOnline() ? "network"
                                                                              : "split screen";
    if (Session_IsMultiplayer() && gCurrent_net_game != NULL) {
        int type = (int)gCurrent_net_game->type;

        p->type = type >= 0 && type < COUNT_OF(types) ? types[type] : "?";
        p->players = gNumber_of_net_players;
        p->players_here = gSeat_count;
    }
}

// the cars of the race: 0 = the player, then the opponents, then the cops
// ---------------------------------------------------------------------------------------------------------------------
// cheats
// ---------------------------------------------------------------------------------------------------------------------
// ---------------------------------------------------------------------------------------------------------------------
// race, opponents, map
// ---------------------------------------------------------------------------------------------------------------------
// ---------------------------------------------------------------------------------------------------------------------

static const struct {
    const char* name;
    int (*run)(tText* t, const tGame_tool_args* a);
    int changes;
} gTools[] = {
    { "cheat_list", McpToolCheatList, 0 },
    { "cheat", McpToolCheat, 1 },
    { "car_get", McpToolCarGet, 0 },
    { "car_set", McpToolCarSet, 1 },
    { "car_compare", McpToolCarCompare, 0 },
    { "race_info", McpToolRaceInfo, 0 },
    { "opponents_info", McpToolOpponents, 0 },
    { "map_info", McpToolMapInfo, 0 },
    { "network_info", McpToolNetwork, 0 },
    { "players_info", McpToolPlayers, 0 },
    { "players_brief", McpToolPlayersBrief, 0 }, // only for game_get_state
};

static char* RunTool(const char* pTool, const tGame_tool_args* pArgs, int* pError) {
    tText t = { NULL, 0, 0 };
    int i;

    McpGame_Put(&t, "%s", "");
    *pError = 1;
    for (i = 0; i < COUNT_OF(gTools); i++) {
        if (strcmp(gTools[i].name, pTool) == 0) {
            break;
        }
    }
    if (i == COUNT_OF(gTools)) {
        McpGame_Put(&t, "Unknown tool.");
    } else if (!RaceRuns()) {
        McpGame_Put(&t, "No race is running.");
    } else if (gTools[i].changes && gNet_mode != eNet_mode_none) {
        McpGame_Put(&t, "Not in a network game.");
    } else if (gTools[i].changes && (!gMcp_in_race || gAction_replay_mode)) {
        McpGame_Put(&t, "Not now: the game is in a menu or in the action replay. Try again when the race goes on.");
    } else {
        *pError = gTools[i].run(&t, pArgs);
        if (gTools[i].run == McpToolCarSet && !*pError) {
            // cheats show the game's own texts
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 2000, -kFont_ORANGHED, "MCP changed a car");
        }
    }
    return t.d;
}

void McpGameEnter(void) {

    gGame_tool = RunTool;
    gGame_phase = McpGame_Phase;
    gMcp_in_race = 1;
    McpGame_WatchRepairs();
}

void McpGameLeave(void) {

    gMcp_in_race = 0;
}
