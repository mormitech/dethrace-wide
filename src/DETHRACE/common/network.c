#ifdef DETHRACE_PLATFORM_LAB
#include "harness/lab.h"
#endif
#include "harness/camtune.h"
#include "harness/text.h"
#include "network.h"
#include "netopponents.h"
#include "brender.h"
#include "car.h"
#include "controls.h"
#include "displays.h"
#include "errors.h"
#include "globvars.h"
#include "globvrbm.h"
#include "globvrkm.h"
#include "globvrpb.h"
#include "graphics.h"
#include "harness/hooks.h"
#include "harness/trace.h"
#include "loading.h"
#include "netlink.h"
#include "netonline.h"
#include "netgame.h"
#include "netchat.h"
#include "newgame.h"
#include "oil.h"
#include "opponent.h"
#include "pd/net.h"
#include "pd/sys.h"
#include "pedestrn.h"
#include "piping.h"
#include "powerup.h"
#include "pratcam.h"
#include "replay.h"
#include "seat.h"
#include "session.h"
#include "spark.h"
#include "structur.h"
#include "utility.h"
#include "weather.h"
#include "world.h"
#include <stdlib.h>

tU32 gMess_max_flags;
tU32 gMess_mid_flags;
tU32 gMess_min_flags;

// GLOBAL: CARM95 0x0050d224
tU32 gGuarantee_number = 1;

// GLOBAL: CARM95 0x0050d228
int gNet_service_disable = 0;

// GLOBAL: CARM95 0x0050d22c
int gIn_net_service = 0;

// GLOBAL: CARM95 0x0050d230
int gPlayer_list_batch_number = 0;

// GLOBAL: CARM95 0x0050d234
int gOnly_receive_guarantee_replies = 0;

// GLOBAL: CARM95 0x0050d238
void* gMessage_to_free;

// GLOBAL: CARM95 0x0050d23c
tNet_message* gBroadcast_stack;

// GLOBAL: CARM95 0x0050d240
tNet_message* gTo_host_stack;

// GLOBAL: CARM95 0x0050d244
tU32 gLast_flush_message = 0;

// GLOBAL: CARM95 0x0050d248
// dethrace-wide: as many as there are messages. It was 33, and a new message was read from behind the end
int gRace_only_flags[NETMSGID_NONE + 1] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1,
    1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1,
    0
};

// GLOBAL: CARM95 0x0050d2cc
int gJoin_list_mode;

// GLOBAL: CARM95 0x00535dd0
tNet_game_player_info gNew_net_players[6];

// GLOBAL: CARM95 0x00534c90
tGuaranteed_message gGuarantee_list[100]; // DOS debug symbols has this as [150]

// GLOBAL: CARM95 0x00534c70
tMid_message* gMid_messages;

// GLOBAL: CARM95 0x00534c74
tU32 gLast_player_list_received;

// GLOBAL: CARM95 0x00534c7c
tMin_message* gMin_messages;

// GLOBAL: CARM95 0x00535dc0
void (*gAdd_proc)(tNet_game_details*);

// GLOBAL: CARM95 0x00534c64
int gReceiving_batch_number;

// GLOBAL: CARM95 0x00536250
int gReceiving_new_players;

// GLOBAL: CARM95 0x00534c80
tMax_message* gMax_messages;

// GLOBAL: CARM95 0x00534c58
int gNext_guarantee;

// GLOBAL: CARM95 0x00534c84
tU32 gAsk_time;

// GLOBAL: CARM95 0x00534c6c
int gNet_initialised;

// GLOBAL: CARM95 0x00534c60
int gDont_allow_joiners;

// GLOBAL: CARM95 0x00536254
tNet_game_details* gCurrent_join_poll_game;

// GLOBAL: CARM95 0x00534c8c
int gMessage_header_size;

// GLOBAL: CARM95 0x00534c5c
int gJoin_poll_index;

// GLOBAL: CARM95 0x00534c88
int gJoin_request_denied;

// GLOBAL: CARM95 0x00534c68
int gHost_died;

// GLOBAL: CARM95 0x00535dc4
int gCar_was_taken;

// GLOBAL: CARM95 0x00534c78
int gBastard_has_answered;

// GLOBAL: CARM95 0x00535dc8
int gTime_for_next_one;

// GLOBAL: CARM95 0x005514d4
int gReceived_game_scores;

#define MIN_MESSAGES_CAPACITY 20
#define MID_MESSAGES_CAPACITY 10
#define MAX_MESSAGES_CAPACITY 20
#define NETMSG_BLOCK_NEXT(p) (*(void**)(p))

#define MAX_MESAGE_STACK_SIZE 512

// IDA: int __cdecl NetInitialise()
// FUNCTION: CARM95 0x004463c0
int NetInitialise(void) {
    int i;

    SwitchToRealResolution();
    InitAbuseomatic();
    gNet_service_disable = 0;
    gIn_net_service = 0;
    gMessage_header_size = gNet_link->header_size();
    gOnly_receive_guarantee_replies = 0;
    // gMin_messages = BrMemAllocate(MIN_MESSAGES_CAPACITY * (gMessage_header_size + sizeof(tMin_message)), kMem_net_min_messages);
    gMin_messages = BrMemAllocate(20 * (gMessage_header_size + sizeof(tMin_message)), kMem_net_min_messages);
    gMid_messages = BrMemAllocate(MID_MESSAGES_CAPACITY * (gMessage_header_size + sizeof(tMid_message)), kMem_net_mid_messages);
    gMax_messages = BrMemAllocate(MAX_MESSAGES_CAPACITY * (gMessage_header_size + sizeof(tMax_message)), kMem_net_max_messages);
    for (i = 0; i < MIN_MESSAGES_CAPACITY; i++) {
        *(gMin_messages[i].buffer + gMessage_header_size + offsetof(tNet_message, contents.header.type)) = NETMSGID_NONE;
    }
    for (i = 0; i < MID_MESSAGES_CAPACITY; i++) {
        *(gMid_messages[DR_FF(i)].buffer + gMessage_header_size + offsetof(tNet_message, contents.header.type)) = NETMSGID_NONE;
    }
    for (i = 0; i < MAX_MESSAGES_CAPACITY; i++) {
        *(gMax_messages[i].buffer + gMessage_header_size + offsetof(tNet_message, contents.header.type)) = NETMSGID_NONE;
    }
    Session_NewIDs();
    gNet_initialised = gNet_link->open() == 0;
    if (gNet_initialised) {
        InitNetHeadups();
    }
    GenerateItFoxShadeTable();
    gDont_allow_joiners = 0;
    SwitchToLoresMode();
    return !gNet_initialised;
}

// IDA: int __cdecl NetShutdown()
// FUNCTION: CARM95 0x0044657f
int NetShutdown(void) {
    int err;
    int i;

    err = gNet_link->close();
    gNet_link = &gLink_network;
    DisposeAbuseomatic();
    BrMemFree(gMin_messages);
    BrMemFree(gMid_messages);
    BrMemFree(gMax_messages);
    DisposeNetHeadups();
    return err;
}

// IDA: void __cdecl ShutdownNetIfRequired()
// FUNCTION: CARM95 0x004465d1
void ShutdownNetIfRequired(void) {

    if (gNet_initialised) {
        NetShutdown();
        gNet_initialised = 0;
    }
}

// IDA: void __cdecl DisableNetService()
// FUNCTION: CARM95 0x004465f8
void DisableNetService(void) {

    gNet_service_disable = 1;
}

// IDA: void __cdecl ReenableNetService()
// FUNCTION: CARM95 0x0044660d
void ReenableNetService(void) {

    gNet_service_disable = 0;
}

// IDA: int __cdecl PermitNetServiceReentrancy()
// FUNCTION: CARM95 0x00446622
int PermitNetServiceReentrancy(void) {
    // Present in symbol dump, but not present in win95 code
    // int prev;

    if (gIn_net_service) {
        gIn_net_service = 0;
        return 1;
    } else {
        return 0;
    }
}

// IDA: void __cdecl HaltNetServiceReentrancy()
// FUNCTION: CARM95 0x0044665a
void HaltNetServiceReentrancy(void) {

    gIn_net_service = 1;
}

// IDA: void __usercall NetSendHeadupToAllPlayers(char *pMessage@<EAX>)
// FUNCTION: CARM95 0x0044666f
void NetSendHeadupToAllPlayers(char* pMessage) {
    tNet_contents* the_contents;

    if (gNet_mode) {
        Session_ShowToOthers(pMessage);
        the_contents = NetGetBroadcastContents(NETMSGID_HEADUP, 0);
        Text_Copy(the_contents->data.headup.text, sizeof(the_contents->data.headup.text), pMessage);
    }
}

// IDA: void __usercall NetSendHeadupToEverybody(char *pMessage@<EAX>)
// FUNCTION: CARM95 0x004466c1
void NetSendHeadupToEverybody(char* pMessage) {
    tNet_contents* the_contents;

    if (gNet_mode != eNet_mode_none) {
        if (gProgram_state.racing) {
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 3000, -kFont_MEDIUMHD, pMessage);
        }
        Session_ShowToOthers(pMessage);
        the_contents = NetGetBroadcastContents(NETMSGID_HEADUP, 0);
        Text_Copy(the_contents->data.headup.text, sizeof(the_contents->data.headup.text), pMessage);
    }
}

// IDA: void __usercall NetSendHeadupToPlayer(char *pMessage@<EAX>, tPlayer_ID pPlayer@<EDX>)
// FUNCTION: CARM95 0x00446737
void NetSendHeadupToPlayer(char* pMessage, tPlayer_ID pPlayer) {
    tNet_message* message;

    if (gNet_mode != eNet_mode_none) {
        if (gLocal_net_ID == pPlayer) {
            if (gProgram_state.racing) {
                NewTextHeadupSlot(eHeadupSlot_misc, 0, 3000, -kFont_MEDIUMHD, pMessage);
            }
        } else {
            message = NetBuildMessage(NETMSGID_HEADUP, 0);
            Text_Copy(message->contents.data.headup.text, sizeof(message->contents.data.headup.text), pMessage);
            NetGuaranteedSendMessageToPlayer(gCurrent_net_game, message, pPlayer, 0);
        }
    }
}

// IDA: void __cdecl InitialisePlayerStati()
// FUNCTION: CARM95 0x0044754e
void InitialisePlayerStati(void) {
    int i;

    for (i = 0; i < COUNT_OF(gNet_players); i++) {
        gNet_players[i].last_heard_from_him = PDGetTotalTime();
        gNet_players[i].player_status = ePlayer_status_loading;
    }
}

// IDA: void __cdecl LeaveTempGame()
// FUNCTION: CARM95 0x00446847
void LeaveTempGame(void) {

    if (gCurrent_join_poll_game != NULL) {
        NetLeaveGameLowLevel(gCurrent_join_poll_game);
    }
    gTime_for_next_one = 1;
    gCurrent_join_poll_game = NULL;
}

// IDA: void __cdecl DisposeCurrentJoinPollGame()
// FUNCTION: CARM95 0x00446881
void DisposeCurrentJoinPollGame(void) {

    if (gCurrent_join_poll_game != NULL) {
        NetDisposeGameDetails(gCurrent_join_poll_game);
        gCurrent_join_poll_game = NULL;
    }
}

// IDA: void __cdecl DoNextJoinPoll()
// FUNCTION: CARM95 0x0044a179
void DoNextJoinPoll(void) {
    tNet_message* the_message;

#ifdef DETHRACE_FIX_BUGS
    if (gNet_link->found != NULL) {
        // dethrace-wide: whoever is found has said everything already, and nobody has to be asked one after the other
        tNet_game_details found;
        tNet_game_details* game;
        int i;

        for (i = 0; i < 32 && gNet_link->found(&found); i++) {
            game = NetAllocatePIDGameDetails();
            *game = found;
            gAdd_proc(game);
        }
        return;
    }
#endif
    if (gTime_for_next_one) {
        gCurrent_join_poll_game = NetAllocatePIDGameDetails();
        if (gCurrent_join_poll_game != NULL) {
            if (PDNetGetNextJoinGame(gCurrent_join_poll_game, gJoin_poll_index)) {
                if (!NetJoinGameLowLevel(gCurrent_join_poll_game, "!TEMP!")) {
                    gTime_for_next_one = 0;
                    the_message = NetBuildMessage(NETMSGID_SENDMEDETAILS, 0);
                    NetSendMessageToAddress(gCurrent_join_poll_game, the_message, gCurrent_join_poll_game);
                    gBastard_has_answered = 0;
                    gAsk_time = PDGetTotalTime();
                } else {
                    DisposeCurrentJoinPollGame();
                }
                gJoin_poll_index++;
            } else {
                gJoin_poll_index = 0;
                if (gCurrent_join_poll_game != NULL) {
                    DisposeCurrentJoinPollGame();
                }
            }
        }
    } else {
        if (gBastard_has_answered) {
            gAdd_proc(gCurrent_join_poll_game);
            LeaveTempGame();
        } else {
            if (PDGetTotalTime() - gAsk_time > 10000) {
                LeaveTempGame();
                DisposeCurrentJoinPollGame();
            }
        }
    }
}

// IDA: void __usercall NetStartProducingJoinList(void (*pAdd_proc)(tNet_game_details*)@<EAX>)
// FUNCTION: CARM95 0x004467d9
void NetStartProducingJoinList(void (*pAdd_proc)(tNet_game_details*)) {

    gAdd_proc = pAdd_proc;
    gJoin_list_mode = 1;
    gBastard_has_answered = 0;
    gTime_for_next_one = 1;
    gJoin_poll_index = 0;
    gCurrent_join_poll_game = NULL;
    gNet_link->search(1);
}

// IDA: void __cdecl NetEndJoinList()
// FUNCTION: CARM95 0x00446823
void NetEndJoinList(void) {

    gJoin_list_mode = 0;
    DisposeCurrentJoinPollGame();
#ifdef DETHRACE_FIX_BUGS
    if (gNet_link->found == NULL) // else the search made no connection that would have to end
#endif
        LeaveTempGame();
    gNet_link->search(0);
}

// IDA: void __usercall NetDisposePIDGameInfo(tNet_game_details *pDetails@<EAX>)
// FUNCTION: CARM95 0x004468b1
void NetDisposePIDGameInfo(tNet_game_details* pDetails) {

    if (pDetails != NULL) {
        BrMemFree(pDetails);
    }
}

// IDA: void __usercall NetDisposeGameDetails(tNet_game_details *pDetails@<EAX>)
// FUNCTION: CARM95 0x004468d2
void NetDisposeGameDetails(tNet_game_details* pDetails) {

    // LOG_WARN("NetDisposeGameDetails(%p)", pDetails);
    if (pDetails != NULL) {
        NetDisposePIDGameInfo(pDetails);
    }
}

// IDA: tNet_game_details* __cdecl NetAllocatePIDGameDetails()
// FUNCTION: CARM95 0x0044759d
tNet_game_details* NetAllocatePIDGameDetails(void) {
    tNet_game_details* game;

    game = BrMemAllocate(sizeof(tNet_game_details), kMem_net_pid_details);
    return game;
}

// IDA: void __usercall NetLeaveGameLowLevel(tNet_game_details *pDetails@<EAX>)
// FUNCTION: CARM95 0x004468f3
void NetLeaveGameLowLevel(tNet_game_details* pDetails) {

    if (gNet_mode == eNet_mode_host) {
        gNet_link->finish(gCurrent_net_game);
    } else {
        gNet_link->leave(pDetails);
    }
}

// IDA: void __usercall NetLeaveGame(tNet_game_details *pNet_game@<EAX>)
// FUNCTION: CARM95 0x0044692a
void NetLeaveGame(tNet_game_details* pNet_game) {
    tNet_message* the_message;
    char s[256];
    char* s2;
    int i;
    int must_revert_reentrancy;

    if (gNet_mode != eNet_mode_none) {
        gOnly_receive_guarantee_replies = 1;
        if (gNet_mode == eNet_mode_host) {
            gDont_allow_joiners = 1;
            the_message = NetBuildMessage(NETMSGID_HOSTICIDE, 0);
            must_revert_reentrancy = PermitNetServiceReentrancy();
            NetGuaranteedSendMessageToAllPlayers(pNet_game, the_message, NULL);
            if (must_revert_reentrancy) {
                HaltNetServiceReentrancy();
            }
        } else if (!gHost_died) {
            the_message = NetBuildMessage(NETMSGID_LEAVE, 0);
            NetGuaranteedSendMessageToHost(pNet_game, the_message, NULL);
            strcpy(s, gProgram_state.player_name[0]);
            s2 = GetMiscString(kMiscString_HasLeftTheGame);
            strcat(s, " ");
            strcat(s, s2);
            NetSendHeadupToAllPlayers(s);
        }
        for (i = 0; i < gNumber_of_net_players; i++) {
            DisposeCarN(i);
        }
        ClearOutStorageSpace(&gOur_car_storage_space);
        ClearOutStorageSpace(&gNet_cars_storage_space);
        must_revert_reentrancy = PermitNetServiceReentrancy();
        NetSendMessageStacks();
        NetWaitForGuaranteeReplies();
        NetLeaveGameLowLevel(gCurrent_net_game);
        if (must_revert_reentrancy) {
            HaltNetServiceReentrancy();
        }
        gCurrent_net_game = NULL;
        gNet_mode = eNet_mode_none;
        gNumber_of_net_players = 0;
        gProgram_state.prog_status = eProg_idling;
        gOnly_receive_guarantee_replies = 0;
#ifdef DETHRACE_FIX_BUGS
        BrMemFree(gCar_details);
        gCar_details = NULL;
        Session_Ended();
#endif
    }
}

// IDA: void __usercall NetSetPlayerSystemInfo(tNet_game_player_info *pPlayer@<EAX>, void *pSender_address@<EDX>)
// FUNCTION: CARM95 0x00446b3b
void NetSetPlayerSystemInfo(tNet_game_player_info* pPlayer, void* pSender_address) {

    gNet_link->set_address(pPlayer, pSender_address);
}

// IDA: void __usercall NetDisposePlayer(tNet_game_player_info *pPlayer@<EAX>)
// FUNCTION: CARM95 0x00446b56
void NetDisposePlayer(tNet_game_player_info* pPlayer) {

    PDNetDisposePlayer(pPlayer);
}

// IDA: void __usercall FillInThisPlayer(tNet_game_details *pGame@<EAX>, tNet_game_player_info *pPlayer@<EDX>, int pCar_index@<EBX>, int pHost@<ECX>)
// FUNCTION: CARM95 0x004475c5
void FillInThisPlayer(tNet_game_details* pGame, tNet_game_player_info* pPlayer, int pCar_index, int pHost) {

    pPlayer->host = pHost;
    pPlayer->ID = NetExtractPlayerID(pGame);
    strcpy(pPlayer->player_name, gProgram_state.player_name[0]);
    pPlayer->this_players_time_stamp = PDGetTotalTime();
    pPlayer->car_index = pCar_index;
    pPlayer->reposition_time = 0;
    pPlayer->last_waste_message = 0;
    pPlayer->wasteage_attributed = 0;
    pPlayer->name_not_clipped = 1;
    pPlayer->played = 0;
    pPlayer->won = 0;
    pPlayer->games_score = 0;
    pPlayer->race_stuff_initialised = 0;
    if (pGame->options.random_car_choice && (pGame->options.car_choice == eNet_car_all || pGame->options.car_choice == eNet_car_both)) {
        pPlayer->next_car_index = -1;
    }
    InitialisePlayerScore(pPlayer);
}

// IDA: void __usercall LoadCarN(int pIndex@<EAX>, tNet_game_player_info *pPlayer@<EDX>)
// FUNCTION: CARM95 0x0044725a
void LoadCarN(int pIndex, tNet_game_player_info* pPlayer) {
    int switched_res;

#ifdef DETHRACE_FIX_BUGS
    // dethrace-wide: another player at this computer. Their car is drawn from outside and has no cockpit, so it is loaded like that of a network player
    if (Session_SeatOfID(pPlayer->ID) > 0) {
        pPlayer->car = &gSeat_cars[Session_SeatOfID(pPlayer->ID)];
    } else
#endif
        pPlayer->car = BrMemAllocate(sizeof(tCar_spec), kMem_net_car_spec);
    switched_res = SwitchToRealResolution();
    LoadCar(gOpponents[pPlayer->car_index].car_file_name,
        eDriver_net_human,
        pPlayer->car,
        pPlayer->car_index,
        pPlayer->player_name,
        &gNet_cars_storage_space);
    if (switched_res) {
        SwitchToLoresMode();
    }
    InitialiseCar(pPlayer->car);
    if (pPlayer->player_status < ePlayer_status_racing) {
        pPlayer->car->disabled = 1;
    }
    SetCarStorageTexturingLevel(&gNet_cars_storage_space, GetCarTexturingLevel(), eCTL_full);
}

// IDA: void __usercall DisposeCarN(int pIndex@<EAX>)
// FUNCTION: CARM95 0x00446b6d
void DisposeCarN(int pIndex) {
    int i;
    int j;

#ifdef DETHRACE_FIX_BUGS
    if (gAction_replay_mode) {
        ToggleReplay();
    }
    ResetPiping();
#endif
    for (i = 0; i < gCurrent_race.number_of_racers; i++) {
        if (gCurrent_race.opponent_list[i].car_spec == gNet_players[pIndex].car) {
            gCurrent_race.number_of_racers--;
            for (j = i; j < gCurrent_race.number_of_racers; j++) {
                memcpy(&gCurrent_race.opponent_list[j], &gCurrent_race.opponent_list[j + 1], sizeof(gCurrent_race.opponent_list[j]));
            }
        }
    }
    if (gProgram_state.racing) {
        DisposeKevStuffCar(gNet_players[pIndex].car);
#ifdef DETHRACE_FIX_BUGS
        Oil_ForgetCar(gNet_players[pIndex].car);
        Opponents_ForgetCar(gNet_players[pIndex].car);
        Peds_ForgetCar(gNet_players[pIndex].car);
        for (i = 0; i < gSeat_count; i++) {
            if (SEAT_VALUE(tCar_spec*, i, gCar_to_view) == gNet_players[pIndex].car) { // who watches it
                SEAT_VALUE(tCar_spec*, i, gCar_to_view) = &gSeat_cars[i];
            }
        }
#endif
    }
    DisposeCar(gNet_players[pIndex].car, gNet_players[pIndex].car_index);
#ifdef DETHRACE_FIX_BUGS
    if (gThis_net_player_index != pIndex && Seat_OfCar(gNet_players[pIndex].car) < 0) {
#else
    if (gThis_net_player_index != pIndex) {
#endif
        BrMemFree(gNet_players[pIndex].car);
    }
#ifndef DETHRACE_FIX_BUGS // else before the car goes, above
    if (gAction_replay_mode) {
        ToggleReplay();
    }
    ResetPiping();
#endif
}

// IDA: void __usercall PlayerHasLeft(int pIndex@<EAX>)
// FUNCTION: CARM95 0x0044731b
void PlayerHasLeft(int pIndex) {

    if (gCurrent_net_game->options.random_car_choice && (gCurrent_net_game->options.car_choice == eNet_car_all || gCurrent_net_game->options.car_choice == eNet_car_both)) {
        if (gNet_players[pIndex].car_index >= 0) {
            gCar_details[gNet_players[pIndex].car_index].ownership = eCar_owner_none;
        }
        if (gNet_players[pIndex].next_car_index >= 0) {
            gCar_details[gNet_players[pIndex].next_car_index].ownership = eCar_owner_none;
        }
    }
}

// IDA: void __usercall NetPlayersChanged(int pNew_count@<EAX>, tNet_game_player_info *pNew_players@<EDX>)
// FUNCTION: CARM95 0x00446ca1
void NetPlayersChanged(int pNew_count, tNet_game_player_info* pNew_players) {
    int i;
    int j;
    int k;
    int switched_res;
    int new_player;
    int player_still_there;
#ifdef DETHRACE_FIX_BUGS
    int anybody_left = 0;
#endif
    tPlayer_ID old_fox_it;

#ifdef DETHRACE_FIX_BUGS
    old_fox_it = -1;
#endif

    if (gCurrent_net_game->type == eNet_game_type_tag || gCurrent_net_game->type == eNet_game_type_foxy) {
#ifdef DETHRACE_FIX_BUGS
        if (gIt_or_fox >= 0) {
#endif
            old_fox_it = gNet_players[gIt_or_fox].ID;
#ifdef DETHRACE_FIX_BUGS
        }
#endif
    }
    for (i = 0; i < pNew_count; i++) {
        new_player = 1;
        for (j = 0; j < gNumber_of_net_players; j++) {
            if (pNew_players[i].ID == gNet_players[j].ID) {
                new_player = 0;
                pNew_players[i].last_waste_message = gNet_players[j].last_waste_message;
                pNew_players[i].player_status = gNet_players[j].player_status;
                pNew_players[i].car_index = gNet_players[j].car_index;
                pNew_players[i].score = gNet_players[j].score;
                pNew_players[i].credits = gNet_players[j].credits;
                pNew_players[i].wasted = gNet_players[j].wasted;
                pNew_players[i].wasteage_attributed = gNet_players[j].wasteage_attributed;
                pNew_players[i].next_car_index = gNet_players[j].next_car_index;
                pNew_players[i].car = gNet_players[j].car;
                break;
            }
        }
        if (new_player) {
            if (pNew_players[i].ID == gLocal_net_ID) {
                switched_res = SwitchToRealResolution();
                LoadCar(gOpponents[pNew_players[i].car_index].car_file_name,
                    eDriver_local_human,
                    &gProgram_state.current_car,
                    pNew_players[i].car_index,
                    pNew_players[i].player_name,
                    &gNet_cars_storage_space);
                if (switched_res) {
                    SwitchToLoresMode();
                }
                pNew_players[i].car = &gProgram_state.current_car;
                if (pNew_players[i].player_status < ePlayer_status_racing) {
                    pNew_players[i].car->disabled = 1;
                }
                SetCarStorageTexturingLevel(&gNet_cars_storage_space, GetCarTexturingLevel(), eCTL_full);
            } else {
                LoadCarN(i, &pNew_players[i]);
            }
            gCurrent_race.opponent_list[i].index = -1;
            gCurrent_race.opponent_list[i].ranking = IRandomBetween(0, 99);
            gCurrent_race.opponent_list[i].car_spec = pNew_players[i].car;
            gCurrent_race.opponent_list[i].net_player_index = i;
            pNew_players[i].opponent_list_index = i;
            gCurrent_race.number_of_racers = pNew_count;
        }
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        player_still_there = 0;
        for (j = 0; j < pNew_count; j++) {
            if (pNew_players[j].ID == gNet_players[i].ID) {
                player_still_there = 1;
                break;
            }
        }
        if (!player_still_there) {
            for (j = 0; j < gNumber_of_net_players; j++) {
                if (gCurrent_race.opponent_list[j].net_player_index == i) {
#ifdef DETHRACE_FIX_BUGS
                    memmove(gCurrent_race.opponent_list + j, gCurrent_race.opponent_list + j + 1, (gNumber_of_net_players - j - 1) * sizeof(tOpp_spec));
#else
                    memcpy(gCurrent_race.opponent_list + j, gCurrent_race.opponent_list + j + 1, (gNumber_of_net_players - j - 1) * sizeof(tOpp_spec));
#endif
                    for (k = 0; k < pNew_count; k++) {
                        if (j < pNew_players[k].opponent_list_index) {
                            pNew_players[k].opponent_list_index--;
                        }
                    }
                    break;
                }
            }
            PlayerHasLeft(i);
            DisposeCarN(i);
#ifdef DETHRACE_FIX_BUGS
            anybody_left = 1;
#else
            if (gInitialised_grid) {
                for (i = 0; i < pNew_count; i++) {
                    gCurrent_race.opponent_list[pNew_players[i].opponent_list_index].net_player_index = i;
                }
            }
#endif
        }
    }
#ifdef DETHRACE_FIX_BUGS
    // The original does this for each one who has left, with the i of the loop, and so misses a second one
    for (i = 0; anybody_left && gInitialised_grid && i < pNew_count; i++) {
        gCurrent_race.opponent_list[pNew_players[i].opponent_list_index].net_player_index = i;
    }
#endif
    gNumber_of_net_players = pNew_count;
    memcpy(gNet_players, pNew_players, gNumber_of_net_players * sizeof(tNet_game_player_info));
    for (i = 0; i < gNumber_of_net_players; i++) {
        gNet_players[i].last_heard_from_him = PDGetTotalTime();
    }
    Session_ListChanged();
    for (i = 0; i < gNumber_of_net_players; i++) {
        Session_CarLoaded(i);
    }
    ForceRebuildActiveCarList();
    if (gCurrent_net_game->type == eNet_game_type_tag || gCurrent_net_game->type == eNet_game_type_foxy) {
        gIt_or_fox = -1;
        for (i = 0; i < gNumber_of_net_players; i++) {
            if (gNet_players[i].ID == old_fox_it) {
                gIt_or_fox = i;
                break;
            }
        }
    }
}

// IDA: tNet_game_details* __usercall NetHostGame@<EAX>(tNet_game_type pGame_type@<EAX>, tNet_game_options *pOptions@<EDX>, int pStart_rank@<EBX>, char *pHost_name@<ECX>, int pCar_index)
// FUNCTION: CARM95 0x004473b1
tNet_game_details* NetHostGame(tNet_game_type pGame_type, tNet_game_options* pOptions, int pStart_rank, char* pHost_name, int pCar_index) {
    tNet_game_details* game;
    void* host_address;
#ifdef DETHRACE_FIX_BUGS
    tNet_game_player_info me[MAX_SEATS]; // dethrace-wide: everybody at this computer
    int seat;

    memset(me, 0, sizeof(me));
#else
    tNet_game_player_info me;
#endif

    game = NetAllocatePIDGameDetails();
    if (pHost_name[0] == '\0') {
        sprintf(pHost_name, "%s", "HOST");
    }
    DisableNetService();
    if (gNet_link->host(game, pHost_name, &host_address)) {

        gCurrent_net_game = game;
        gNeed_to_send_start_race = 0;
        Text_Copy(game->host_name, sizeof(game->host_name), pHost_name);
        game->host_ID = NetExtractPlayerID(game);
        game->num_players = gSeat_count;
        memcpy(&game->options, pOptions, sizeof(tNet_game_options));
        game->status.stage = eNet_game_starting;
        game->type = pGame_type;
        game->start_race = pStart_rank;
        game->no_races_yet = 1;
        gReceiving_new_players = 0;
        gHost_died = 0;
        gNumber_of_net_players = 0;
        gThis_net_player_index = 0;
        gLocal_net_ID = game->host_ID;
#ifdef DETHRACE_FIX_BUGS
        for (seat = 0; seat < gSeat_count; seat++) {
            Seat_Switch(seat);
            FillInThisPlayer(game, &me[seat], seat == 0 ? pCar_index : Session_CarOfSeat(seat), seat == 0);
            Seat_Switch(0);
            gNet_players[seat].race_stuff_initialised = 1;
            NetSetPlayerSystemInfo(&me[seat], host_address);
        }
        NetPlayersChanged(gSeat_count, me);
#else
        FillInThisPlayer(game, &me, pCar_index, 1);
        gNet_players[0].race_stuff_initialised = 1;
        NetSetPlayerSystemInfo(&me, host_address);
        NetPlayersChanged(1, &me);
#endif
        InitialisePlayerStati();
        gNet_mode = eNet_mode_host;
        gDont_allow_joiners = 0;
        return game;
    } else {
        NetDisposeGameDetails(game);
        return NULL;
    }
}

// IDA: int __usercall NetInitClient@<EAX>(tNet_game_details *pDetails@<EAX>)
int NetInitClient(tNet_game_details* pDetails) {

    return PDNetInitClient(pDetails);
}

// IDA: int __usercall NetJoinGameLowLevel@<EAX>(tNet_game_details *pDetails@<EAX>, char *pPlayer_name@<EDX>)
// FUNCTION: CARM95 0x00447883
int NetJoinGameLowLevel(tNet_game_details* pDetails, char* pPlayer_name) {

    return gNet_link->join(pDetails, pPlayer_name);
}

DR_STATIC_ASSERT(offsetof(tNet_message_join, player_info) == 4);
// DR_STATIC_ASSERT(offsetof(tNet_game_player_info, this_players_time_stamp) == 0x10);
// DR_STATIC_ASSERT(offsetof(tNet_game_player_info, wasted) == 0x68);
// DR_STATIC_ASSERT(offsetof(tNet_game_player_info, initial_position) == 0x8c);
// DR_STATIC_ASSERT(offsetof(tNet_game_player_info, car) == 0xbc);

// IDA: int __usercall NetJoinGame@<EAX>(tNet_game_details *pDetails@<EAX>, char *pPlayer_name@<EDX>, int pCar_index@<EBX>)
// FUNCTION: CARM95 0x004476d9
int NetJoinGame(tNet_game_details* pDetails, char* pPlayer_name, int pCar_index) {
    int result;
    tNet_message* the_message;
    tU32 start_time;
#ifdef DETHRACE_FIX_BUGS
    int seat;
#endif

    result = NetJoinGameLowLevel(pDetails, pPlayer_name);
    if (result == 0) {

        DisableNetService();
        gReceiving_new_players = 0;
        gNet_mode = eNet_mode_client;
        gCurrent_net_game = pDetails;
        gLocal_net_ID = NetExtractPlayerID(pDetails);
        gNumber_of_net_players = 0;
        gLast_player_list_received = 0;
        gJoin_request_denied = 0;
        gCar_was_taken = 0;
        gHost_died = 0;
#ifdef DETHRACE_FIX_BUGS
        ReenableNetService();
        for (seat = 0; seat < gSeat_count; seat++) { // dethrace-wide: everybody at this computer
            the_message = NetBuildMessage(NETMSGID_JOIN, 0);
            the_message->contents.data.join.group_index = seat;
            the_message->contents.data.join.group_count = gSeat_count;
            Seat_Switch(seat);
            FillInThisPlayer(pDetails, &the_message->contents.data.join.player_info, seat == 0 ? pCar_index : Session_CarOfSeat(seat), 0);
            Seat_Switch(0);
            NetGuaranteedSendMessageToAddress(pDetails, the_message, pDetails, NULL);
        }
#else
        the_message = NetBuildMessage(NETMSGID_JOIN, 0);
        FillInThisPlayer(pDetails, &the_message->contents.data.join.player_info, pCar_index, 0);
        ReenableNetService();
        NetGuaranteedSendMessageToAddress(pDetails, the_message, pDetails, NULL);
#endif
        start_time = PDGetTotalTime();
        do {
            NetService(0);
        } while (!gNumber_of_net_players && PDGetTotalTime() - start_time < 30000 && !gJoin_request_denied && !gHost_died && !NetOnline_Failed());
        DisableNetService();
        InitialisePlayerStati();
        if (gNumber_of_net_players == 0) {
            ReenableNetService();
            if (gJoin_request_denied && gCar_was_taken) {
                result = -4;
            } else {
                gNet_mode = eNet_mode_none;
#if !defined(DETHRACE_FIX_BUGS)
                // Avoid double free
                NetDisposeGameDetails(gCurrent_net_game);
#endif
                gCurrent_net_game = NULL;
                if (gJoin_request_denied) {
                    result = -2;
                } else {
                    result = -1;
                }
            }
        }
    }
    return result;
}

// IDA: void __usercall NetObtainSystemUserName(char *pName@<EAX>, int pMax_length@<EDX>)
// FUNCTION: CARM95 0x004478a3
void NetObtainSystemUserName(char* pName, int pMax_length) {

    PDNetObtainSystemUserName(pName, pMax_length);
    pName[9] = '\0';
}

// IDA: tU32 __usercall NetExtractGameID@<EAX>(tNet_game_details *pDetails@<EAX>)
// FUNCTION: CARM95 0x004478c5
tU32 NetExtractGameID(tNet_game_details* pDetails) {

    return gNet_link->game_id(pDetails);
}

// IDA: tPlayer_ID __usercall NetExtractPlayerID@<EAX>(tNet_game_details *pDetails@<EAX>)
// FUNCTION: CARM95 0x004478e1
tPlayer_ID NetExtractPlayerID(tNet_game_details* pDetails) {

#ifdef DETHRACE_FIX_BUGS
    // dethrace-wide: it was the clock at the start, which two computers can share, and the same for everybody at one of them
    return Session_IDOfSeat(gSeat_active);
#else
    return PDNetExtractPlayerID(pDetails);
#endif
}

// IDA: int __usercall NetSendMessageToAddress@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>, void *pAddress@<EBX>)
// FUNCTION: CARM95 0x004478fd
int NetSendMessageToAddress(tNet_game_details* pDetails, tNet_message* pMessage, void* pAddress) {

    if (gNet_mode != eNet_mode_none || gJoin_list_mode) {
        pMessage->sender = gLocal_net_ID;
        pMessage->senders_time_stamp = PDGetTotalTime();
        DoCheckSum(pMessage);
        return gNet_link->send(pDetails, pMessage, pAddress, 0);
    } else {
        return -3;
    }
}

// IDA: int __usercall NetSendMessageToPlayer@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>, tPlayer_ID pPlayer@<EBX>)
int NetSendMessageToPlayer(tNet_game_details* pDetails, tNet_message* pMessage, tPlayer_ID pPlayer) {
    int i;

    if (gNet_mode == eNet_mode_none) {
        return -3;
    }
    pMessage->sender = gLocal_net_ID;
    pMessage->senders_time_stamp = PDGetTotalTime();
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pPlayer) {
            DoCheckSum(pMessage);
            return gNet_link->send(pDetails, pMessage, &gNet_players[i], 0);
        }
    }
    return -3;
}

// IDA: int __usercall NetSendMessageToHost@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>)
// FUNCTION: CARM95 0x00447a10
int NetSendMessageToHost(tNet_game_details* pDetails, tNet_message* pMessage) {
    if (gNet_mode != eNet_mode_none) {
        pMessage->sender = gLocal_net_ID;
        pMessage->senders_time_stamp = PDGetTotalTime();
        DoCheckSum(pMessage);
        return gNet_link->send(pDetails, pMessage, &pDetails->pd_net_info, 0);
    } else {
        return -3;
    }
}

// IDA: int __usercall NetReplyToMessage@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pIncoming_message@<EDX>, tNet_message *pReply_message@<EBX>)
int NetReplyToMessage(tNet_game_details* pDetails, tNet_message* pIncoming_message, tNet_message* pReply_message) {

    return NetSendMessageToPlayer(pDetails, pReply_message, pIncoming_message->sender);
}

// IDA: int __usercall NetSendMessageToAllPlayers@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>)
// FUNCTION: CARM95 0x00447a99
int NetSendMessageToAllPlayers(tNet_game_details* pDetails, tNet_message* pMessage) {

    pMessage->sender = gLocal_net_ID;
    pMessage->senders_time_stamp = PDGetTotalTime();
    DoCheckSum(pMessage);
    return gNet_link->send_to_all(pDetails, pMessage, 0);
}

// IDA: tU32 __usercall NetGetContentsSize@<EAX>(tNet_message_type pType@<EAX>, tS32 pSize_decider@<EDX>)
// FUNCTION: CARM95 0x00447adb
tU32 NetGetContentsSize(tNet_message_type pType, tS32 pSize_decider) {

    tU32 the_size;

    switch (pType) {
    case NETMSGID_SENDMEDETAILS:
        the_size = sizeof(tNet_message_send_me_details);
        break;
    case NETMSGID_DETAILS:
        the_size = sizeof(tNet_message_my_details);
        break;
    case NETMSGID_JOIN:
        the_size = sizeof(tNet_message_join);
        break;
    case NETMSGID_LEAVE:
        the_size = sizeof(tNet_message_leave);
        break;
    case NETMSGID_HOSTICIDE:
        the_size = sizeof(tNet_message_host_pissing_off);
        break;
    case NETMSGID_NEWPLAYERLIST:
        the_size = sizeof(tNet_message_new_player_list);
        break;
    case NETMSGID_RACEOVER:
        the_size = sizeof(tNet_message_race_over);
        break;
    case NETMSGID_STATUSREPORT:
        the_size = sizeof(tNet_message_status_report);
        break;
    case NETMSGID_STARTRACE:
        the_size = sizeof(tNet_message_start_race);
        break;
    case NETMSGID_GUARANTEEREPLY:
        the_size = sizeof(tNet_message_guarantee_reply);
        break;
    case NETMSGID_HEADUP:
        the_size = sizeof(tNet_message_headup);
        break;
    case NETMSGID_HOSTQUERY:
        the_size = sizeof(tNet_message_host_query);
        break;
    case NETMSGID_HOSTREPLY:
        the_size = sizeof(tNet_message_host_reply);
        break;
    case NETMSGID_MECHANICS:
        if (pSize_decider != 0) {
            the_size = sizeof(tNet_message_mechanics_info);
        } else {
            the_size = offsetof(tNet_message_mechanics_info, wheel_dam_offset);
        }
        break;
    case NETMSGID_NONCAR_INFO:
        the_size = sizeof(tNet_message_non_car_info);
        break;
    case NETMSGID_TIMESYNC:
        the_size = sizeof(tNet_message_time_sync);
        break;
    case NETMSGID_CONFIRM:
        the_size = sizeof(tNet_message_players_confirm);
        break;
    case NETMSGID_DISABLECAR:
        the_size = sizeof(tNet_message_disable_car);
        break;
    case NETMSGID_ENABLECAR:
        the_size = sizeof(tNet_message_enable_car);
        break;
    case NETMSGID_POWERUP:
        the_size = sizeof(tNet_message_powerup);
        break;
    case NETMSGID_RECOVER:
        the_size = sizeof(tNet_message_recover);
        break;
    case NETMSGID_SCORES:
        the_size = sizeof(tNet_message_scores);
        break;
    case NETMSGID_WASTED:
        the_size = sizeof(tNet_message_wasted);
        break;
    case NETMSGID_PEDESTRIAN:
        switch (pSize_decider) {
        case 0:
            the_size = offsetof(tNet_message_pedestrian, to_pos);
            break;
        case 1:
            the_size = offsetof(tNet_message_pedestrian, offset);
            break;
#ifdef DETHRACE_FIX_BUGS
        // Fix -Wmaybe-uninitialized warning (use bigest message size)
        default:
#endif
        case 2:
            the_size = sizeof(tNet_message_pedestrian);
            break;
        }
        break;
    case NETMSGID_GAMEPLAY:
        the_size = sizeof(tNet_message_gameplay);
        break;
    case NETMSGID_NONCARPOSITION:
        the_size = sizeof(tNet_message_non_car_position);
        break;
    case NETMSGID_COPINFO:
        the_size = sizeof(tNet_message_cop_info);
        break;
    case NETMSGID_CARDETAILSREQ:
        the_size = sizeof(tNet_message_car_details_req);
        break;
    case NETMSGID_CARDETAILS:
        the_size = sizeof(tNet_message_car_details);
        break;
    case NETMSGID_GAMESCORES:
        the_size = sizeof(tNet_message_game_scores);
        break;
    case NETMSGID_OILSPILL:
        the_size = sizeof(tNet_message_oil_spill);
        break;
    case NETMSGID_CRUSHPOINT:
        the_size = sizeof(tNet_message_crush_point);
        break;
    case NETMSGID_CHAT:
        the_size = sizeof(tNet_message_chat);
        break;
    case NETMSGID_WEATHER:
        the_size = sizeof(tNet_message_weather);
        break;
    default:
        the_size = 4;
        break;
    }
    return the_size;

    if (the_size > 255) {
        char s[256];
        sprintf(s, " type %d", pType);
        FatalError(kFatalError_NetContentsTooBig_S, s);
    }
}

// IDA: tU32 __usercall NetGetMessageSize@<EAX>(tNet_message_type pType@<EAX>, tS32 pSize_decider@<EDX>)
// FUNCTION: CARM95 0x00447dd9
tU32 NetGetMessageSize(tNet_message_type pType, tS32 pSize_decider) {

    return NetGetContentsSize(pType, pSize_decider) + sizeof(tNet_message) - sizeof(tNet_contents);
}

// IDA: tS32 __usercall NetCalcSizeDecider@<EAX>(tNet_contents *pContents@<EAX>)
tS32 NetCalcSizeDecider(tNet_contents* pContents) {
    tS32 the_decider;

    return 0;
}

// IDA: tNet_message* __usercall NetBuildMessage@<EAX>(tNet_message_type pType@<EAX>, tS32 pSize_decider@<EDX>)
// FUNCTION: CARM95 0x00447e7f
tNet_message* NetBuildMessage(tNet_message_type pType, tS32 pSize_decider) {
    tNet_message* the_message;
    tU32 the_size;

    the_message = NULL;
    the_size = NetGetMessageSize(pType, pSize_decider);
    the_message = NetAllocateMessage(the_size);
    if (the_message != NULL) {
#ifdef DETHRACE_FIX_BUGS
        memset(&the_message->contents, 0, NetGetContentsSize(pType, pSize_decider)); // not every sender fills in everything
#endif
        the_message->num_contents = 1;
        the_message->overall_size = the_size;
        the_message->contents.header.type = pType;
    }
    return the_message;
}

// IDA: tNet_contents* __usercall NetGetToHostContents@<EAX>(tNet_message_type pType@<EAX>, tS32 pSize_decider@<EDX>)
// FUNCTION: CARM95 0x00447ee4
tNet_contents* NetGetToHostContents(tNet_message_type pType, tS32 pSize_decider) {
    tU32 the_size;
    tNet_contents* contents;

    the_size = NetGetContentsSize(pType, pSize_decider);
    if (gTo_host_stack && the_size + gTo_host_stack->overall_size > MAX_MESAGE_STACK_SIZE) {
        NetSendMessageToHost(gCurrent_net_game, gTo_host_stack);
        gTo_host_stack = 0;
    }
    if (!gTo_host_stack) {
        gTo_host_stack = NetAllocateMessage(MAX_MESAGE_STACK_SIZE);
        gTo_host_stack->overall_size = offsetof(tNet_message, contents);
        gTo_host_stack->num_contents = 0;
    }
    contents = (tNet_contents*)((char*)gTo_host_stack + gTo_host_stack->overall_size);
    gTo_host_stack->overall_size += the_size;
#ifdef DETHRACE_FIX_BUGS
    memset(contents, 0, the_size);
#endif
    contents->header.type = pType;
    contents->header.contents_size = the_size;
    gTo_host_stack->num_contents++;
    return contents;
}

// IDA: tNet_contents* __usercall NetGetBroadcastContents@<EAX>(tNet_message_type pType@<EAX>, tS32 pSize_decider@<EDX>)
// FUNCTION: CARM95 0x00447fcc
tNet_contents* NetGetBroadcastContents(tNet_message_type pType, tS32 pSize_decider) {
    tU32 the_size;
    tNet_contents* contents;

    the_size = NetGetContentsSize(pType, pSize_decider);
    if (gBroadcast_stack && the_size + gBroadcast_stack->overall_size > MAX_MESAGE_STACK_SIZE) {
        NetSendMessageToAllPlayers(gCurrent_net_game, gBroadcast_stack);
        gBroadcast_stack = NULL;
    }
    if (gBroadcast_stack == NULL) {
        gBroadcast_stack = NetAllocateMessage(MAX_MESAGE_STACK_SIZE);
        gBroadcast_stack->overall_size = offsetof(tNet_message, contents);
        gBroadcast_stack->num_contents = 0;
    }
    contents = (tNet_contents*)((char*)gBroadcast_stack + gBroadcast_stack->overall_size);
    gBroadcast_stack->overall_size += the_size;
#ifdef DETHRACE_FIX_BUGS
    memset(contents, 0, the_size);
#endif
    contents->header.type = pType;
    contents->header.contents_size = the_size;
    gBroadcast_stack->num_contents++;
    return contents;
}

// IDA: void __cdecl NetSendMessageStacks()
// FUNCTION: CARM95 0x004480b4
void NetSendMessageStacks(void) {

    gLast_flush_message = PDGetTotalTime();
    if (gBroadcast_stack != NULL) {
        NetSendMessageToAllPlayers(gCurrent_net_game, gBroadcast_stack);
        gBroadcast_stack = NULL;
    }
    if (gTo_host_stack != NULL) {
        NetSendMessageToHost(gCurrent_net_game, gTo_host_stack);
        gTo_host_stack = NULL;
    }
}

// IDA: tNet_message* __usercall NetAllocateMessage@<EAX>(int pSize@<EAX>)
// FUNCTION: CARM95 0x0044811f
tNet_message* NetAllocateMessage(int pSize) {
    void* pointer;
    void* last_message;
    char* test;
    // GLOBAL: CARM95 0x50d2d0
    static int rr_min;
    // GLOBAL: CARM95 0x50d2d4
    static int rr_mid;
    // GLOBAL: CARM95 0x50d2d8
    static int rr_max;
    tNet_message* message;
    int i;

    pointer = NULL;
    last_message = NULL;
    if (pSize <= sizeof(tMin_message) - sizeof(void*)) {
        for (i = 0; i < MIN_MESSAGES_CAPACITY; i++) {
            test = gMin_messages[rr_min].buffer;
            test += gMessage_header_size;
            if (((tNet_message*)test)->contents.header.type == NETMSGID_NONE) {
                pointer = &gMin_messages[rr_min];
                break;
            }
            rr_min++;
            if (rr_min >= MIN_MESSAGES_CAPACITY) {
                rr_min = 0;
            }
        }
    }
    if (pointer == NULL && pSize <= (int)(sizeof(tMid_message) - sizeof(void*))) {
        for (i = 0; i < MID_MESSAGES_CAPACITY; i++) {
            test = gMid_messages[rr_mid].buffer;
            test += gMessage_header_size;
            if (((tNet_message*)test)->contents.header.type == NETMSGID_NONE) {
                pointer = &gMid_messages[rr_mid];
                break;
            }
            rr_mid++;
            if (rr_mid >= MID_MESSAGES_CAPACITY) {
                rr_mid = 0;
            }
        }
    }
    if (pointer == NULL && pSize <= (int)(sizeof(tMax_message) - sizeof(void*))) {
        for (i = 0; i < MAX_MESSAGES_CAPACITY; i++) {
            test = gMax_messages[rr_max].buffer;
            test += gMessage_header_size;
            if (((tNet_message*)test)->contents.header.type == NETMSGID_NONE) {
                pointer = &gMax_messages[rr_max];
                break;
            }
            rr_max++;
            if (rr_max >= MAX_MESSAGES_CAPACITY) {
                rr_max = 0;
            }
        }
    }
    if (pointer == NULL) {
        pointer = BrMemAllocate(gMessage_header_size + pSize + sizeof(void*), kMem_dynamic_message);
        if (pointer != NULL) {
            NETMSG_BLOCK_NEXT(pointer) = NULL;
            if (gMessage_to_free != NULL) {
                tNet_message* m;

                i = 0, last_message = gMessage_to_free;
                while (NETMSG_BLOCK_NEXT(last_message) != NULL) {
                    if (i++ > 10) {
                        m = (tNet_message*)((void**)last_message + 1);
                    }
                    last_message = NETMSG_BLOCK_NEXT(last_message);
                }
                NETMSG_BLOCK_NEXT(last_message) = pointer;
            } else {
                gMessage_to_free = pointer;
            }
            pointer = (char*)pointer + sizeof(void*);
        }
    }
    if (pointer != NULL) {
        message = (tNet_message*)((tU8*)pointer + gMessage_header_size);
        message->guarantee_number = 0;
        message->version = 1;
        message->magic_number = 0x763a5058;
        return message;
    }
    return NULL;
}

// IDA: void __cdecl NetFreeExcessMemory()
// FUNCTION: CARM95 0x004483eb
void NetFreeExcessMemory(void) {
    void* temp;

    while (gMessage_to_free != NULL && ((tNet_message*)((char*)gMessage_to_free + sizeof(void*) + gMessage_header_size))->contents.header.type == NETMSGID_NONE) {
        temp = NETMSG_BLOCK_NEXT(gMessage_to_free);
        BrMemFree(gMessage_to_free);
        gMessage_to_free = temp;
    }
}

// IDA: int __usercall NetDisposeMessage@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>)
// FUNCTION: CARM95 0x00448445
int NetDisposeMessage(tNet_game_details* pDetails, tNet_message* pMessage) {

    if (pMessage->guarantee_number != 0) {
        return -1;
    }
    pMessage->contents.header.type = NETMSGID_NONE;
    return 0;
}

// IDA: tNet_message* __usercall NetGetNextMessage@<EAX>(tNet_game_details *pDetails@<EAX>, void **pSender_address@<EDX>)
// FUNCTION: CARM95 0x00448475
tNet_message* NetGetNextMessage(tNet_game_details* pDetails, void** pSender_address) {

    return gNet_link->receive(pDetails, pSender_address);
}

// IDA: void __usercall ReceivedSendMeDetails(tNet_contents *pContents@<EAX>, void *pSender_address@<EDX>)
// FUNCTION: CARM95 0x0044929e
void ReceivedSendMeDetails(tNet_contents* pContents, void* pSender_address) {
    tNet_message* message;

    if (!gDont_allow_joiners) {
        message = NetBuildMessage(NETMSGID_DETAILS, 0);
        memcpy(&message->contents.data.details.details.host_name, gCurrent_net_game->host_name, sizeof(*gCurrent_net_game) - offsetof(tNet_game_details, host_name));
        NetSendMessageToAddress(gCurrent_net_game, message, pSender_address);
    }
}

// IDA: void __usercall ReceivedDetails(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x004492f6
void ReceivedDetails(tNet_contents* pContents) {

    if (gCurrent_join_poll_game != NULL) {
        gBastard_has_answered = 1;
        memcpy(gCurrent_join_poll_game->host_name, &pContents->data.details.details.host_name, sizeof(*gCurrent_join_poll_game) - offsetof(tNet_game_details, host_name));
    }
}

// IDA: void __cdecl SendOutPlayerList()
// FUNCTION: CARM95 0x004495e0
void SendOutPlayerList(void) {
    tNet_message* message;
    int i;

    gCurrent_net_game->num_players = gNumber_of_net_players;
    for (i = 0; i < gNumber_of_net_players; i++) {
        message = NetBuildMessage(NETMSGID_NEWPLAYERLIST, 1);
        message->contents.data.player_list.number_of_players = gNumber_of_net_players;
        message->contents.data.player_list.this_index = i;
        message->contents.data.player_list.batch_number = gPlayer_list_batch_number;
        memcpy(&message->contents.data.player_list.player, &gNet_players[i], sizeof(gNet_players[i]));
        NetGuaranteedSendMessageToAllPlayers(gCurrent_net_game, message, 0);
    }
    gPlayer_list_batch_number++;
    if (gInitialised_grid) {
        SetUpNetCarPositions();
        if (gStart_race_sent) {
            gNeed_to_send_start_race = 1;
            for (i = 1; i < gNumber_of_net_players; i++) {
                gNet_players[i].awaiting_confirmation = 1;
            }
        }
    }
}

#ifdef DETHRACE_FIX_BUGS

static void DenyJoin(int pNumber, void* pSender_address) {
    tNet_message* message = NetBuildMessage(NETMSGID_NEWPLAYERLIST, 0);

    message->contents.data.player_list.number_of_players = pNumber; // 0: full or begun, -1: the car is taken, -1 - n: only n places are left
    NetGuaranteedSendMessageToAddress(gCurrent_net_game, message, pSender_address, NULL);
}

// dethrace-wide: the players of one computer come in one message each, right after each other, and are taken in together or not at all
void ReceivedJoin(tNet_contents* pContents, void* pSender_address) {
    static tNet_game_player_info group[MAX_SEATS];
    static tPD_net_player_info from;
    static int count;
    tNet_game_player_info new_players[COUNT_OF(gNet_players)];
    tNet_game_player_info* p;
    int index = pContents->data.join.group_index;
    int i;
    int j;

    if (pSender_address == NULL || gNet_mode != eNet_mode_host) {
        return;
    }
    if (index == 0) {
        from = *(tPD_net_player_info*)pSender_address;
        count = 0;
    }
    if (index != count || index >= MAX_SEATS || memcmp(&from, pSender_address, sizeof(from)) != 0) {
        return;
    }
    group[count++] = pContents->data.join.player_info;
    if (count < pContents->data.join.group_count) {
        return;
    }
    if ((!gCurrent_net_game->options.open_game && gProgram_state.racing) || gNumber_of_net_players + count > COUNT_OF(gNet_players) || gDont_allow_joiners) {
        i = COUNT_OF(gNet_players) - gNumber_of_net_players;
        DenyJoin(i > 0 && count > i ? -1 - i : 0, pSender_address);
        return;
    }
    for (i = 0; i < count; i++) {
        for (j = 0; j < gNumber_of_net_players + i; j++) {
            p = j < gNumber_of_net_players ? &gNet_players[j] : &group[j - gNumber_of_net_players];
            if (p->ID == group[i].ID) {
                return; // in the game already
            }
            if (group[i].car_index >= 0 && p->car_index == group[i].car_index) {
                DenyJoin(-1, pSender_address);
                return;
            }
        }
        if ((int)group[i].ID <= 0 /* nobody, or one of the computer's cars */ || group[i].car_index >= gNumber_of_racers) {
            DenyJoin(0, pSender_address);
            return;
        }
    }
    memcpy(new_players, gNet_players, gNumber_of_net_players * sizeof(tNet_game_player_info));
    for (i = 0; i < count; i++) {
        p = &new_players[gNumber_of_net_players + i];
        if (group[i].car_index < 0) {
            group[i].car_index = PickARandomCar();
        }
        gCar_details[group[i].car_index].ownership = eCar_owner_someone;
        *p = group[i];
        // Everything else about a player is known here, whatever they say
        p->host = 0;
        p->car = NULL;
        p->player_status = ePlayer_status_loading;
        p->last_heard_from_him = PDGetTotalTime();
        p->grid_position_set = 0;
        p->reposition_time = 0;
        p->last_waste_message = 0;
        p->wasteage_attributed = 0;
        p->awaiting_confirmation = 0;
        p->wasted = 0;
        p->played = 0;
        p->won = 0;
        p->games_score = 0;
        p->race_stuff_initialised = 0;
        p->next_car_index = -1;
        InitialisePlayerScore(p);
        if (p->player_name[0] == '\0') {
            sprintf(p->player_name, "%s %d", "PLAYER", gNumber_of_net_players + i + 1);
        }
        NetSetPlayerSystemInfo(p, pSender_address);
    }
    NetPlayersChanged(gNumber_of_net_players + count, new_players);
    SendOutPlayerList();
}

#else

// IDA: void __usercall ReceivedJoin(tNet_contents *pContents@<EAX>, void *pSender_address@<EDX>)
// FUNCTION: CARM95 0x00449330
void ReceivedJoin(tNet_contents* pContents, void* pSender_address) {
    int i;
    int new_player_count;
    int slot_index;
    tNet_message* message;
    tNet_game_player_info* new_players;

    new_player_count = gNumber_of_net_players;
    new_players = BrMemAllocate((new_player_count + 1) * sizeof(tNet_game_player_info), kMem_player_list_join);
    memcpy(new_players, gNet_players, new_player_count * sizeof(tNet_game_player_info));

    if ((!gCurrent_net_game->options.open_game && gProgram_state.racing) || gCurrent_net_game->num_players >= 6 || gDont_allow_joiners) {
        message = NetBuildMessage(NETMSGID_NEWPLAYERLIST, 0);
        // Send player count = 0 when race has already begun or is full
        message->contents.data.player_list.number_of_players = 0;
        NetSendMessageToAddress(gCurrent_net_game, message, pSender_address);
    } else {
        slot_index = -1;
        for (i = 0; i < new_player_count; i++) {
            if (new_players[i].ID == pContents->data.join.player_info.ID) {
                return;
            }
        }
        if (slot_index < 0) {
            slot_index = new_player_count;
            new_player_count++;

            if (pContents->data.join.player_info.car_index < 0) {
                pContents->data.join.player_info.car_index = PickARandomCar();
            } else {
                for (i = 0; i < gNumber_of_net_players; i++) {
                    if (gNet_players[i].car_index == pContents->data.join.player_info.car_index) {
                        message = NetBuildMessage(NETMSGID_NEWPLAYERLIST, 0);
                        // Send player count = -1 when selected car is unavailable
                        message->contents.data.player_list.number_of_players = -1;
                        NetSendMessageToAddress(gCurrent_net_game, message, pSender_address);
                        return;
                    }
                }
            }
        } else {
            NetDisposePlayer(&new_players[slot_index]);
        }

        if (pContents->data.join.player_info.car_index >= 0) {
            gCar_details[pContents->data.join.player_info.car_index].ownership = eCar_owner_someone;
        }
        memcpy(&new_players[slot_index], &pContents->data.join.player_info, sizeof(tNet_game_player_info));
        new_players[slot_index].player_status = ePlayer_status_loading;
        new_players[slot_index].last_heard_from_him = PDGetTotalTime();
        new_players[slot_index].grid_position_set = 0;
        if (new_players[slot_index].player_name[0] == '\0') {
            sprintf(new_players[slot_index].player_name, "%s %d", "PLAYER", slot_index);
        }
        NetSetPlayerSystemInfo(&new_players[slot_index], pSender_address);
        NetPlayersChanged(new_player_count, new_players);
        BrMemFree(new_players);
        SendOutPlayerList();
    }
}

#endif

// IDA: void __usercall KickPlayerOut(tPlayer_ID pID@<EAX>)
// FUNCTION: CARM95 0x004496f8
void KickPlayerOut(tPlayer_ID pID) {
    int i;
    int j;
    int new_player_count;
    tNet_game_player_info* new_players;

    new_player_count = gNumber_of_net_players;
    new_players = (tNet_game_player_info*)BrMemAllocate(sizeof(tNet_game_player_info) * new_player_count, kMem_player_list_leave);
    memcpy(new_players, gNet_players, sizeof(tNet_game_player_info) * new_player_count);
    for (i = 0; i < new_player_count; i++) {
        if (new_players[i].ID == pID) {
            if (new_players[i].car_index >= 0) {
                gCar_details[new_players[i].car_index].ownership = eCar_owner_none;
            }
            if (new_players[i].next_car_index >= 0 && gCurrent_net_game->options.random_car_choice && (gCurrent_net_game->options.car_choice == eNet_car_all || gCurrent_net_game->options.car_choice == eNet_car_both)) {
                gCar_details[new_players[i].next_car_index].ownership = eCar_owner_none;
            }
#ifdef DETHRACE_FIX_BUGS
            for (j = i; j < new_player_count - 1; j++) {
#else
            for (j = i; j < new_player_count; j++) {
#endif
                memcpy(&new_players[j], &new_players[j + 1], sizeof(tNet_game_player_info));
            }
            new_player_count--;
            break;
        }
    }
    NetPlayersChanged(new_player_count, new_players);
    BrMemFree(new_players);
    SendOutPlayerList();
}

// IDA: void __usercall ReceivedLeave(tNet_contents *pContents@<EAX>, tNet_message *pMessage@<EDX>)
// FUNCTION: CARM95 0x004496de
void ReceivedLeave(tNet_contents* pContents, tNet_message* pMessage) {
#ifdef DETHRACE_FIX_BUGS
    int i;
    int player = -1;
    int others = 0;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pMessage->sender) {
            player = i;
        }
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        others += player >= 0 && i != player && NetOnline_ComputerOf(i) == NetOnline_ComputerOf(player) && !Net_IsGone(i);
    }
    // dethrace-wide: one of several players at a computer. The others there play on, and as long as they do, the place in the list stays
    if (others > 0 && NetOnline_IsConnected(NetOnline_ComputerOf(player))) {
        Net_PlayerLeaves(player);
        return;
    }
#endif

    KickPlayerOut(pMessage->sender);
}

#ifdef DETHRACE_FIX_BUGS
static const char* gFull_screen_text; // instead of one of the original texts
static int gPlaces_left; // at the host that did not let us in

// Tells the player why there is no game with others. Call it before the connection is closed
void Net_SayWhyNot(void) {
    char text[80];
    const char* s = NetOnline_WhyNot();

    if (gJoin_request_denied && gPlaces_left > 0) {
        snprintf(text, sizeof(text), "ONLY %d PLACE%s LEFT IN THAT GAME", gPlaces_left, gPlaces_left == 1 ? "" : "S");
        s = text;
    } else if (gJoin_request_denied) {
        s = "THAT GAME IS FULL OR HAS BEGUN";
    }
    LOG_INFO2("no network game: %s", s);
    gFull_screen_text = s;
    NetFullScreenMessage(kMiscString_PANIC_HOST_HAS_DISAPPEARED, 0);
    gFull_screen_text = NULL;
}
#endif

// IDA: void __usercall NetFullScreenMessage(int pStr_index@<EAX>, int pLeave_it_up_there@<EDX>)
// FUNCTION: CARM95 0x00448495
void NetFullScreenMessage(int pStr_index, int pLeave_it_up_there) {
    tU32 start_time;
    char* s;
    int gPixel_buffer_size;
    int restore_screen;
    char* gPixels_copy;
    char* gPalette_copy;

#ifdef DETHRACE_PLATFORM_LAB
    Lab_Text(gFull_screen_text != NULL ? gFull_screen_text : GetMiscString(pStr_index));
#endif
    if (!(pLeave_it_up_there || (gProgram_state.racing && !gInterface_within_race_mode))) {
        gPixel_buffer_size = gBack_screen->height * gBack_screen->row_bytes;
        gPixels_copy = BrMemAllocate(gPixel_buffer_size, 0xB0u);
        gPalette_copy = BrMemAllocate(0x400u, 0xB1u);
        memcpy(gPixels_copy, gBack_screen->pixels, gPixel_buffer_size);
        memcpy(gPalette_copy, gCurrent_palette_pixels, 0x400u);
        restore_screen = 1;
    } else {
        restore_screen = 0;
    }
    FadePaletteDown();
    LoadFont(FONT_MEDIUMHD);
    ClearEntireScreen();
    if (pStr_index > 0) {
        s = GetMiscString(pStr_index);
    } else {
        s = "FIXED THAT YOU TWISTED BASTARDS";
    }
#ifdef DETHRACE_FIX_BUGS
    if (gFull_screen_text != NULL) {
        s = (char*)gFull_screen_text;
    }
#endif
    OoerrIveGotTextInMeBoxMissus(
        FONT_MEDIUMHD,
        s,
        gBack_screen,
        0,
        gGraf_specs[gGraf_spec_index].total_height / 2 - gFonts[kFont_MEDIUMHD].height,
        gGraf_specs[gGraf_spec_index].total_width,
        gGraf_specs[gGraf_spec_index].total_height,
        1);
    PDScreenBufferSwap(0);
    EnsureRenderPalette();
    EnsurePaletteUp();
    if (pLeave_it_up_there) {
    } else {
        start_time = PDGetTotalTime();
        while (PDGetTotalTime() - start_time < 3000) {
            ;
        }
        FadePaletteDown();
        if (restore_screen) {
            memcpy(gBack_screen->pixels, gPixels_copy, gPixel_buffer_size);
            memcpy(gCurrent_palette_pixels, gPalette_copy, 0x400u);
#ifdef DETHRACE_3DFX_PATCH
            g16bit_palette_valid = 0;
#endif
            BrMemFree(gPixels_copy);
            BrMemFree(gPalette_copy);
            PDScreenBufferSwap(0);
            FadePaletteUp();
        } else {
            ClearEntireScreen();
        }
    }
}

// IDA: void __usercall HostHasBittenTheDust(int pMessage_index@<EAX>)
// FUNCTION: CARM95 0x0044989e
void HostHasBittenTheDust(int pMessage_index) {

    if (!gHost_died) {
        gHost_died = 1;
#ifdef DETHRACE_FIX_BUGS
        gFull_screen_text = NetOnline_HostGoneText();
        NetFullScreenMessage(pMessage_index, 0);
        gFull_screen_text = NULL;
#else
        NetFullScreenMessage(pMessage_index, 0);
#endif
        gProgram_state.prog_status = eProg_idling;
    }
}

// IDA: void __usercall ReceivedHosticide(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00449889
void ReceivedHosticide(tNet_contents* pContents) {

    HostHasBittenTheDust(kMiscString_GAME_TERMINATED_BY_HOST);
}

// IDA: void __cdecl ConfirmReceipt()
void ConfirmReceipt(void) {
    tNet_message* the_message;
    NOT_IMPLEMENTED();
}

// IDA: void __usercall ReceivedNewPlayerList(tNet_contents *pContents@<EAX>, tNet_message *pM@<EDX>)
// FUNCTION: CARM95 0x004498d8
void ReceivedNewPlayerList(tNet_contents* pContents, tNet_message* pM) {
    int i;

    if (pContents->data.player_list.number_of_players <= 0) {
        gJoin_request_denied = 1;
#ifdef DETHRACE_FIX_BUGS
        gPlaces_left = pContents->data.player_list.number_of_players < -1 ? -1 - pContents->data.player_list.number_of_players : 0;
        if (pContents->data.player_list.number_of_players == -1) {
#else
        if (pContents->data.player_list.number_of_players < 0) {
#endif
            gCar_was_taken = 1;
        }
        return;
    }
    if (pContents->data.player_list.batch_number < gReceiving_batch_number) {
        return;
    }

    if (!gReceiving_new_players) {
        gLast_player_list_received = pM->senders_time_stamp;
        for (i = 0; i < COUNT_OF(gNew_net_players); i++) {
            gNew_net_players[i].car_index = -1;
        }
        gReceiving_new_players = 1;
        gReceiving_batch_number = pContents->data.player_list.batch_number;
    }

    if (pContents->data.player_list.batch_number > gReceiving_batch_number) {
        gReceiving_new_players = 0;
        ReceivedNewPlayerList(pContents, pM);
    } else {
        memcpy(&gNew_net_players[pContents->data.player_list.this_index], &pContents->data.player_list.player, sizeof(tNet_game_player_info));
        for (i = 0; i < pContents->data.player_list.number_of_players; i++) {
            if (gNew_net_players[i].car_index < 0) {
                return;
            }
        }
        gReceiving_new_players = 0;
        NetPlayersChanged(pContents->data.player_list.number_of_players, gNew_net_players);
        gThis_net_player_index = -1;
        for (i = 0; i < gNumber_of_net_players; i++) {
            if (gNet_players[i].ID == gLocal_net_ID) {
                gThis_net_player_index = i;
                break;
            }
        }
        if (gThis_net_player_index < 0) {
#ifdef DETHRACE_FIX_BUGS
            gThis_net_player_index = 0;
            HostHasBittenTheDust(kMiscString_PANIC_HOST_HAS_DISAPPEARED); // a host that makes no sense is no reason to end the program
            return;
#endif
            FatalError(kFatalError_NotInReceivedPlayerList);
        }
        gNet_players[0].last_heard_from_him = PDGetTotalTime();
        gCurrent_race.number_of_racers = gNumber_of_net_players;
        if (gSynch_race_start) {
            for (i = 0; i < gNumber_of_net_players; i++) {
                gCurrent_race.opponent_list[gNet_players[i].opponent_list_index].net_player_index = i;
            }
        }
    }
}

// IDA: void __usercall ReceivedRaceOver(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00449afb
void ReceivedRaceOver(tNet_contents* pContents) {

    gRace_finished = 0;
    if (gProgram_state.racing) {
        if (gNet_mode == eNet_mode_client || Session_Delivering() || pContents->data.race_over.reason >= eRace_over_network_victory) {
            RaceCompleted(pContents->data.race_over.reason);
        }
    }
}

// IDA: void __usercall ReceivedStatusReport(tNet_contents *pContents@<EAX>, tNet_message *pMessage@<EDX>)
// FUNCTION: CARM95 0x00449b46
void ReceivedStatusReport(tNet_contents* pContents, tNet_message* pMessage) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pMessage->sender) {
#ifdef DETHRACE_FIX_BUGS
            if (gNet_mode == eNet_mode_host && Net_IsGone(i)) {
                return;
            }
#endif
#ifdef DETHRACE_FIX_BUGS
            if (gNet_players[i].car == NULL) {
                gNet_players[i].player_status = pContents->data.report.status;
                return;
            }
#endif
            gNet_players[i].player_status = pContents->data.report.status;
            gNet_players[i].last_heard_from_him = PDGetTotalTime();
            if (gNet_players[i].player_status >= ePlayer_status_racing && gNet_players[i].player_status != ePlayer_status_recovering) {
                if (gNet_players[i].car->disabled) {
                    SendCurrentPowerups();
                }
                EnableCar(gNet_players[i].car);
            } else if (gNet_players[i].player_status < ePlayer_status_racing) {
                DisableCar(gNet_players[i].car);
            }
            return;
        }
    }
}

// IDA: void __usercall ReceivedStartRace(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00449c42
void ReceivedStartRace(tNet_contents* pContents) {
    int i;
    int index;

#ifdef DETHRACE_FIX_BUGS
    // The list of players this belongs to came before it. Whoever left since then is not in the next one
    if (gNet_mode == eNet_mode_host) {
        return;
    }
    for (i = 0; i < (pContents->data.start_race.car_count < 0 ? 1 : pContents->data.start_race.car_count); i++) {
        index = pContents->data.start_race.car_list[i].index;
        if (index < 0 || index >= gNumber_of_net_players || gNet_players[index].car == NULL || gNet_players[index].car->car_master_actor == NULL) {
            return; // between two cars
        }
    }
#endif
    if (pContents->data.start_race.car_count == -1) {
        if (gProgram_state.racing) {
            index = pContents->data.start_race.car_list[0].index;
            BrMatrix34Copy(&gNet_players[index].car->car_master_actor->t.t.mat, &pContents->data.start_race.car_list[0].mat);
            ReinitialiseCar(gNet_players[index].car);
            if (gThis_net_player_index == index) {
                if (!gInterface_within_race_mode) {
                    FadePaletteDown();
                }
                CancelPendingCunningStunt();
                gProgram_state.credits_earned = gInitial_net_credits[gCurrent_net_game->options.starting_money_index];
                gProgram_state.credits_lost = 0;
                CAM_WHY("network game restart");
                InitialiseExternalCamera();
            }
            gNet_players[index].last_waste_message = 0;
            gNet_players[index].wasteage_attributed = 0;
        }
    } else {
        if (!gSynch_race_start) {
            for (i = 0; i < pContents->data.start_race.car_count; i++) {
                gCurrent_race.number_of_racers = i + 1;
                gCurrent_race.opponent_list[i].index = -1;
                gCurrent_race.opponent_list[i].ranking = -1;
                gCurrent_race.opponent_list[i].car_spec = gNet_players[pContents->data.start_race.car_list[i].index].car;
                gCurrent_race.opponent_list[i].net_player_index = pContents->data.start_race.car_list[i].index;
                gNet_players[gCurrent_race.opponent_list[i].net_player_index].last_waste_message = 0;
                gNet_players[gCurrent_race.opponent_list[i].net_player_index].wasteage_attributed = 0;
                if (!gProgram_state.racing || gCurrent_race.opponent_list[i].car_spec->driver != eDriver_local_human) {
                    BrMatrix34Copy(&gCurrent_race.opponent_list[i].car_spec->car_master_actor->t.t.mat, &pContents->data.start_race.car_list[i].mat);
                    InitialiseCar(gCurrent_race.opponent_list[i].car_spec);
                }
                gNet_players[pContents->data.start_race.car_list[i].index].next_car_index = pContents->data.start_race.car_list[i].next_car_index;
            }
            gPending_race = pContents->data.start_race.next_race;
            gCurrent_race.number_of_racers = pContents->data.start_race.car_count;
            NetOpponents_Told(&pContents->data.start_race);
            gSynch_race_start = 1;
            if (!pContents->data.start_race.racing || gProgram_state.racing) {
                gWait_for_it = 0;
            }
        } else {
            for (i = 0; i < pContents->data.start_race.car_count; i++) {
                gNet_players[pContents->data.start_race.car_list[i].index].next_car_index = pContents->data.start_race.car_list[i].next_car_index;
            }
        }
    }
}

// IDA: void __usercall ReceivedGuaranteeReply(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00448695
void ReceivedGuaranteeReply(tNet_contents* pContents) {
    int i;

    for (i = 0; i < gNext_guarantee; i++) {
        if (gGuarantee_list[i].guarantee_number == pContents->data.reply.guarantee_number) {
            gGuarantee_list[i].recieved = 1;
        }
    }
}

// IDA: void __usercall ReceivedHeadup(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x004486fb
void ReceivedHeadup(tNet_contents* pContents) {

    if (gProgram_state.racing) {
        NewTextHeadupSlot(eHeadupSlot_misc, 0, 3000, -kFont_MEDIUMHD, pContents->data.headup.text);
    }
}

// IDA: void __usercall ReceivedHostQuery(tNet_contents *pContents@<EAX>, tNet_message *pMessage@<EDX>)
// FUNCTION: CARM95 0x0044872d
void ReceivedHostQuery(tNet_contents* pContents, tNet_message* pMessage) {
    tNet_message* message;

    message = NetBuildMessage(NETMSGID_HOSTREPLY, 0);
    message->contents.data.heres_where_we_at.race_has_started = gProgram_state.racing;
    message->contents.data.heres_where_we_at.race_index = gProgram_state.current_race_index;
    message->contents.data.heres_where_we_at.pending_race = gPending_race;
    NetGuaranteedSendMessageToPlayer(gCurrent_net_game, message, pMessage->sender, NULL);
    if (gProgram_state.racing) {
        SignalToStartRace();
        UpdateEnvironments();
    }
}

// IDA: void __usercall ReceivedHostReply(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x0044879d
void ReceivedHostReply(tNet_contents* pContents) {
    tNet_message* message;

#ifdef DETHRACE_FIX_BUGS
    if (gProgram_state.racing) {
        // dethrace-wide: this computer was away in the middle of a race (netonline.c, BringUpToDate)
        if (!pContents->data.heres_where_we_at.race_has_started || pContents->data.heres_where_we_at.race_index != gProgram_state.current_race_index) {
            if (pContents->data.heres_where_we_at.race_index != gProgram_state.current_race_index) {
                gPending_race = pContents->data.heres_where_we_at.race_index;
            }
            RaceCompleted(eRace_over_network_loss); // it ended in the meantime
        }
        return;
    }
    if (gNet_mode != eNet_mode_client) {
        return;
    }
#endif
    if (pContents->data.heres_where_we_at.race_index != gProgram_state.current_race_index) {
#ifndef DETHRACE_FIX_BUGS
        NetLeaveGame(gCurrent_net_game); // dethrace-wide: this is in the middle of whatever screen is shown; DoGame does it when that has ended
#endif
        NetFullScreenMessage(kMiscString_RACE_CHANGED_DURING_LOADING, 0);
        gProgram_state.prog_status = eProg_idling;
        return;
    }
    if (pContents->data.heres_where_we_at.race_has_started) {
        if (!gCurrent_net_game->options.open_game) {
            NetFullScreenMessage(kMiscString_SORRY_YOU_RE_TOO_LATE, 0);
            gProgram_state.prog_status = eProg_idling;
        } else {
            gPending_race = pContents->data.heres_where_we_at.pending_race;
        }
    }
}

// IDA: void __usercall SendGuaranteeReply(tNet_message *pMessage@<EAX>, void *pSender_address@<EDX>)
// FUNCTION: CARM95 0x0044882b
void SendGuaranteeReply(tNet_message* pMessage, void* pSender_address) {
    tNet_message* message;

    message = NetBuildMessage(NETMSGID_GUARANTEEREPLY, 0);
    message->contents.data.reply.guarantee_number = pMessage->guarantee_number;
    pMessage->guarantee_number = 0;
    NetSendMessageToAddress(gCurrent_net_game, message, pSender_address);
}

// IDA: int __usercall PlayerIsInList@<EAX>(tPlayer_ID pID@<EAX>)
// FUNCTION: CARM95 0x00449f18
int PlayerIsInList(tPlayer_ID pID) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pID) {
            gNet_players[i].last_heard_from_him = PDGetTotalTime();
            return 1;
        }
    }
    return 0;
}

// IDA: void __usercall ReceivedTimeSync(tNet_contents *pContents@<EAX>, tNet_message *pMessage@<EDX>, tU32 pReceive_time@<EBX>)
// FUNCTION: CARM95 0x00448874
void ReceivedTimeSync(tNet_contents* pContents, tNet_message* pMessage, tU32 pReceive_time) {
#ifdef DETHRACE_FIX_BUGS
    // dethrace-wide: the original only ever put the clock forward, to the packet that was fastest. netonline.c has added the time the packet took;
    // the rest is noise in both directions. A big difference (the race has just begun) is taken over, a small one is worked off millisecond by millisecond.
    static float average;
    float ahead = (tS32)(pMessage->senders_time_stamp - pContents->data.time_sync.race_start_time - pReceive_time);

    if (gNet_mode != eNet_mode_client) {
        return;
    }
    WeatherIs(pContents->data.time_sync.weather);
    if (ahead > 200.0f || ahead < -200.0f) {
        gRace_start -= (int)ahead;
        average = 0.0f;
        return;
    }
    average += (ahead - average) * 0.05f;
    if (average > 3.0f || average < -3.0f) {
        gRace_start -= average > 0.0f ? 1 : -1;
        average -= average > 0.0f ? 1.0f : -1.0f;
    }
    return;
#endif

    if (pMessage->senders_time_stamp - pContents->data.time_sync.race_start_time > pReceive_time + 10) {
        gRace_start -= pMessage->senders_time_stamp - pContents->data.time_sync.race_start_time - pReceive_time;
    }
}

// IDA: void __usercall ReceivedConfirm(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x004488b4
void ReceivedConfirm(tNet_contents* pContents) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pContents->data.confirm.player) {
            gNet_players[i].awaiting_confirmation = 0;
            return;
        }
    }
}

// IDA: void __usercall ReceivedDisableCar(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00448914
void ReceivedDisableCar(tNet_contents* pContents) {
#ifdef DETHRACE_FIX_BUGS
    int i;

    // dethrace-wide: the original never sent it. The host has thrown out one of the players here (Net_ThrowOut)
    for (i = 0; gNet_mode == eNet_mode_client && i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pContents->data.disable_car.player) {
            Net_PlayerLeaves(i);
            return;
        }
    }
#endif
}

// IDA: void __usercall ReceivedEnableCar(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x0044891f
void ReceivedEnableCar(tNet_contents* pContents) {
}

// IDA: void __usercall ReceivedScores(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x0044892a
void ReceivedScores(tNet_contents* pContents) {
    int i;

    UseGeneralScore(pContents->data.scores.general_score);
    for (i = 0; i < gNumber_of_net_players; i++) {
        gNet_players[i].score = pContents->data.scores.scores[i];
    }
}

static int gWasted_news; // dethrace-wide: the others at this computer read the message after the first one has counted it

// IDA: void __usercall ReceivedWasted(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00448981
void ReceivedWasted(tNet_contents* pContents) {
    tNet_game_player_info* victim;
    tNet_game_player_info* culprit;
    char s[256];
    tCar_spec* car;
    // GLOBAL: CARM95 0x50d2dc
    SEAT_VAR static tS32 last_got_wasted_time;
    // GLOBAL: CARM95 0x50d2e0
    SEAT_VAR static tS32 last_wasted_em_time;
    // GLOBAL: CARM95 0x50d2e4
    SEAT_VAR static tS32 last_wasty_message_time;
    // GLOBAL: CARM95 0x50d2e8
    SEAT_VAR static tNet_game_player_info* last_culprit;
    // GLOBAL: CARM95 0x50d2ec
    SEAT_VAR static tNet_game_player_info* last_victim;
#ifdef DETHRACE_FIX_BUGS
    int again = Session_Delivering();

    if (!again) {
        gWasted_news = 0;
    }
#endif

    victim = NetPlayerFromID(pContents->data.wasted.victim);
    if (victim == NULL) {
        return;
    }
    car = victim->car;
    car->knackered = 1;
#ifdef DETHRACE_FIX_BUGS
    if (gProgram_state.racing && gRace_over_reason >= eRace_over_network_victory) {
        return; // it is decided already: who won stays the winner, and nothing counts any more
    }
#endif
    if (pContents->data.wasted.victim == gLocal_net_ID) {
        if (gCurrent_net_game->type != eNet_game_type_fight_to_death) {
            last_got_wasted_time = PDGetTotalTime();
            if (last_got_wasted_time - last_wasted_em_time <= 1000) {
                DoFancyHeadup(kFancyHeadupYouAreBothWasted);
            } else {
                DoFancyHeadup(kFancyHeadupYouAreWasted);
            }
        } else {
            DoFancyHeadup(kFancyHeadupYouLost);
            gRace_finished = 1;
        }
    }
    if (pContents->data.wasted.culprit == -1) {
        if (victim->last_waste_message == 0) {
            victim->last_waste_message = GetTotalTime();
        }
#ifdef DETHRACE_FIX_BUGS
    } else if (again ? gWasted_news : !victim->wasteage_attributed) {
        gWasted_news = 1;
#else
    } else if (!victim->wasteage_attributed) {
#endif
        if (pContents->data.wasted.culprit == -2) {
            culprit = NULL;
        } else {
            culprit = NetPlayerFromID(pContents->data.wasted.culprit);
        }
        if (culprit != NULL && !Session_Delivering() && gNet_mode == eNet_mode_host && gCurrent_net_game->type == eNet_game_type_car_crusher) {
            culprit->score++;
            if (culprit->score >= gCurrent_net_game->options.race_end_target) {
                DeclareWinner(culprit - gNet_players);
            }
        }
        victim->last_waste_message = GetTotalTime();
        victim->wasteage_attributed = 1;
        if (victim == last_culprit && culprit == last_victim && victim != NULL && culprit != NULL && PDGetTotalTime() - last_wasty_message_time < 1000) {
            sprintf(s, "%s %s %s %s", victim->player_name, GetMiscString(kMiscString_AND), culprit->player_name, GetMiscString(kMiscString_WASTED_EACH_OTHER));
        } else {
            sprintf(s, "%s %s %s", victim->player_name, GetMiscString(kMiscString_WastedBy), culprit ? culprit->player_name : NetOpponents_Name(pContents->data.wasted.culprit));
        }
        NewTextHeadupSlot2(eHeadupSlot_misc, 0, 3000, -kFont_MEDIUMHD, s, 0);
        last_wasty_message_time = PDGetTotalTime();
        last_culprit = culprit;
        last_victim = victim;
        if (pContents->data.wasted.culprit == gLocal_net_ID) {
            PratcamEvent(kPratcam_opponent_wasted);
            last_wasted_em_time = PDGetTotalTime();
            if (last_wasted_em_time - last_got_wasted_time <= 1000) {
                DoFancyHeadup(kFancyHeadupYouAreBothWasted);
            } else {
                DoFancyHeadup(kFancyHeadupYouWastedEm);
            }
        }
    }
}

// IDA: void __usercall ReceivedCarDetailsReq(tNet_contents *pContents@<EAX>, void *pSender_address@<EDX>)
// FUNCTION: CARM95 0x00448ca9
void ReceivedCarDetailsReq(tNet_contents* pContents, void* pSender_address) {
    tNet_message* message;
    int i;

    message = NetBuildMessage(NETMSGID_CARDETAILS, 0);
    message->contents.data.car_details.count = gNumber_of_net_players;
    for (i = 0; i < gNumber_of_net_players; i++) {
        message->contents.data.car_details.details[i].car_index = gNet_players[i].car_index;
        // truncates from 32 to 16 characters
        memcpy(message->contents.data.car_details.details[i].owner, gNet_players[i].player_name, sizeof(message->contents.data.car_details.details[i].owner));
        message->contents.data.car_details.details[i].owner[sizeof(message->contents.data.car_details.details[i].owner) - 1] = '\0';
    }
    NetGuaranteedSendMessageToAddress(gCurrent_net_game, message, pSender_address, NULL);
}

// IDA: void __usercall ReceivedCarDetails(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00448d70
void ReceivedCarDetails(tNet_contents* pContents) {
    int i;
    int j;

#ifdef DETHRACE_FIX_BUGS
    if (gCar_details == NULL || gNet_options == NULL) {
        return; // nobody is choosing a car
    }
#endif
    SetNetAvailability(gNet_options);
    for (i = 0; i < gNumber_of_racers; i++) {
        for (j = 0; j < pContents->data.car_details.count; j++) {
            if (i == pContents->data.car_details.details[j].car_index) {
                gCar_details[i].ownership = eCar_owner_someone;
                Text_Copy(gCar_details[i].name, sizeof(gCar_details[i].name), pContents->data.car_details.details[j].owner);
            }
        }
    }
    gReceived_car_details = 1;
}

// IDA: void __usercall ReceivedGameScores(tNet_contents *pContents@<EAX>)
// FUNCTION: CARM95 0x00448e41
void ReceivedGameScores(tNet_contents* pContents) {
    int i;

    gReceived_game_scores = 1;
    for (i = 0; i < gNumber_of_net_players; i++) {
        gNet_players[i].played = pContents->data.game_scores.scores[i].played;
        gNet_players[i].won = pContents->data.game_scores.scores[i].won;
        gNet_players[i].games_score = pContents->data.game_scores.scores[i].score;
    }
}

// IDA: void __usercall ReceivedMessage(tNet_message *pMessage@<EAX>, void *pSender_address@<EDX>, tU32 pReceive_time@<EBX>)
// FUNCTION: CARM95 0x00448eca
void ReceivedMessage(tNet_message* pMessage, void* pSender_address, tU32 pReceive_time) {
    tNet_contents* contents;
    int i;

    contents = &pMessage->contents;
    if (pMessage->guarantee_number != 0) {
        SendGuaranteeReply(pMessage, pSender_address);
    }
    if (!gProgram_state.racing && gRace_only_flags[contents->header.type]) {
        return;
    }
    if (gOnly_receive_guarantee_replies && contents->header.type != NETMSGID_GUARANTEEREPLY) {
        return;
    }

    for (i = 0; i < pMessage->num_contents; i++) {
        if (contents->header.type < NETMSGID_LEAVE || PlayerIsInList(pMessage->sender)) {
            switch (contents->header.type) {
            case NETMSGID_SENDMEDETAILS: // 0x00,
                ReceivedSendMeDetails(contents, pSender_address);
                break;
            case NETMSGID_DETAILS: // 0x01,
                ReceivedDetails(contents);
                break;
            case NETMSGID_JOIN: // 0x02,
                ReceivedJoin(contents, pSender_address);
                break;
            case NETMSGID_LEAVE: // 0x07,
                ReceivedLeave(contents, pMessage);
                break;
            case NETMSGID_HOSTICIDE: // 0x08,
                ReceivedHosticide(contents);
                break;
            case NETMSGID_NEWPLAYERLIST: // 0x03,
                ReceivedNewPlayerList(contents, pMessage);
                break;
            case NETMSGID_RACEOVER: // 0x09,
                ReceivedRaceOver(contents);
                break;
            case NETMSGID_STATUSREPORT: // 0x0a,
                ReceivedStatusReport(contents, pMessage);
                break;
            case NETMSGID_STARTRACE: // 0x0b,
                ReceivedStartRace(contents);
                break;
            case NETMSGID_GUARANTEEREPLY: // 0x04,
                ReceivedGuaranteeReply(contents);
                break;
            case NETMSGID_HEADUP: // 0x0c,
                ReceivedHeadup(contents);
                break;
            case NETMSGID_HOSTQUERY: // 0x0d,
                ReceivedHostQuery(contents, pMessage);
                break;
            case NETMSGID_HOSTREPLY: // 0x0e,
                ReceivedHostReply(contents);
                break;
            case NETMSGID_MECHANICS: // 0x0f,
                ReceivedMechanics(contents);
                break;
            case NETMSGID_NONCAR_INFO: // 0x10,
                ReceivedNonCar(contents);
                break;
            case NETMSGID_TIMESYNC: // 0x11,
                ReceivedTimeSync(contents, pMessage, pReceive_time);
                break;
            case NETMSGID_CONFIRM: // 0x12,
                ReceivedConfirm(contents);
                break;
            case NETMSGID_DISABLECAR: // 0x13,
                ReceivedDisableCar(contents);
                break;
            case NETMSGID_ENABLECAR: // 0x14,
                ReceivedEnableCar(contents);
                break;
            case NETMSGID_POWERUP: // 0x15,
                ReceivedPowerup(contents);
                break;
            case NETMSGID_RECOVER: // 0x16,
                ReceivedRecover(contents);
                break;
            case NETMSGID_SCORES: // 0x17,
                ReceivedScores(contents);
                break;
            case NETMSGID_WASTED: // 0x18,
                ReceivedWasted(contents);
                break;
            case NETMSGID_PEDESTRIAN: // 0x19,
                ReceivedPedestrian(contents, pMessage, pReceive_time);
                break;
            case NETMSGID_GAMEPLAY: // 0x1a,
                ReceivedGameplay(contents, pMessage, pReceive_time);
                break;
            case NETMSGID_NONCARPOSITION: // 0x1b,
                ReceivedNonCarPosition(contents);
                break;
            case NETMSGID_COPINFO: // 0x1c,
                ReceivedCopInfo(contents);
                break;
            case NETMSGID_CARDETAILSREQ: // 0x05,
                ReceivedCarDetailsReq(contents, pSender_address);
                break;
            case NETMSGID_CARDETAILS: // 0x06,
                ReceivedCarDetails(contents);
                break;
            case NETMSGID_GAMESCORES: // 0x1d,
                ReceivedGameScores(contents);
                break;
            case NETMSGID_OILSPILL: // 0x1e,
                ReceivedOilSpill(contents);
                break;
            case NETMSGID_CRUSHPOINT: // 0x1f,
                RecievedCrushPoint(contents);
                break;
            case NETMSGID_CHAT:
                Chat_Received(&contents->data.chat);
                break;
            case NETMSGID_WEATHER:
                if (gNet_mode == eNet_mode_host) {
                    WeatherSet(contents->data.weather.weather);
                }
                break;
            }
        }
        contents = (tNet_contents*)((tU8*)contents + contents->header.contents_size);
    }
}

// IDA: void __cdecl NetReceiveAndProcessMessages()
// FUNCTION: CARM95 0x00449f82
void NetReceiveAndProcessMessages(void) {
    tNet_message* message;
    void* sender_address;
    tU32 receive_time;
    int old_net_service;

    if (gNet_mode != eNet_mode_none || gJoin_list_mode) {
        old_net_service = gIn_net_service;
        gIn_net_service = 1;
        do {
            message = NetGetNextMessage(gCurrent_net_game, &sender_address);
            if (message != NULL) {
                receive_time = GetRaceTime();
                if (message->magic_number == 0x763a5058) {
                    CheckCheckSum(message);
#ifdef DETHRACE_FIX_BUGS
                    Session_Arrived(message, sender_address, receive_time);
#else
                    ReceivedMessage(message, sender_address, receive_time);
#endif
                } else {
                    message->guarantee_number = 0;
                }
                NetDisposeMessage(gCurrent_net_game, message);
            }
        } while (message != NULL);
        gIn_net_service = old_net_service;
    }
}

// IDA: void __cdecl BroadcastStatus()
// FUNCTION: CARM95 0x0044a046
void BroadcastStatus(void) {
    tNet_message* message;
#ifdef DETHRACE_FIX_BUGS
    int from = gSeat_active;
    int seat;

    if (!Session_HasRemotePlayers()) {
        return;
    }
    for (seat = 0; seat < gSeat_count; seat++) { // each player at this computer for themselves
        Seat_Switch(seat);
        if (gThis_net_player_index >= 0) {
            message = NetBuildMessage(NETMSGID_STATUSREPORT, 0);
            // the car of somebody who has left is not in the race: at the others "loading" does that
            message->contents.data.report.status = Seat_IsGone(seat) ? ePlayer_status_loading : gNet_players[gThis_net_player_index].player_status;
            NetSendMessageToAllPlayers(gCurrent_net_game, message);
        }
    }
    Seat_Switch(from);
    return;
#endif

    message = NetBuildMessage(NETMSGID_STATUSREPORT, 0);
    message->contents.data.report.status = gNet_players[gThis_net_player_index].player_status;
    NetSendMessageToAllPlayers(gCurrent_net_game, message);
}

// IDA: void __cdecl CheckForDisappearees()
// FUNCTION: CARM95 0x0044a2a3
void CheckForDisappearees(void) {
    int i;
    int j;
    tU32 the_time;
    char s[256];
    char* s2;

#ifdef DETHRACE_FIX_BUGS
    if (gNet_link->guarantees) {
        return; // the connection notices it itself, also when nothing had to be said (netonline.c, ComputerGone)
    }
#endif
    the_time = PDGetTotalTime();
    if (gNet_mode == eNet_mode_host) {
        for (i = 0; i < gNumber_of_net_players; i++) {
            if (!gNet_players[i].host && Session_SeatOfPlayer(i) < 0 && gNet_players[i].last_heard_from_him != 0 && the_time - gNet_players[i].last_heard_from_him >= 20000) {
                strcpy(s, gNet_players[i].player_name);
                s2 = GetMiscString(kMiscString_IS_NO_LONGER_RESPONDING);
                strcat(s, " ");
                strcat(s, s2);
                NetSendHeadupToAllPlayers(s);
                KickPlayerOut(gNet_players[i].ID);
                if (gProgram_state.racing) {
                    NewTextHeadupSlot(eHeadupSlot_misc, 0, 3000, -kFont_MEDIUMHD, s);
                }
            }
        }
    } else if (!gHost_died && gNumber_of_net_players != 0 && gNet_players[0].last_heard_from_him != 0 && the_time - gNet_players[0].last_heard_from_him >= 20000) {
        HostHasBittenTheDust(kMiscString_PANIC_HOST_HAS_DISAPPEARED);
    }
}

// IDA: void __cdecl CheckForPendingStartRace()
// FUNCTION: CARM95 0x0044a478
void CheckForPendingStartRace(void) {
    int i;

    if (gNet_mode == eNet_mode_host && gNeed_to_send_start_race) {
        for (i = 1; i < gNumber_of_net_players; i++) {
            if (gNet_players[i].awaiting_confirmation && Session_SeatOfPlayer(i) < 0) {
                return;
            }
        }
        SignalToStartRace();
    }
}

// IDA: void __usercall NetService(int pIn_race@<EAX>)
// FUNCTION: CARM95 0x0044a08a
void NetService(int pIn_race) {
    tU32 time;
    // GLOBAL: CARM95 0x50d2f0
    static tU32 last_status_broadcast;

    if (gIn_net_service || gNet_service_disable) {
        return;
    }
    time = PDGetTotalTime();
    gIn_net_service = 1;
    if (gJoin_list_mode) {
        NetFreeExcessMemory();
        DoNextJoinPoll();
        NetReceiveAndProcessMessages();
    } else {
        if (gNet_mode != eNet_mode_none) {
            NetFreeExcessMemory();
            if (!pIn_race) {
                NetReceiveAndProcessMessages();
            }
            if (time - last_status_broadcast > 1000) {
                last_status_broadcast = PDGetTotalTime();
                BroadcastStatus();
            }
            CheckForDisappearees();
#ifdef DETHRACE_FIX_BUGS
            NetOnline_Service();
#endif
            CheckForPendingStartRace();
        }
    }
    if (gJoin_list_mode || gNet_mode != eNet_mode_none) {
        ResendGuaranteedMessages();
        if (time > gLast_flush_message + 200) {
            NetSendMessageStacks();
        }
    }
    gIn_net_service = 0;
}

// IDA: void __usercall NetFinishRace(tNet_game_details *pDetails@<EAX>, tRace_over_reason pReason@<EDX>)
// FUNCTION: CARM95 0x0044a4e1
void NetFinishRace(tNet_game_details* pDetails, tRace_over_reason pReason) {
    tNet_message* the_message;

    gNeed_to_send_start_race = 0;
    the_message = NetBuildMessage(NETMSGID_RACEOVER, 0);
    the_message->contents.data.race_over.reason = pReason;
    NetGuaranteedSendMessageToAllPlayers(gCurrent_net_game, the_message, NULL);
}

// IDA: void __usercall NetPlayerStatusChanged(tPlayer_status pNew_status@<EAX>)
// FUNCTION: CARM95 0x0044a525
void NetPlayerStatusChanged(tPlayer_status pNew_status) {
    if (gNet_mode != eNet_mode_none) {
        Session_StatusChanged(pNew_status);
    }
    if (gNet_mode != eNet_mode_none && pNew_status != gNet_players[gThis_net_player_index].player_status) {
        gNet_players[gThis_net_player_index].player_status = pNew_status;
        BroadcastStatus();
        if (gProgram_state.current_car.disabled && pNew_status >= ePlayer_status_racing && pNew_status != ePlayer_status_recovering) {
            EnableCar(&gProgram_state.current_car);
        } else if (!gProgram_state.current_car.disabled && pNew_status < ePlayer_status_racing) {
            DisableCar(&gProgram_state.current_car);
        }
    }
}

// IDA: tPlayer_status __cdecl NetGetPlayerStatus()
// FUNCTION: CARM95 0x0044a5d0
tPlayer_status NetGetPlayerStatus(void) {

    return gNet_players[gThis_net_player_index].player_status;
}

// IDA: int __usercall NetGuaranteedSendMessageToAllPlayers@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>, int (*pNotifyFail)(tU32, tNet_message*)@<EBX>)
// FUNCTION: CARM95 0x0044a5ef
int NetGuaranteedSendMessageToAllPlayers(tNet_game_details* pDetails, tNet_message* pMessage, int (*pNotifyFail)(tU32, tNet_message*)) {
    int i;
    int err;
    int sent;
    int type;

    err = 0;
    sent = 0;
    type = pMessage->contents.header.type;
    if (gNumber_of_net_players == 1) {
        NetDisposeMessage(pDetails, pMessage);
        return err;
    }
    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gThis_net_player_index != i) {
#ifdef DETHRACE_FIX_BUGS
            // dethrace-wide: another player at this computer. What the message says about the game is known here already; only news for the player counts
            if (Session_SeatOfPlayer(i) >= 0) {
                if (type == NETMSGID_RACEOVER || type == NETMSGID_WASTED || type == NETMSGID_HEADUP) {
                    Session_Deliver(Session_SeatOfPlayer(i), pMessage);
                }
                continue;
            }
#endif
            sent = 1;
#ifdef DETHRACE_FIX_BUGS
            if (gNet_link->guarantees) {
                continue; // once for all, below
            }
#endif
            err |= NetGuaranteedSendMessageToAddress(pDetails, pMessage, &gNet_players[i], pNotifyFail);
        }
    }
#ifdef DETHRACE_FIX_BUGS
    if (sent && gNet_link->guarantees) {
        pMessage->sender = gLocal_net_ID;
        pMessage->senders_time_stamp = PDGetTotalTime();
        return gNet_link->send_to_all(pDetails, pMessage, 1);
    }
#endif
    if (!sent) {
        NetDisposeMessage(pDetails, pMessage);
    }
    return err;
}

// IDA: int __usercall NetGuaranteedSendMessageToEverybody@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>, int (*pNotifyFail)(tU32, tNet_message*)@<EBX>)
// FUNCTION: CARM95 0x0044a689
int NetGuaranteedSendMessageToEverybody(tNet_game_details* pDetails, tNet_message* pMessage, int (*pNotifyFail)(tU32, tNet_message*)) {

    pMessage->sender = gLocal_net_ID;
    pMessage->senders_time_stamp = PDGetTotalTime();
    pMessage->num_contents = 1;
    pMessage->guarantee_number = 0;
    ReceivedMessage(pMessage, &gNet_players[gThis_net_player_index], GetRaceTime());
    return NetGuaranteedSendMessageToAllPlayers(pDetails, pMessage, pNotifyFail);
}

// IDA: int __usercall NetGuaranteedSendMessageToHost@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>, int (*pNotifyFail)(tU32, tNet_message*)@<EBX>)
// FUNCTION: CARM95 0x0044a6f9
int NetGuaranteedSendMessageToHost(tNet_game_details* pDetails, tNet_message* pMessage, int (*pNotifyFail)(tU32, tNet_message*)) {

    return NetGuaranteedSendMessageToAddress(pDetails, pMessage, &pDetails->pd_net_info, pNotifyFail);
}

// IDA: int __usercall NetGuaranteedSendMessageToPlayer@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>, tPlayer_ID pPlayer@<EBX>, int (*pNotifyFail)(tU32, tNet_message*)@<ECX>)
// FUNCTION: CARM95 0x0044a721
int NetGuaranteedSendMessageToPlayer(tNet_game_details* pDetails, tNet_message* pMessage, tPlayer_ID pPlayer, int (*pNotifyFail)(tU32, tNet_message*)) {
    int i;

    for (i = 0; i < DR_FF(gNumber_of_net_players); i++) {
        if (pPlayer == gNet_players[i].ID) {
            if (pPlayer == DR_FF(gLocal_net_ID)) {
                pMessage->sender = gLocal_net_ID;
                pMessage->senders_time_stamp = PDGetTotalTime();
                pMessage->num_contents = 1;
                pMessage->guarantee_number = 0;
                ReceivedMessage(pMessage, &gNet_players[i], GetRaceTime());
                NetDisposeMessage(pDetails, pMessage);
                return 0;
#ifdef DETHRACE_FIX_BUGS
            } else if (Session_SeatOfPlayer(i) >= 0) {
                Session_Deliver(Session_SeatOfPlayer(i), pMessage);
                NetDisposeMessage(pDetails, pMessage);
                return 0;
#endif
            } else {
#ifdef DETHRACE_FIX_BUGS
                pMessage->version = (int)pPlayer; // there may be several at that computer
#endif
                return NetGuaranteedSendMessageToAddress(pDetails, pMessage, &gNet_players[i].pd_net_info, pNotifyFail);
            }
        }
    }
    return -1;
}

// IDA: int __usercall NetGuaranteedSendMessageToAddress@<EAX>(tNet_game_details *pDetails@<EAX>, tNet_message *pMessage@<EDX>, void *pAddress@<EBX>, int (*pNotifyFail)(tU32, tNet_message*)@<ECX>)
// FUNCTION: CARM95 0x0044a80f
int NetGuaranteedSendMessageToAddress(tNet_game_details* pDetails, tNet_message* pMessage, void* pAddress, int (*pNotifyFail)(tU32, tNet_message*)) {
    char buffer[256]; // Added by Dethrace

    if (gNet_link->guarantees) { // nothing to repeat
        pMessage->sender = gLocal_net_ID;
        pMessage->senders_time_stamp = PDGetTotalTime();
        return gNet_link->send(pDetails, pMessage, pAddress, 1);
    }
    if (gNet_mode != eNet_mode_none || gJoin_list_mode) {
        pMessage->sender = gLocal_net_ID;
        pMessage->senders_time_stamp = PDGetTotalTime();
        if (gNext_guarantee < COUNT_OF(gGuarantee_list)) {
            pMessage->guarantee_number = gGuarantee_number;
            gGuarantee_list[gNext_guarantee].guarantee_number = gGuarantee_number;
            gGuarantee_number++;
            gGuarantee_list[gNext_guarantee].message = pMessage;
            gGuarantee_list[gNext_guarantee].send_time = PDGetTotalTime();
            gGuarantee_list[gNext_guarantee].next_resend_time = gGuarantee_list[gNext_guarantee].send_time + 100;
            gGuarantee_list[gNext_guarantee].resend_period = 100;
            memcpy(&gGuarantee_list[gNext_guarantee].pd_address, pAddress, sizeof(tPD_net_player_info));
            gGuarantee_list[gNext_guarantee].NotifyFail = pNotifyFail;
            gGuarantee_list[gNext_guarantee].recieved = 0;
            gNext_guarantee++;
        } else {
            sprintf(buffer, "Guarantee list full %d", pMessage->contents.header.type);
            NewTextHeadupSlot(eHeadupSlot_misc, 0, 500, -kFont_ORANGHED, buffer);
            pMessage->guarantee_number = 0;
            return 0;
        }
        DoCheckSum(pMessage);
        return gNet_link->send(pDetails, pMessage, pAddress, 1);
    } else {
        return -3;
    }
}

// IDA: void __cdecl ResendGuaranteedMessages()
// FUNCTION: CARM95 0x0044a9f1
void ResendGuaranteedMessages(void) {
    int i;
    int j;
    tU32 time;

    j = 0;
    time = PDGetTotalTime();
    for (i = 0; i < gNext_guarantee; i++) {
        if (j != i) {
            memcpy(&gGuarantee_list[j], &gGuarantee_list[i], sizeof(tGuaranteed_message));
        }
        if (!gGuarantee_list[j].recieved) {
            if (gGuarantee_list[j].NotifyFail != NULL) {
                gGuarantee_list[j].recieved |= gGuarantee_list[j].NotifyFail(time - gGuarantee_list[j].send_time, gGuarantee_list[j].message);
            } else {
                if (time - gGuarantee_list[j].send_time > 10000) {
                    gGuarantee_list[j].recieved = 1;
                }
            }
        }
        if (!gGuarantee_list[j].recieved) {
            if (time > gGuarantee_list[j].next_resend_time) {
                gGuarantee_list[j].message->guarantee_number = gGuarantee_list[j].guarantee_number;
                DoCheckSum(gGuarantee_list[j].message);
                gNet_link->send(gCurrent_net_game, gGuarantee_list[j].message, &gGuarantee_list[j].pd_address, 1);
                gGuarantee_list[j].resend_period = (tU32)(gGuarantee_list[j].resend_period * 1.2);
                gGuarantee_list[j].next_resend_time += gGuarantee_list[j].resend_period;
            }
            j++;
        } else if ((j < 1 || gGuarantee_list[j - 1].message != gGuarantee_list[j].message)
            && (gNext_guarantee <= i + 1 || gGuarantee_list[i + 1].message != gGuarantee_list[j].message)) {
            gGuarantee_list[j].message->guarantee_number = 0;
            NetDisposeMessage(gCurrent_net_game, gGuarantee_list[j].message);
        }
    }
    gNext_guarantee = j;
}

// IDA: int __usercall SampleFailNotifier@<EAX>(tU32 pAge@<EAX>, tNet_message *pMessage@<EDX>)
// FUNCTION: CARM95 0x0044ad06
int SampleFailNotifier(tU32 pAge, tNet_message* pMessage) {

    if (pAge >= 10000) {
        return 1;
    }
    return 0;
}

// IDA: void __cdecl NetWaitForGuaranteeReplies()
// FUNCTION: CARM95 0x0044ad2f
void NetWaitForGuaranteeReplies(void) {
    tU32 start_time;

    start_time = PDGetTotalTime();
    while (gNext_guarantee != 0 && PDGetTotalTime() - start_time < 5000) {
        NetService(0);
    }
}

// IDA: tNet_game_player_info* __usercall NetPlayerFromID@<EAX>(tPlayer_ID pPlayer@<EAX>)
// FUNCTION: CARM95 0x0044ad74
tNet_game_player_info* NetPlayerFromID(tPlayer_ID pPlayer) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].ID == pPlayer) {
            return &gNet_players[i];
        }
    }
    return 0;
}

// IDA: tCar_spec* __usercall NetCarFromPlayerID@<EAX>(tPlayer_ID pPlayer@<EAX>)
// FUNCTION: CARM95 0x0044add4
tCar_spec* NetCarFromPlayerID(tPlayer_ID pPlayer) {
    int i;
    tNet_game_player_info* player;

    player = NetPlayerFromID(pPlayer);
    if (player) {
        return player->car;
    } else {
        return NetOpponents_CarFromID(pPlayer);
    }
}

// IDA: tNet_game_player_info* __usercall NetPlayerFromCar@<EAX>(tCar_spec *pCar@<EAX>)
// FUNCTION: CARM95 0x0044ae15
tNet_game_player_info* NetPlayerFromCar(tCar_spec* pCar) {
    int i;

    for (i = 0; i < gNumber_of_net_players; i++) {
        if (gNet_players[i].car == pCar) {
            return &gNet_players[i];
        }
    }
    return 0;
}

// IDA: tU32 __usercall DoCheckSum@<EAX>(tNet_message *pMessage@<EAX>)
// FUNCTION: CARM95 0x0044ae74
tU32 DoCheckSum(tNet_message* pMessage) {
    int i;
    int j;
    tU32 the_sum;
    tU32* p;
    tU8* q;

#ifdef DETHRACE_FIX_BUGS
    return 0;
#endif
}

// IDA: void __usercall DoCheckSum(tNet_message *pMessage@<EAX>)
void GetCheckSum(tNet_message* pMessage) {
}

// IDA: void __usercall CheckCheckSum(tNet_message *pMessage@<EAX>)
// FUNCTION: CARM95 0x0044ae7f
void CheckCheckSum(tNet_message* pMessage) {
}
