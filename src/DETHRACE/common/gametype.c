#include "gametype.h"
#include "constants.h"
#include "displays.h"
#include "globvars.h"
#include "harness/features.h"
#include "netgame.h"
#include "newgame.h"
#include "opponent.h"
#include "pedestrn.h"
#include "seat.h"
#include "sound.h"
#include "structur.h"
#include "utility.h"
#include "globvrpb.h"
#include <stdio.h>
#include <string.h>

#define FIRST_NEW eNet_game_type_race
#define SHOW_LAST_PEDS 100    // so few left: they are on the map
#define NOBODY_FINDS_THEM 3   // so few left ...
#define PATIENCE 120000       // ... and nobody run over for so long: they are somewhere no car gets to

static const struct {
    const char* name;
    const char* description;
    tNet_game_type original;
} gNew_types[eNet_game_type_count - FIRST_NEW] = {
    { "RACE", "THE FIRST ONE TO FINISH ALL LAPS WINS. CHOOSE IT AGAIN FOR ANOTHER NUMBER OF LAPS.", eNet_game_type_sudden_death },
    { "CLEAN THE STREETS", "ALL PLAYERS TOGETHER. YOU WIN WHEN NO PEDESTRIAN IS LEFT.", eNet_game_type_carnage },
};

int gTeam_left;
int gTeam_lives;
static int gLaps_wanted;
static br_matrix34 gPlaces[COUNT_OF(gNet_players)];
static int gPlace_known[COUNT_OF(gNet_players)];
static int gPlace_wanted[COUNT_OF(gNet_players)];
static int gLeft_before;
static tU32 gLast_success;

int GameType_Count(void) {

    return Feature_On(eFeature_new_game_types) ? eNet_game_type_count : FIRST_NEW;
}

const char* GameType_Name(tNet_game_type pType) {

    return pType < FIRST_NEW ? GetMiscString(kMiscString_NetworkGameTypeNames_START + pType) : gNew_types[pType - FIRST_NEW].name;
}

const char* GameType_Description(tNet_game_type pType) {

    return pType < FIRST_NEW ? GetMiscString(kMiscString_NetworkGameTypeDescriptions_START + pType) : gNew_types[pType - FIRST_NEW].description;
}

tNet_game_type GameType_Original(tNet_game_type pType) {

    return pType < FIRST_NEW ? pType : gNew_types[pType - FIRST_NEW].original;
}

void GameType_FillTables(void) {
    int i;

    for (i = FIRST_NEW; i < eNet_game_type_count; i++) {
        gNet_repair_cost[i] = gNet_repair_cost[GameType_Original(i)];
        gNet_recovery_cost[i] = gNet_recovery_cost[GameType_Original(i)];
        gNet_softness[i] = gNet_softness[GameType_Original(i)];
        gNet_offensive[i] = gNet_offensive[GameType_Original(i)];
        gNet_target[i] = 0;
    }
}

int GameType_Is(tNet_game_type pType) {

    return gNet_mode != eNet_mode_none && gCurrent_net_game != NULL && gCurrent_net_game->type == pType;
}

int GameType_InOrder(void) {

    return GameType_Is(eNet_game_type_sudden_death) || GameType_Is(eNet_game_type_race);
}

int GameType_IsTeam(void) {

    return GameType_Is(eNet_game_type_clean_streets);
}

int GameType_WithOpponents(void) {

    return 0;
}

int GameType_WithCops(void) {

    return 0;
}

void GameType_ChooseLaps(int pLaps) {

    gLaps_wanted = pLaps < 0 ? 0 : pLaps > 99 ? 99 : pLaps;
}

int GameType_ChosenLaps(void) {

    return gLaps_wanted;
}

int GameType_Laps(void) {
    int laps = gCurrent_net_game->options.race_end_target;

    if (laps <= 0) {
        laps = gCurrent_race.total_laps;
    }
    return laps < 1 ? 1 : laps;
}

void GameType_PassedCheckpoint(int pPlayer) {

    gPlace_wanted[pPlayer] = 1;
}

// Not in the air: there may be nothing below
static void KeepPlaces(void) {
    tCar_spec* car;
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        car = gNet_players[i].car;
        if (gPlace_wanted[i] && car->number_of_wheels_on_ground >= 3 && !car->knackered && !car->disabled && car->car_master_actor->t.t.mat.m[1][1] > 0.7f) {
            BrMatrix34Copy(&gPlaces[i], &car->car_master_actor->t.t.mat);
            gPlace_known[i] = 1;
            gPlace_wanted[i] = 0;
        }
    }
}

const br_matrix34* GameType_PlaceForNewCar(int pPlayer) {

    return GameType_Is(eNet_game_type_race) && gPlace_known[pPlayer] ? &gPlaces[pPlayer] : NULL;
}

int GameType_TeamStatus(void) {

    return gTeam_left | (gTeam_lives + 1) << 16;
}

void GameType_SetTeamStatus(int pStatus) {

    gTeam_left = pStatus & 0xffff;
    gTeam_lives = (pStatus >> 16 & 0xff) - 1;
}

float GameType_FriendlyFire(void) {

    return GameType_IsTeam() ? 0.1f : 1.0f;
}

void GameType_RaceBegins(void) {

    memset(gPlace_known, 0, sizeof(gPlace_known));
    memset(gPlace_wanted, 0, sizeof(gPlace_wanted));
    gTeam_lives = -1;
    gTeam_left = 0;
    gLeft_before = -1;
    if (GameType_Is(eNet_game_type_race)) {
        gTotal_laps = GameType_Laps();
    }
}

static void Race(void) {
    int i;

    KeepPlaces();
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gCurrent_race.check_point_count > 0 && gNet_players[i].score >= GameType_Laps() * gCurrent_race.check_point_count) {
            DeclareWinner(i);
            return;
        }
    }
}

static void CleanStreets(void) {
    tU32 now = GetTotalTime();

    if (gTeam_left != gLeft_before) {
        gLeft_before = gTeam_left;
        gLast_success = now;
    }
    if (gTeam_left == 0 || (gTeam_left <= NOBODY_FINDS_THEM && now - gLast_success > PATIENCE)) {
        DeclareTeamWin();
    }
}

void GameType_Rules(void) {

    if (gCurrent_net_game->type == eNet_game_type_clean_streets) {
        gTeam_left = PedestriansLeft();
    }
    if (Net_RaceWinner() != eRace_undecided || gCountdown || RaceIsOver()) {
        return;
    }
    switch (gCurrent_net_game->type) {
    case eNet_game_type_race:
        Race();
        break;
    case eNet_game_type_clean_streets:
        CleanStreets();
        break;
    default:
        break;
    }
}

int GameType_NewCar(void) {

    if (gTeam_lives < 0) {
        return 1;
    }
    if (gTeam_lives == 0) {
        return 0;
    }
    gTeam_lives--;
    return 1;
}

void GameType_Headups(char* pText) {
    SEAT_VAR static int last_lap;
    int score = gNet_players[gThis_net_player_index].score;

    switch (gCurrent_net_game->type) {
    case eNet_game_type_race:
        if (score < 0 || gCheckpoint_count <= 0) {
            break;
        }
        gLap = score / gCheckpoint_count + 1;
        gLap = gLap > gTotal_laps ? gTotal_laps : gLap;
        gCheckpoint = score % gCheckpoint_count + 1;
        if (gLap != last_lap) {
            if (gLap == gTotal_laps && last_lap == gLap - 1 && gLap > 1) {
                NewTextHeadupSlot(eHeadupSlot_misc, 0, 1000, -kFont_MEDIUMHD, GetMiscString(kMiscString_FinalLap));
                DRS3StartSound(gPedestrians_outlet, 8014);
            }
            last_lap = gLap;
        }
        sprintf(pText, "%s \xf8%d\xfa/%d %s \xf8%d\xfa/%d", GetMiscString(kMiscString_LAP), gLap, gTotal_laps, GetMiscString(kMiscString_CP), gCheckpoint, gCheckpoint_count);
        break;
    case eNet_game_type_clean_streets:
        sprintf(pText, "LEFT \xf8%d\xfa", gTeam_left);
        if (gTeam_left > 0 && gTeam_left < SHOW_LAST_PEDS) {
            gShow_peds_on_map = 1;
        }
        break;
    default:
        break;
    }
}

int GameType_ScoreText(int pIndex, char* pText) {
    int score = gNet_players[pIndex].score;

    if (gCurrent_net_game->type < FIRST_NEW) {
        return 0;
    }
    if (score < 0) {
        strcpy(pText, GetMiscString(kMiscString_OUT));
    } else if (gCurrent_net_game->type == eNet_game_type_race) {
        sprintf(pText, "%s %d", GetMiscString(kMiscString_LAP), gCheckpoint_count > 0 && score / gCheckpoint_count < gTotal_laps ? score / gCheckpoint_count + 1 : gTotal_laps);
    } else {
        sprintf(pText, "%d", score);
    }
    return 1;
}
