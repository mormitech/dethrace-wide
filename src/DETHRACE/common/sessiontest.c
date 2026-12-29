// mormiRace: several players at this computer without a network, as far as that works without the game's files (part of DETHRACE_SEAT_TEST=1)

#include "devparts.h"
#include "globvars.h"
#include "globvrpb.h"
#include "grafdata.h"
#include "harness/config.h"
#include "harness/hooks.h"
#include "netgame.h"
#include "netlink.h"
#include "network.h"
#include "seat.h"
#include "session.h"
#include "split.h"
#include "utility.h"
#include "weather.h"
#include <stdio.h>
#include <string.h>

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

// Every player gets a part of the picture of their own, and the parts have black between them
static void TestLayout(void) {
    static const int sizes[][2] = { { 320, 200 }, { 356, 200 }, { 640, 480 }, { 856, 480 }, { 1120, 480 }, { 1708, 480 } };
    tSplit_view v[SPLIT_VIEWS];
    int size;
    int players;
    int direction;
    int count;
    int i;
    int j;

    for (size = 0; size < (int)(sizeof(sizes) / sizeof(sizes[0])); size++) {
        for (players = 1; players <= SPLIT_VIEWS; players++) {
            for (direction = eSplit_auto; direction <= eSplit_stacked; direction++) {
                count = Split_Layout(players, sizes[size][0], sizes[size][1], direction, v);
                Expect(count == (players == 3 ? 4 : players), "as many views as players, and one for the map with three");
                for (i = 0; i < count; i++) {
                    Expect(v[i].x >= 0 && v[i].y >= 0 && v[i].x + v[i].width <= sizes[size][0] && v[i].y + v[i].height <= sizes[size][1], "a view inside the screen");
                    Expect(v[i].width == v[0].width && v[i].height == v[0].height, "views of one size");
                    for (j = 0; j < i; j++) {
                        Expect(v[j].x + v[j].width < v[i].x || v[j].y + v[j].height < v[i].y || v[i].x + v[i].width < v[j].x, "a line between two views");
                    }
                }
            }
        }
    }
    Split_Layout(2, 856, 480, eSplit_auto, v);
    Expect(v[1].x == 0 && v[1].y > 0, "16:9: one above the other");
    Split_Layout(2, 1120, 480, eSplit_auto, v);
    Expect(v[1].x > 0 && v[1].y == 0, "21:9: side by side");
    Split_Layout(2, 856, 480, eSplit_side_by_side, v);
    Expect(v[1].x > 0 && v[1].y == 0, "side by side when asked for");
}

// Is this the order of the players in the list, and what it says?
static void ExpectList(tNet_game_type pType, const int* pScores, const int* pOrder, const char* const* pTexts, const char* pWhat) {
    static tNet_game_details game;
    char text[64];
    int i;

    game.type = pType;
    gCurrent_net_game = &game;
    for (i = 0; i < 3; i++) {
        gNet_players[i].score = pScores[i];
    }
    DoNetScores2(1);
    for (i = 0; i < 3; i++) {
        Expect(gNet_players[pOrder[i]].last_score_index == i, pWhat);
        if (pTexts != NULL) {
            NetScoreText(i, 1, text, sizeof(text));
            Expect(strcmp(text, pTexts[i]) == 0, text);
        }
    }
}

// The list of the players: who is ahead, and by how much
static void TestList(void) {
    static char lap[] = "LAP";
    static char cp[] = "CP";
    char* old_lap = gMisc_strings[kMiscString_LAP];
    char* old_cp = gMisc_strings[kMiscString_CP];
    tNet_game_details* old_game = gCurrent_net_game;
    int old_checkpoints = gCheckpoint_count;
    int old_laps = gTotal_laps;
    tGraf_data* old_graf_data = gCurrent_graf_data;
    int i;

    gMisc_strings[kMiscString_LAP] = lap;
    gMisc_strings[kMiscString_CP] = cp;
    gCurrent_graf_data = &gGraf_data[0];
    gCheckpoint_count = 8;
    gTotal_laps = 2;
    memset(gNet_players, 0, sizeof(gNet_players[0]) * 3);
    for (i = 0; i < 3; i++) {
        gNet_players[i].player_status = ePlayer_status_racing;
        gNet_players[i].last_score_index = i;
    }
    gNumber_of_net_players = 3;
    ExpectList(eNet_game_type_race, (const int[]){ 0, 2, 9 }, (const int[]){ 2, 1, 0 }, (const char* const[]){ "L1 CP1", "L1 CP3", "L2 CP2" }, "race: the most checkpoints first");
    ExpectList(eNet_game_type_race, (const int[]){ 9, 2, 9 }, (const int[]){ 2, 0, 1 }, NULL, "race: who draws level stays behind");
    ExpectList(eNet_game_type_race, (const int[]){ 16, 15, 9 }, (const int[]){ 0, 1, 2 }, (const char* const[]){ "LAP 2", "L2 CP8", "L2 CP2" }, "race: the finish");
    // three left each for the first and the last, which are not the same ones; two for the other
    ExpectList(eNet_game_type_checkpoint, (const int[]){ 3 << 16 | 0xe0, 2 << 16 | 0xc0, 3 << 16 | 0x07 }, (const int[]){ 1, 0, 2 }, (const char* const[]){ "3 left", "2 left", "3 left" }, "checkpoints: the fewest left first, whichever they are");
    ExpectList(eNet_game_type_checkpoint, (const int[]){ 1 << 16 | 1, 2 << 16 | 3, 1000000 }, (const int[]){ 0, 1, 2 }, NULL, "checkpoints: a wreck last");
    ExpectList(eNet_game_type_carnage, (const int[]){ 3, 12, 7 }, (const int[]){ 1, 2, 0 }, (const char* const[]){ "3", "12", "7" }, "carnage: the most first");
    ExpectList(eNet_game_type_car_crusher, (const int[]){ -1, 2, 0 }, (const int[]){ 1, 2, 0 }, (const char* const[]){ "-1", "2", "0" }, "car crusher: less than nothing is last");
    ExpectList(eNet_game_type_fight_to_death, (const int[]){ 40, -1000000, 90 }, (const int[]){ 2, 0, 1 }, NULL, "fight to the death: a wreck last");
    ExpectList(eNet_game_type_tag, (const int[]){ 5000, 100, -1 }, (const int[]){ 1, 0, 2 }, NULL, "tag: the least time first, who is out last");
    ExpectList(eNet_game_type_foxy, (const int[]){ 5000, 100, 9000 }, (const int[]){ 2, 0, 1 }, NULL, "fox: the most time first");
    ExpectList(eNet_game_type_sudden_death, (const int[]){ 4, 6, -1 }, (const int[]){ 1, 0, 2 }, NULL, "sudden death: the most checkpoints first");
    ExpectList(eNet_game_type_against_cops, (const int[]){ 1, 0, 5 }, (const int[]){ 2, 0, 1 }, (const char* const[]){ "1", "0", "5" }, "a team: the most wrecks first");

    gMisc_strings[kMiscString_LAP] = old_lap;
    gMisc_strings[kMiscString_CP] = old_cp;
    gCurrent_net_game = old_game;
    gCurrent_graf_data = old_graf_data;
    gCheckpoint_count = old_checkpoints;
    gTotal_laps = old_laps;
    gNumber_of_net_players = 0;
}

// What the wheel shows: armour, power and offence (5 to 7) not to a player alone, the weather (0) only to a developer
static void TestWheel(void) {
    int developer = harness_game_config.developer;
    tNet_mode mode = gNet_mode;
    int i;

    harness_game_config.developer = 0;
    for (i = -1; i <= 8; i++) {
        gNet_mode = eNet_mode_none;
        Expect(Dev_ItemIsThere(i) == (i >= 1 && i <= 4), "the wheel of a player alone");
        gNet_mode = eNet_mode_host;
        Expect(Dev_ItemIsThere(i) == (i >= 1 && i <= 7), "the wheel with several players");
    }
    harness_game_config.developer = 1;
    Expect(Dev_ItemIsThere(0), "a developer's weather");
    harness_game_config.developer = developer;
    gNet_mode = mode;
}

// How often of 100 this falls on the track
static int HowOften(const char* pTrack_file, int pWeather) {
    int count = 0;
    int i;

    for (i = 0; i < 100; i++) {
        count += WeatherOfTrack(pTrack_file, i) == pWeather;
    }
    return count;
}

static void TestWeather(void) {

    Expect(HowOften("ICE3.TXT", eWeather_snow) == 100, "Slalom Slayfest: always snow");
    Expect(HowOften("ICE.TXT", eWeather_snow) == 50 && HowOften("ice2.txt", eWeather_snow) == 50 && HowOften("NETICE.TXT", eWeather_snow) == 50, "the other winter tracks: snow every second time");
    Expect(HowOften("ICE.TXT", eWeather_rain) == 0 && HowOften("ICE2.TXT", eWeather_rain) == 0 && HowOften("NETICE.TXT", eWeather_rain) == 0, "no rain in the snow");
    Expect(HowOften("CITYA1.TXT", eWeather_rain) == 20 && HowOften("CITYA1.TXT", eWeather_snow) == 0, "all others: rain every fifth time");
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
    TestLayout();
    TestList();
    TestWheel();
    TestWeather();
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
