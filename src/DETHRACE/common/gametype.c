// mormiRace: the rules of our own game types (gametype.h): scores, the line under the credits, who wins, and what a car may do

#include "gametype.h"
#include "constants.h"
#include "displays.h"
#include "globvars.h"
#include "globvrpb.h"
#include "harness/features.h"
#include "harness/text.h"
#include "netgame.h"
#include "netopponents.h"
#include "network.h"
#include "newgame.h"
#include "opponent.h"
#include "pedestrn.h"
#include "seat.h"
#include "sound.h"
#include "structur.h"
#include "utility.h"
#include <stdio.h>
#include <string.h>

#define FIRST_NEW eNet_game_type_race
#define SHOW_LAST_PEDS 100  // so few left: they are on the map
#define NOBODY_FINDS_THEM 3 // so few left ...
#define PATIENCE 120000     // ... and nobody run over for so long: they are somewhere no car gets to

static const struct {
    const char* name;
    const char* description;
    tNet_game_type original;
} gNew_types[eNet_game_type_count - FIRST_NEW] = {
    { "RACE", "THE FIRST ONE TO FINISH ALL LAPS WINS. CHOOSE IT AGAIN FOR ANOTHER NUMBER OF LAPS.", eNet_game_type_sudden_death },
    { "CLEAN THE STREETS", "ALL PLAYERS TOGETHER. YOU WIN WHEN NO PEDESTRIAN IS LEFT.", eNet_game_type_carnage },
    { "WRECK THEM ALL", "ALL PLAYERS TOGETHER AGAINST THE COMPUTER'S OPPONENTS. YOU WIN WHEN ALL OF THEM ARE WRECKED.", eNet_game_type_sudden_death },
    { "AGAINST THE LAW", "ALL PLAYERS TOGETHER AGAINST THE POLICE, AND THERE ARE MANY OF THEM.", eNet_game_type_sudden_death },
    { "THE POLICE KING", "ALL PLAYERS TOGETHER AGAINST ONE BIG POLICE TRUCK THAT TAKES A LOT, AND GIVES A LOT.", eNet_game_type_sudden_death },
};

int gTeam_left;
int gTeam_lives;
static int gLaps_wanted;
static br_matrix34 gPlaces[COUNT_OF(gNet_players)];
static int gPlace_known[COUNT_OF(gNet_players)];
static int gPlace_wanted[COUNT_OF(gNet_players)];
static int gLeft_before;
static tU32 gLast_success;

// Against the police
#define COPS_TO_WRECK 8   // and
#define COPS_PER_PLAYER 4 // more for each player
#define NEXT_COP 6000     // ms after a wreck, until another one comes
#define KINGS_COPS 4      // cops with him
#define KINGS_ARMOUR 1.0f // times as much as another car, and
#define KINGS_ARMOUR_PER_PLAYER 1.0f
#define KING_COMES 12000 // ms after the start
static int gCops_wrecked;
static int gCops_come;
static int gCop_counted[COUNT_OF(gProgram_state.AI_vehicles.cops)];
static tU32 gCop_wrecked_at[COUNT_OF(gProgram_state.AI_vehicles.cops)];
static float gKings_bruises[COUNT_OF(gProgram_state.current_car.damage_units)];
static tU32 gStarted;
static int gKing_is_here;

// Who has the most pedestrians. By ID, because the list can change
static tPlayer_ID gLeaders[COUNT_OF(gNet_players)];
static int gLeader_count;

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

// The players as a team against the computer's cars
static int Fight(void) {

    return GameType_Is(eNet_game_type_wreck_opponents) || GameType_Is(eNet_game_type_against_cops) || GameType_Is(eNet_game_type_police_king);
}

static int CopsToWreck(void) {

    return COPS_TO_WRECK + COPS_PER_PLAYER * gNumber_of_net_players;
}

int GameType_InOrder(void) {

    return GameType_Is(eNet_game_type_sudden_death) || GameType_Is(eNet_game_type_race);
}

int GameType_IsTeam(void) {

    return GameType_Is(eNet_game_type_clean_streets) || Fight();
}

int GameType_WithOpponents(void) {

    return GameType_Is(eNet_game_type_wreck_opponents) || GameType_Is(eNet_game_type_race);
}

int GameType_WithCops(void) {

    return GameType_Is(eNet_game_type_against_cops) ? COUNT_OF(gProgram_state.AI_vehicles.cops) : GameType_Is(eNet_game_type_police_king) ? 1 + KINGS_COPS
                                                                                                                                          : 0;
}

int GameType_Hunt(void) {

    return GameType_Is(eNet_game_type_against_cops) || GameType_Is(eNet_game_type_police_king);
}

int GameType_ScoreForWrecks(void) {

    return Fight() ? 1 : 0;
}

int GameType_IsKing(const tCar_spec* pCar) {

    return GameType_Is(eNet_game_type_police_king) && GetCarCount(eVehicle_rozzer) > KING && GetCarSpec(eVehicle_rozzer, KING) == pCar;
}

// A small hit does nothing in the original, and one below 10 cannot be the last one: they are added up
int GameType_KingsArmour(int pUnit, float pDamage) {
    int amount;

    if (pUnit < 0 || pUnit >= COUNT_OF(gKings_bruises)) {
        return 0;
    }
    gKings_bruises[pUnit] += pDamage / (KINGS_ARMOUR + KINGS_ARMOUR_PER_PLAYER * gNumber_of_net_players);
    if (gKings_bruises[pUnit] < 10.0f) {
        return 0;
    }
    amount = (int)gKings_bruises[pUnit];
    gKings_bruises[pUnit] -= amount;
    return amount;
}

int GameType_KingsStrength(void) {
    const tDamage_unit* unit;
    int worst;
    int wheels = 99;
    int i;

    if (GetCarCount(eVehicle_rozzer) <= KING || GetCarSpec(eVehicle_rozzer, KING)->knackered) {
        return 0;
    }
    // as SetKnackeredFlag looks at it
    unit = GetCarSpec(eVehicle_rozzer, KING)->damage_units;
    worst = MAX(MAX(unit[eDamage_engine].damage_level, unit[eDamage_transmission].damage_level), unit[eDamage_driver].damage_level);
    for (i = eDamage_lf_wheel; i <= eDamage_rr_wheel; i++) {
        wheels = MIN(wheels, unit[i].damage_level);
    }
    worst = MAX(worst, wheels);
    return worst >= 99 ? 1 : 100 - worst;
}

void GameType_ChooseLaps(int pLaps) {

    gLaps_wanted = pLaps < 0 ? 0 : pLaps > 99 ? 99
                                              : pLaps;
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
    gCops_wrecked = 0;
    gCops_come = 0;
    gStarted = 0;
    gKing_is_here = 0;
    gLeader_count = 0;
    memset(gCop_counted, 0, sizeof(gCop_counted));
    memset(gKings_bruises, 0, sizeof(gKings_bruises));
    if (Fight()) {
        gTeam_lives = TEAM_LIVES * gNumber_of_net_players;
        gTeam_left = GameType_WithOpponents() ? NetOpponents_Count() : GameType_Is(eNet_game_type_against_cops) ? CopsToWreck()
                                                                                                                : 1;
    }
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

static int WasLeader(tPlayer_ID pID) {
    int i;

    for (i = 0; i < gLeader_count; i++) {
        if (gLeaders[i] == pID) {
            return 1;
        }
    }
    return 0;
}

// Tells everybody when somebody takes the lead or draws level with whoever has it. Nobody leads with nothing
static void Lead(void) {
    tPlayer_ID leaders[COUNT_OF(gNet_players)];
    char text[80];
    int count = 0;
    int best = 0;
    int who = -1; // is new among the leaders
    int players = 0;
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        int score = gNet_players[i].score;

        if (Net_IsGone(i) || score < 0 || score == 1000000) { // out of the game
            continue;
        }
        players++;
        if (score > best) {
            best = score;
            count = 0;
            who = -1;
        }
        if (score == best && best > 0) {
            leaders[count++] = gNet_players[i].ID;
            if (!WasLeader(gNet_players[i].ID)) {
                who = i;
            }
        }
    }
    if (count == 1 && gLeader_count != 1 && who < 0) { // was level with others until now
        for (i = 0; i < gNumber_of_net_players; i++) {
            if (gNet_players[i].ID == leaders[0]) {
                who = i;
            }
        }
    }
    memcpy(gLeaders, leaders, count * sizeof(leaders[0]));
    gLeader_count = count;
    if (who >= 0 && players > 1) {
        snprintf(text, sizeof(text), "%.31s %s", gNet_players[who].player_name, count == 1 ? "TAKES THE LEAD" : "IS TIED FOR THE LEAD");
        NetSendHeadupToEverybody(text);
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

// Counts the wrecks, and lets new ones come: no more than there are to be wrecked, but without an end around the king
static void Cops(void) {
    tU32 now = GetTotalTime();
    int cops = GetCarCount(eVehicle_rozzer);
    int i;

    gCops_come = MAX(gCops_come, cops);
    for (i = GameType_Is(eNet_game_type_police_king) ? KING + 1 : 0; i < cops; i++) {
        if (!GetCarSpec(eVehicle_rozzer, i)->knackered) {
            gCop_counted[i] = 0;
        } else if (!gCop_counted[i]) {
            gCop_counted[i] = 1;
            gCop_wrecked_at[i] = now;
            gCops_wrecked++;
        } else if (now - gCop_wrecked_at[i] > NEXT_COP && (GameType_Is(eNet_game_type_police_king) || gCops_come < CopsToWreck())) {
            if (Cops_Renew(i)) {
                gCop_counted[i] = 0;
                gCops_come++;
            } else {
                gCop_wrecked_at[i] = now - NEXT_COP + 1000;
            }
        }
    }
}

static void King(void) {
    tU32 now = GetTotalTime();

    if (gStarted == 0) {
        gStarted = now;
        StunTheBugger(&gProgram_state.AI_vehicles.cops[KING], KING_COMES);
    }
    if (!gKing_is_here && now - gStarted > KING_COMES) {
        gKing_is_here = 1;
        NetSendHeadupToEverybody("THE POLICE KING IS COMING FOR YOU");
    }
}

// The last new car is used up, and nobody drives any more
static int AllAreOut(void) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (!Net_IsGone(i) && (!gNet_players[i].wasted || gNet_players[i].reposition_time != 0)) {
            return 0;
        }
    }
    return 1;
}

void GameType_Rules(void) {

    switch (gCurrent_net_game->type) {
    case eNet_game_type_clean_streets:
        gTeam_left = PedestriansLeft();
        break;
    case eNet_game_type_wreck_opponents:
        gTeam_left = NumberOfOpponentsLeft();
        break;
    case eNet_game_type_against_cops:
        gTeam_left = MAX(0, CopsToWreck() - gCops_wrecked);
        break;
    case eNet_game_type_police_king:
        gTeam_left = GameType_KingsStrength() > 0;
        break;
    default:
        break;
    }
    if (Net_RaceWinner() != eRace_undecided || gCountdown || RaceIsOver()) {
        return;
    }
    switch (gCurrent_net_game->type) {
    case eNet_game_type_race:
        Race();
        break;
    case eNet_game_type_carnage:
        Lead();
        break;
    case eNet_game_type_clean_streets:
        Lead();
        CleanStreets();
        break;
    case eNet_game_type_police_king:
        King();
        // fall through
    case eNet_game_type_against_cops:
        Cops();
        // fall through
    case eNet_game_type_wreck_opponents:
        if (gTeam_left == 0) {
            DeclareTeamWin();
        } else if (AllAreOut()) {
            EverybodysLost();
        }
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

void GameType_Headups(char* pText, size_t pSize) {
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
        snprintf(pText, pSize, "%s \xf8%d\xfa/%d %s \xf8%d\xfa/%d", GetMiscString(kMiscString_LAP), gLap, gTotal_laps, GetMiscString(kMiscString_CP), gCheckpoint, gCheckpoint_count);
        break;
    case eNet_game_type_clean_streets:
        snprintf(pText, pSize, "LEFT \xf8%d\xfa", gTeam_left);
        if (gTeam_left > 0 && gTeam_left <= SHOW_LAST_PEDS) {
            gShow_peds_on_map = 1;
        }
        break;
    case eNet_game_type_wreck_opponents:
    case eNet_game_type_against_cops:
        snprintf(pText, pSize, "LEFT \xf8%d\xfa CARS \xf8%d\xfa", gTeam_left, MAX(0, gTeam_lives));
        break;
    case eNet_game_type_police_king:
        snprintf(pText, pSize, "KING \xf8%d%%\xfa CARS \xf8%d\xfa", GameType_KingsStrength(), MAX(0, gTeam_lives));
        break;
    default:
        break;
    }
}

int GameType_ScoreText(int pIndex, char* pText, size_t pSize) {
    int score = gNet_players[pIndex].score;

    if (gCurrent_net_game->type < FIRST_NEW) {
        return 0;
    }
    if (score < 0) {
        Text_Copy(pText, pSize, GetMiscString(kMiscString_OUT));
    } else if (gCurrent_net_game->type == eNet_game_type_race) {
        // the lap and the checkpoint they drive to, as in the line under the credits. In short: a network game has the car's picture next to it
        if (gCheckpoint_count > 0 && score < gTotal_laps * gCheckpoint_count) {
            snprintf(pText, pSize, "L%d %s%d", score / gCheckpoint_count + 1, GetMiscString(kMiscString_CP), score % gCheckpoint_count + 1);
        } else {
            snprintf(pText, pSize, "%s %d", GetMiscString(kMiscString_LAP), gTotal_laps); // through the finish
        }
    } else {
        snprintf(pText, pSize, "%d", score);
    }
    return 1;
}
