#include "globvars.h"
#include "globvrpb.h"
#include "harness/hooks.h"
#include "netlink.h"
#include "network.h"
#include "seat.h"
#include "session.h"
#include <stdio.h>
#include <string.h>

// dethrace-wide: several players at this computer without a network, as far as that works without the game's files (part of DETHRACE_SEAT_TEST=1)

#ifdef DETHRACE_FIX_BUGS

static int gSession_failed;

static void Expect(int pOk, const char* pWhat) {
    if (!pOk) {
        gSession_failed = 1;
        printf("seat test: FAIL: session: %s\n", pWhat);
    }
}

static tU32 NoTime(void) {
    return 0;
}

int Session_Test(void) {
    static tNet_message message;
    static tNet_game_details game;
    const int cars[MAX_SEATS] = { 3, 1, 4, 2 };
    tPlayer_ID first;
    tU32 (*clock)(void) = gHarness_platform.GetTicks;
    void* address;
    int i;

    gSession_failed = 0;
    gHarness_platform.GetTicks = NoTime;
    first = Session_IDOfSeat(0);
    Expect(first == Session_IDOfSeat(0), "an ID stays");
    Session_NewIDs();
    Expect(first != Session_IDOfSeat(0), "a new session has new IDs");
    Expect((tS32)Session_IDOfSeat(0) > 0 && (tS32)Session_IDOfSeat(MAX_SEATS - 1) > 0, "an ID is never one of the special values");

    Expect(!Session_IsMultiplayer() && !Session_IsHost() && !Session_IsOnline() && !Session_HasRemotePlayers(), "one player alone");
    gLocal_net_ID = Session_IDOfSeat(0);
    Expect(Session_SeatPlayers(3, cars), "three players");
    gNet_mode = eNet_mode_host;
    gNet_link = &gLink_nothing;
    // they need not be in the order of the seats, and one is at another computer
    memset(gNet_players, 0, sizeof(gNet_players[0]) * 4);
    gNet_players[0].ID = Session_IDOfSeat(0);
    gNet_players[1].ID = Session_IDOfSeat(2);
    gNet_players[2].ID = 77;
    gNet_players[3].ID = Session_IDOfSeat(1);
    gNumber_of_net_players = 4;
    Session_ListChanged();
    Expect(Session_SeatOfPlayer(0) == 0 && Session_SeatOfPlayer(1) == 2 && Session_SeatOfPlayer(2) == -1 && Session_SeatOfPlayer(3) == 1, "whose seat");
    Expect(Session_SeatOfPlayer(4) == -1 && Session_SeatOfPlayer(-1) == -1, "nobody's seat");
    Expect(Session_PlayerOfSeat(0) == 0 && Session_PlayerOfSeat(1) == 3 && Session_PlayerOfSeat(2) == 1 && Session_PlayerOfSeat(3) == -1, "who sits there");
    Expect(Session_CarOfSeat(0) == 3 && Session_CarOfSeat(2) == 4, "the car of each");
    Expect(Session_IsMultiplayer() && Session_IsHost() && !Session_IsOnline() && !Session_HasRemotePlayers(), "a host without a connection");
    gNet_link = &gLink_network;
    Expect(Session_IsOnline() && Session_HasRemotePlayers(), "a host with one");
    gNumber_of_net_players = 2;
    Expect(!Session_HasRemotePlayers(), "a host whose guest left");
    gNet_link = &gLink_nothing;
    gNumber_of_net_players = 4;

    Expect(gNet_link->open() == 0 && gNet_link->host(&game, "HOST", &address) && gNet_link->receive(&game, &address) == NULL, "no network needed");

    for (i = 0; i < 3; i++) {
        SEAT_VALUE(tU32, i, gRace_finished) = 5;
    }
    message.contents.header.type = NETMSGID_RACEOVER;
    message.contents.header.contents_size = 8;
    Expect(Seat_Enter(1), "enter");
    Session_Deliver(2, &message);
    Expect(gSeat_active == 1 && gRace_finished == 5 && !Session_Delivering(), "back with the one who sent it");
    Expect(message.sender == Session_IDOfSeat(1), "who sent it");
    Seat_Leave();
    Expect(gRace_finished == 5 && SEAT_VALUE(tU32, 2, gRace_finished) == 0, "a message reaches one player only");

    gRace_finished = 0;
    gNumber_of_net_players = 0;
    gNet_mode = eNet_mode_none;
    gNet_link = &gLink_network;
    Session_Ended();
    Expect(gSeat_count == 1, "one seat again");
    gHarness_platform.GetTicks = clock;
    return !gSession_failed;
}

#endif
