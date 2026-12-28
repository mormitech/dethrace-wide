// dethrace-wide: what belongs to a game with several players (session.h): who sits here, their names, and starting and ending it

#include "session.h"
#include "controls.h"
#include "displays.h"
#include "globvars.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "harness/perf.h"
#include "harness/text.h"
#include "harness/trace.h"
#include "netchat.h"
#include "netgame.h"
#include "netlink.h"
#include "network.h"
#include "pd/sys.h"
#include "piping.h"
#include "powerup.h"
#include "seat.h"
#include "split.h"
#include "structur.h"
#include "utility.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static tPlayer_ID gID_base;
static int gSession_cars[MAX_SEATS];
static char gSession_own_name[32]; // of the first player, while they play under another one
static int gDelivering;

int Session_IsMultiplayer(void) {

    return gNet_mode != eNet_mode_none;
}

int Session_IsHost(void) {

    return gNet_mode == eNet_mode_host;
}

int Session_IsOnline(void) {

    return gNet_mode != eNet_mode_none && gNet_link->online;
}

int Session_HasRemotePlayers(void) {
    int i;

    for (i = 0; Session_IsOnline() && i < gNumber_of_net_players; i++) {
        if (Session_SeatOfPlayer(i) < 0) {
            return 1;
        }
    }
    return 0;
}

int Session_SeatOfPlayer(int pIndex) {

    return pIndex >= 0 && pIndex < gNumber_of_net_players ? Session_SeatOfID(gNet_players[pIndex].ID) : -1;
}

void Session_NewIDs(void) {
    tU32 parts[6];
    double now = Perf_NowMs();
    void* somewhere = malloc(1);
    tU32 sum = 2166136261u;
    int i;

    // What differs between two computers, and between two games on one: the time to the microsecond, and where the system put things in memory.
    // The game's own random numbers must not be used up here.
    parts[0] = (tU32)time(NULL);
    parts[1] = (tU32)(uint64_t)(now * 1000.0);
    parts[2] = (tU32)(uintptr_t)&parts;
    parts[3] = (tU32)((uint64_t)(uintptr_t)somewhere >> 4);
    parts[4] = (tU32)((uint64_t)(uintptr_t)&gID_base >> 12);
    parts[5] = gID_base;
    free(somewhere);
    for (i = 0; i < (int)sizeof(parts); i++) {
        sum = (sum ^ ((unsigned char*)parts)[i]) * 16777619u;
    }
    sum ^= sum >> 15;
    // The lowest three bits are the seat. Never 0, -1 or -2: they mean "nobody" in messages.
    gID_base = (sum & 0x7ffffff8u) | 0x40000000u;
}

tPlayer_ID Session_IDOfSeat(int pSeat) {

    if (gID_base == 0) {
        Session_NewIDs();
    }
    return gID_base | (tPlayer_ID)pSeat;
}

int Session_CarOfSeat(int pSeat) {

    return gSession_cars[pSeat];
}

int Session_Delivering(void) {

    return gDelivering;
}

int Session_IsReady(int pSeat) {
    int i = Session_PlayerOfSeat(pSeat);

    return i >= 0 && gNet_players[i].player_status == ePlayer_status_ready;
}

void Session_SetReady(int pSeat, int pReady) {
    int i = Session_PlayerOfSeat(pSeat);

    if (i >= 0 && Session_IsReady(pSeat) != pReady) {
        gNet_players[i].player_status = pReady ? ePlayer_status_ready : ePlayer_status_unknown;
        BroadcastStatus();
    }
}

#ifdef DETHRACE_FIX_BUGS

int Session_SeatOfID(tPlayer_ID pID) {
    int i;

    if (gNet_mode != eNet_mode_none || gSeat_count > 1) {
        for (i = 0; i < gSeat_count; i++) {
            if (SEAT_VALUE(tPlayer_ID, i, gLocal_net_ID) == pID) {
                return i;
            }
        }
    }
    return -1;
}

int Session_PlayerOfSeat(int pSeat) {

    return pSeat >= 0 && pSeat < gSeat_count ? SEAT_VALUE(int, pSeat, gThis_net_player_index) : -1;
}

int Session_SeatPlayers(int pCount, const int* pCars) {
    int i;

    if (!Seat_SetCount(pCount)) {
        return 0;
    }
    for (i = 0; i < pCount; i++) {
        gSession_cars[i] = pCars[i];
    }
    for (i = 1; i < pCount; i++) {
        memset(&gSeat_cars[i], 0, sizeof(gSeat_cars[i]));
        Seat_Enter(i);
        // Copies of what belongs to seat 0. Each gets its own screen and sounds with the split screen.
        gRearview_screen = NULL;
        gProgram_state.mirror_on = 0;
        gProgram_state.prat_cam_on = 0;
        gProgram_state.cockpit_on = 0;
        gProgram_state.car_name[0] = '\0';
        gProgram_state.current_car_index = pCars[i];
        snprintf(gProgram_state.player_name[0], sizeof(gProgram_state.player_name[0]), "PLAYER %d", i + 1);
        Text_Copy(gProgram_state.player_name[1], sizeof(gProgram_state.player_name[1]), gProgram_state.player_name[0]);
        gLocal_net_ID = Session_IDOfSeat(i);
        gThis_net_player_index = -1;
        Seat_Leave();
    }
    if (pCount > 1) {
        Split_Prepare();
    }
    return 1;
}

void Session_NamePlayers(char (*pNames)[32]) {
    int i;

    if (gSession_own_name[0] == '\0') {
        Text_Copy(gSession_own_name, sizeof(gSession_own_name), gProgram_state.player_name[0]);
    }
    for (i = 0; i < gSeat_count; i++) {
        int seat = Seat_Switch(i);

        Text_Copy(gProgram_state.player_name[0], sizeof(gProgram_state.player_name[0]), pNames[i]);
        Seat_Switch(seat);
    }
}

void Session_ListChanged(void) {
    int seat, i;

    for (seat = 0; gSeat_count > 1 && seat < gSeat_count; seat++) {
        SEAT_VALUE(int, seat, gThis_net_player_index) = -1;
        for (i = 0; i < gNumber_of_net_players; i++) {
            if (gNet_players[i].ID == SEAT_VALUE(tPlayer_ID, seat, gLocal_net_ID)) {
                SEAT_VALUE(int, seat, gThis_net_player_index) = i;
            }
        }
    }
    if (gProgram_state.racing) {
        Piping_CarsChanged();
    }
}

void Session_CarLoaded(int pPlayer_index) {
    int seat = Seat_OfCar(gNet_players[pPlayer_index].car);

    if (seat > 0) {
        SEAT_VALUE(br_actor*, seat, gSelf) = gNet_players[pPlayer_index].car->car_master_actor;
        SEAT_VALUE(int, seat, gProgram_state.current_car_index) = gNet_players[pPlayer_index].car_index; // it can be another car in every race
        // Loaded as the car of somebody else, without cockpit pictures; from here on a player here drives it (DisposeCar knows)
        gNet_players[pPlayer_index].car->driver = eDriver_local_human;
        Split_CarComes(gNet_players[pPlayer_index].car);
    }
}

void Session_GameBegins(void) {
    int i;
    int rank = gProgram_state.rank;
    int credits = gProgram_state.credits;

    if (gNet_mode == eNet_mode_none) {
        return;
    }
    for (i = 1; i < gSeat_count; i++) {
        Seat_Enter(i);
        gProgram_state.rank = rank;
        gProgram_state.credits = credits;
        gProgram_state.number_of_cars = 1;
        Seat_Leave();
    }
}

// What InitRace does for seat 0, as far as it belongs to a player
void Session_RaceBegins(void) {
    int i;
    int credits = gProgram_state.credits_earned;

    if (gNet_mode == eNet_mode_none) {
        return;
    }
    for (i = 1; i < gSeat_count; i++) {
        Seat_Enter(i);
        ClearHeadups();
        InitPowerups();
        ResetRecoveryVouchers();
        gNet_cash_headup = NewTextHeadupSlot(eHeadupSlot_cash_network, 0, 0, -kFont_NEWHITE, "");
        gNet_ped_headup = NewTextHeadupSlot(eHeadupSlot_ped_network, 0, 0, -kFont_NEWHITE, "");
        gProgram_state.credits_earned = credits;
        gProgram_state.credits_lost = 0;
        gProgram_state.peds_killed = 0;
        gProgram_state.revs = 2000;
        gProgram_state.which_view = eView_forward;
        gProgram_state.new_view = eView_undefined;
        gMap_mode = 0;
        gShow_opponents = gCurrent_net_game->options.show_players_on_map;
        gShow_peds_on_map = gCurrent_net_game->options.show_peds_on_map;
        gOn_drugs = 0;
        gFree_repairs = 0;
        gLap = 1;
        gCheckpoint = 1;
        gRace_finished = 0;
        gRace_over_reason = eRace_not_over_yet;
        Seat_Leave();
    }
    if (gSeat_count > 1) {
        Split_RaceBegins();
    }
}

// Loading, waiting for the others, driving, the menu: that happens to everybody at a computer at once. Only seat 0 reports it. Being recovered
// happens to one player.
void Session_StatusChanged(tPlayer_status pNew_status) {
    tNet_game_player_info* player;
    int i;

    if (gSeat_count < 2 || gSeat_active != 0) {
        return;
    }
    if (pNew_status == ePlayer_status_recovering) {
        pNew_status = ePlayer_status_racing; // the others drive on, also when the menu was closed during it
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        player = &gNet_players[i];
        if (Session_SeatOfPlayer(i) < 1 || (pNew_status == ePlayer_status_racing && player->player_status == ePlayer_status_recovering)) {
            continue;
        }
        player->player_status = pNew_status;
        if (player->car->disabled && pNew_status >= ePlayer_status_racing) {
            EnableCar(player->car);
        } else if (!player->car->disabled && pNew_status < ePlayer_status_racing) {
            DisableCar(player->car);
        }
    }
}

void Session_Ended(void) {
    Chat_GameBegins();

    if (gSeat_count > 1) {
        Seat_SetCount(1);
        Split_Finish();
    }
    if (gSession_own_name[0] != '\0') {
        Text_Copy(gProgram_state.player_name[0], sizeof(gProgram_state.player_name[0]), gSession_own_name);
        gSession_own_name[0] = '\0';
    }
}

void Session_ShowToOthers(const char* pText) {
    char text[256];
    int from = gSeat_active;
    int i;

    if (gSeat_count < 2 || gNet_mode == eNet_mode_none || !gProgram_state.racing) {
        return;
    }
    snprintf(text, sizeof(text), "%s", pText);
    for (i = 0; i < gSeat_count; i++) {
        if (i != from) {
            Seat_Switch(i);
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 3000, -kFont_MEDIUMHD, text);
        }
    }
    Seat_Switch(from);
}

void Session_Deliver(int pSeat, tNet_message* pMessage) {
    int from = gSeat_active;
    int outer = gDelivering;

    pMessage->sender = gLocal_net_ID;
    pMessage->senders_time_stamp = PDGetTotalTime();
    pMessage->num_contents = 1;
    pMessage->guarantee_number = 0;
    Seat_Switch(pSeat);
    gDelivering = 1;
    ReceivedMessage(pMessage, NULL, GetRaceTime());
    gDelivering = outer;
    Seat_Switch(from);
}

void Session_Arrived(tNet_message* pMessage, void* pSender_address, tU32 pReceive_time) {
    int type = pMessage->contents.header.type;
    int news = pMessage->num_contents == 1 && (type == NETMSGID_RACEOVER || type == NETMSGID_WASTED || type == NETMSGID_HEADUP);
    int whom = news && gSeat_count > 1 && pMessage->version != NET_FOR_ALL ? Session_SeatOfID((tPlayer_ID)pMessage->version) : -1;
    int from = gSeat_active;
    int outer = gDelivering;
    int i;

    if (whom <= 0) {
        ReceivedMessage(pMessage, pSender_address, pReceive_time);
    }
    if (!news || whom == 0) {
        return;
    }
    for (i = 1; i < gSeat_count; i++) {
        if (whom < 0 || whom == i) {
            Seat_Switch(i);
            gDelivering = whom < 0;
            ReceivedMessage(pMessage, pSender_address, pReceive_time);
            gDelivering = outer;
        }
    }
    Seat_Switch(from);
}

#else

void Session_Arrived(tNet_message* pMessage, void* pSender_address, tU32 pReceive_time) {
    ReceivedMessage(pMessage, pSender_address, pReceive_time);
}

int Session_SeatOfID(tPlayer_ID pID) {
    return pID == gLocal_net_ID ? 0 : -1;
}

int Session_PlayerOfSeat(int pSeat) {
    return pSeat == 0 ? gThis_net_player_index : -1;
}

int Session_SeatPlayers(int pCount, const int* pCars) {
    gSession_cars[0] = pCars[0];
    return pCount == 1;
}

void Session_ListChanged(void) {
}

void Session_CarLoaded(int pPlayer_index) {
}

void Session_GameBegins(void) {
}

void Session_RaceBegins(void) {
}

void Session_StatusChanged(tPlayer_status pNew_status) {
}

void Session_Ended(void) {
}

void Session_ShowToOthers(const char* pText) {
}

void Session_Deliver(int pSeat, tNet_message* pMessage) {
}

#endif
