// mormiRace: players of a network game: who leaves or is thrown out, the scores of our game types, and the dents of their cars

#include "netplayers.h"
#include "gametype.h"
#include "globvars.h"
#include "globvrpb.h"
#include "harness/text.h"
#include "harness/trace.h"
#include "netgame.h"
#include "netonline.h"
#include "netopponents.h"
#include "network.h"
#include "session.h"
#include "utility.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

// Players at other computers who have left while somebody else there plays on
static tPlayer_ID gGone[COUNT_OF(gNet_players)];

// mormiRace: three bits can say 7, but the tables of the physics end at 5
int Level(unsigned int pBits) {
#ifdef DETHRACE_FIX_BUGS
    return MIN((int)(pBits & 7), 5);
#else
    return pBits & 7;
#endif
}

// mormiRace: the score that says who is ahead. In a checkpoint game the lower 16 bits are which checkpoints are left; the original compared those too,
// so of two players with as many left, the one with the later checkpoints was behind
int NetScoreInOrder(int pIndex) {
    int score = gNet_players[pIndex].score;

#ifdef DETHRACE_FIX_BUGS
    if (gCurrent_net_game->type == eNet_game_type_checkpoint && score >= 0 && score != 1000000) {
        return score >> 16;
    }
#endif
    return score;
}

// mormiRace: the score of this player in words. pFlash is 0 while something that flashes is not to be seen
void NetScoreText(int pIndex, int pFlash, char* pText, size_t pSize) {

    if (abs(gNet_players[pIndex].score) == 1000000) {
        if (pFlash) {
            Text_Copy(pText, pSize, GetMiscString(kMiscString_WASTED_173));
        } else {
            pText[0] = '\0';
        }
    } else if (!GameType_ScoreText(pIndex, pText, pSize)) {
        switch (gCurrent_net_game->type) {
        case eNet_game_type_fight_to_death:
            snprintf(pText, pSize, "%d%%", gNet_players[pIndex].score);
            break;
        case eNet_game_type_car_crusher:
        case eNet_game_type_carnage:
            snprintf(pText, pSize, "%d", gNet_players[pIndex].score);
            break;
        case eNet_game_type_checkpoint:
            snprintf(pText, pSize, "%d left", gNet_players[pIndex].score >> 16);
            break;
        case eNet_game_type_tag:
        case eNet_game_type_foxy:
            if (gNet_players[pIndex].score < 0) {
                snprintf(pText, pSize, "%s", GetMiscString(kMiscString_OUT));
            } else {
                if (pIndex != gIt_or_fox || pFlash) {
                    TimerString(gNet_players[pIndex].score, pText, 0, 1);
                } else {
                    pText[0] = '\0';
                }
            }
            break;
        case eNet_game_type_sudden_death:
            if (gNet_players[pIndex].score >= 0) {
                snprintf(pText, pSize, "%s -%d-", GetMiscString(kMiscString_IN), gNet_players[pIndex].score);
            } else {
                if (pFlash) {
                    snprintf(pText, pSize, "%s", GetMiscString(kMiscString_OUT));
                } else {
                    pText[0] = '\0';
                }
            }
            // break;

        default:
            break;
        }
    }
}

#ifdef DETHRACE_FIX_BUGS

int Net_RaceWinner(void) {

    return gRace_winner;
}

int Net_RacePoints(int pIndex) {

    return gNet_players[pIndex].games_score - gScores_before[pIndex];
}

int Net_IsGone(int pIndex) {
    int i;

    for (i = 0; i < COUNT_OF(gGone); i++) {
        if (gGone[i] != 0 && gGone[i] == gNet_players[pIndex].ID) {
            return 1;
        }
    }
    return Seat_IsGone(Session_SeatOfPlayer(pIndex));
}

int PlayerGone(int pIndex) {

    return Net_IsGone(pIndex);
}

static void SetGone(int pIndex) {
    static int next;

    if (Session_SeatOfPlayer(pIndex) >= 0) {
        Seat_SetGone(Session_SeatOfPlayer(pIndex));
    } else {
        gGone[next] = gNet_players[pIndex].ID; // IDs are never used again, so nobody has to be taken out
        next = (next + 1) % COUNT_OF(gGone);
    }
}

int LastPlace(void) {
    tNet_game_type type = gCurrent_net_game->type;

    return type == eNet_game_type_checkpoint ? 1000000 : type == eNet_game_type_tag || type == eNet_game_type_sudden_death || type >= eNet_game_type_race ? -1
                                                                                                                                                          : -1000000;
}

void Net_PlayerLeaves(int pIndex) {
    tNet_game_player_info* p = &gNet_players[pIndex];
    tNet_game_type type = gCurrent_net_game->type;
    char s[256];
    int left = 0;
    int last = -1;
    int i;

    if (pIndex < 0 || pIndex >= gNumber_of_net_players || (Session_SeatOfPlayer(pIndex) < 0 && gNet_mode != eNet_mode_host) || PlayerGone(pIndex)) {
        return;
    }
    LOG_INFO("%s leaves the race", p->player_name);
    SetGone(pIndex);
    p->car->knackered = 1;
    p->car->time_to_recover = 0;
    p->wasted = 1;
    p->reposition_time = 0;
    p->last_waste_message = 0;
    DisableCar(p->car);
    if (gNet_mode == eNet_mode_client) {
        // The host decides what it means for the race, and tells everybody
        tNet_message* message;
        int from = Seat_Switch(Session_SeatOfPlayer(pIndex));

        message = NetBuildMessage(NETMSGID_LEAVE, 0);
        NetGuaranteedSendMessageToHost(gCurrent_net_game, message, NULL);
        Seat_Switch(from);
        return;
    }
    p->player_status = ePlayer_status_loading;
    snprintf(s, sizeof(s), "%s %s", p->player_name, GetMiscString(kMiscString_HasLeftTheGame));
    NetSendHeadupToEverybody(s);
    if (gRace_winner != eRace_undecided) {
        return;
    }
    // behind all others in the table, the way each game type counts
    p->score = LastPlace();
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (PlayerGone(i)
            || (type == eNet_game_type_fight_to_death && gNet_players[i].wasted)
            || ((type == eNet_game_type_tag || type == eNet_game_type_sudden_death) && gNet_players[i].score < 0)) {
            continue; // gone, or out already
        }
        left++;
        last = i;
    }
    if (left == 1 && !GameType_IsTeam()) {
        DeclareWinner(last);
    } else if (left == 0) {
        EverybodysLost();
    } else if ((type == eNet_game_type_tag || type == eNet_game_type_foxy) && gIt_or_fox == pIndex) {
        SelectRandomItOrFox(pIndex);
    }
}

// The host throws a player out. If somebody else plays at the same computer, only that player goes; if not, the computer, and it cannot come back
void Net_ThrowOut(int pIndex) {
    tNet_message* message;
    int computer;
    int i;

    if (gNet_mode != eNet_mode_host || pIndex < 0 || pIndex >= gNumber_of_net_players || Session_SeatOfPlayer(pIndex) >= 0) {
        return;
    }
    computer = NetOnline_ComputerOf(pIndex);
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (i != pIndex && NetOnline_ComputerOf(i) == computer && !Net_IsGone(i)) {
            message = NetBuildMessage(NETMSGID_DISABLECAR, 0);
            message->contents.data.disable_car.player = gNet_players[pIndex].ID;
            NetGuaranteedSendMessageToPlayer(gCurrent_net_game, message, gNet_players[pIndex].ID, NULL);
            Net_PlayerLeaves(pIndex);
            return;
        }
    }
    NetOnline_Kick(computer);
}

// Of everybody at this computer. The original counts the pedestrians of all players in one number; here each player has their own
int PedestriansKilled(void) {
    int killed = 0;
    int i;

    for (i = 0; i < gSeat_count; i++) {
        killed += SEAT_VALUE(int, i, gProgram_state.peds_killed);
    }
    return killed;
}

int NetCarIsDrivenHere(tCar_spec* pCar) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].car == pCar) {
            return Session_SeatOfPlayer(i) >= 0;
        }
    }
    return gNet_mode != eNet_mode_client;
}

int NetDentIsDecidedHere(tCar_spec* pCar, int pHit_a_car) {

    if (gNet_mode == eNet_mode_none) {
        return 1;
    }
    return pHit_a_car ? gNet_mode == eNet_mode_host : NetCarIsDrivenHere(pCar);
}

void SendDent(tPlayer_ID pID, int pWhich, br_vector3* pEnergy_vector) {
    tNet_contents* contents;

    contents = gNet_mode == eNet_mode_host ? NetGetBroadcastContents(NETMSGID_CRUSHPOINT, 0) : NetGetToHostContents(NETMSGID_CRUSHPOINT, 0);
    contents->data.crush.id = pID;
    contents->data.crush.vertex = pWhich;
    BrVector3Copy(&contents->data.crush.energy_vector, pEnergy_vector);
}

void NetSendDent(tCar_spec* pCar, int pModel_index, int pCrush_point_index, br_vector3* pEnergy_vector) {
    int i;

    if (pModel_index >= DENT_OF_DRIVER >> DENT_MODEL_SHIFT || pCrush_point_index > DENT_POINT) {
        return;
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].car == pCar) {
            SendDent(gNet_players[i].ID, (gNet_mode == eNet_mode_client ? DENT_OF_DRIVER : 0) | pModel_index << DENT_MODEL_SHIFT | pCrush_point_index, pEnergy_vector);
            return;
        }
    }
    if (gNet_mode == eNet_mode_host && pCar->driver == eDriver_oppo) {
        SendDent(NetOpponents_IDOfCar(pCar), pModel_index << DENT_MODEL_SHIFT | pCrush_point_index, pEnergy_vector);
    }
}

#endif
